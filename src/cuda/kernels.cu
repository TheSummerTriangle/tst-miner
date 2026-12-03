// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Leaf-peeling adaptation of Tromp's Cuckaroo mean solver, copyright (c)
// 2018-2020 Jiri Vadura (photon) and John Tromp. GPL-2.0-or-later option;
// see third_party/README.md. Dense exact counters replace bounded buckets.
#include <cuda_runtime.h> // device builtins only; PTX build does not link cudart
#include "tst/detail/cuda_algorithm.hpp"
using namespace tst::cuda::algorithm;
extern "C" {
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
