// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Leaf-peeling adaptation of Tromp's Cuckaroo mean solver, copyright (c)
// 2018-2020 Jiri Vadura (photon) and John Tromp. GPL-2.0-or-later option;
// see third_party/README.md. Dense counters replace bounded buckets; optional two-bit leaf classification.
#include <cuda_runtime.h> // device builtins only; PTX build does not link cudart
#include "tst/detail/cuda_algorithm.hpp"
using namespace tst::cuda::algorithm;
// One reservation per nonempty warp; no shared memory or block barriers.
__device__ unsigned reserve_live(bool live, unsigned* counter) {
    const unsigned mask = __ballot_sync(0xffffffffu, live);
    unsigned base = 0;
    const unsigned lane = threadIdx.x & 31;
    if (mask && lane == unsigned(__ffs(mask)-1)) base = atomicAdd(counter, __popc(mask));
    if (mask) base = __shfl_sync(0xffffffffu, base, __ffs(mask)-1);
    return base + __popc(mask & ((1u << lane)-1));
}
extern "C" {
__global__ void tst_active_pack(const std::uint8_t* alive, unsigned* ids, unsigned* counter,
    unsigned capacity, unsigned begin, unsigned count) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    bool live=i<count && alive[begin+i];
    unsigned slot=reserve_live(live,counter);
    if(live && slot<capacity) ids[slot]=begin+i;
}
__global__ void tst_active_clear(const Edge* edges, const unsigned* ids, unsigned* degrees,
    unsigned side, unsigned begin, unsigned count) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i<count) atomicExch(degrees+endpoint(edges[ids[begin+i]],side),0u);
}
__global__ void tst_active_count(const Edge* edges, const unsigned* ids, unsigned* degrees,
    unsigned side, unsigned begin, unsigned count) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i<count) atomicAdd(degrees+endpoint(edges[ids[begin+i]],side),1u);
}
__global__ void tst_active_filter(const Edge* edges, const unsigned* ids, const unsigned* degrees,
    unsigned* output, unsigned* counter, unsigned side, unsigned begin, unsigned count) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    unsigned id=i<count ? ids[begin+i] : 0;
    bool live=i<count && retain(degrees[endpoint(edges[id],side)]);
    unsigned slot=reserve_live(live,counter);
    if(live) output[slot]=id; // output capacity >= input population
}
__global__ void tst_active_recover(const Edge* edges, const unsigned* ids, Survivor* output,
    unsigned* counter, unsigned capacity, unsigned begin, unsigned count) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    bool live=i<count;
    unsigned slot=reserve_live(live,counter);
    if(live && slot<capacity) { unsigned id=ids[begin+i]; output[slot]={edges[id].u,edges[id].v,id}; }
}

__global__ void tst_generate(std::uint64_t k0, std::uint64_t k1, std::uint64_t k2, std::uint64_t k3,
    unsigned mask, unsigned begin, unsigned count, Edge* edges, std::uint8_t* alive) {
    const unsigned local = (blockIdx.x * blockDim.x + threadIdx.x) * 64;
    if (local >= count) return;
    const unsigned first = begin + local;
    generate_block({{k0,k1,k2,k3}}, first, mask, edges + first);
    for (unsigned i = 0; i < 64; ++i) alive[first + i] = 1;
}
__global__ void tst_count(const Edge* edges, const std::uint8_t* alive, unsigned* degrees,
    unsigned side, unsigned begin, unsigned count) {
    const unsigned local = blockIdx.x * blockDim.x + threadIdx.x;
    if (local < count && alive[begin + local])
        atomicAdd(degrees + endpoint(edges[begin + local], side), 1u);
}
// Two bits per node: seen once and seen at least twice. Atomic OR preserves
// neighboring nodes and cannot overflow. Only degree >= 2 is needed for peeling.
// Both bit planes are interleaved in one word for 16 adjacent node IDs.
__global__ void tst_count_bits(const Edge* edges, const std::uint8_t* alive, unsigned* degrees,
    unsigned side, unsigned begin, unsigned count) {
    const unsigned local = blockIdx.x * blockDim.x + threadIdx.x;
    if (local < count && alive[begin + local]) {
        const unsigned node = endpoint(edges[begin + local], side);
        const unsigned bit = 1u << (2*(node & 15));
        if (atomicOr(degrees + (node >> 4), bit) & bit)
            atomicOr(degrees + (node >> 4), bit << 1);
    }
}
__global__ void tst_filter_bits(const Edge* edges, std::uint8_t* alive, const unsigned* degrees,
    unsigned* removed, unsigned side, unsigned begin, unsigned count) {
    const unsigned local = blockIdx.x * blockDim.x + threadIdx.x;
    if (local >= count) return;
    const unsigned edge = begin + local;
    if (alive[edge]) {
        const unsigned node = endpoint(edges[edge], side);
        if (!(degrees[node >> 4] & (2u << (2*(node & 15))))) {
            alive[edge] = 0; atomicAdd(removed, 1u);
        }
    }
}
__global__ void tst_filter(const Edge* edges, std::uint8_t* alive, const unsigned* degrees,
    unsigned* removed, unsigned side, unsigned begin, unsigned count) {
    const unsigned local = blockIdx.x * blockDim.x + threadIdx.x;
    if (local >= count) return;
    const unsigned edge = begin + local;
    if (alive[edge] && !retain(degrees[endpoint(edges[edge], side)])) {
        alive[edge] = 0; atomicAdd(removed, 1u);
    }
}
__global__ void tst_compact(const Edge* edges, const std::uint8_t* alive, Survivor* survivors,
    unsigned* counter, unsigned capacity, unsigned begin, unsigned count) {
    const unsigned local = blockIdx.x * blockDim.x + threadIdx.x;
    if (local >= count) return;
    const unsigned edge = begin + local;
    if (alive[edge]) {
        const unsigned slot = atomicAdd(counter, 1u);
        if (slot < capacity) survivors[slot] = {edges[edge].u, edges[edge].v, edge};
    }
}
}
