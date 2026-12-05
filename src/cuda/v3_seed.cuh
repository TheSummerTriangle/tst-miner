// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Two-level staged seeding adapted from the SeedA/SeedB structure of Tromp's
// Cuckaroo mean.cu, (c) 2018-2020 Jiri Vadura (photon) and John Tromp.
// GPL-2.0-or-later alternative selected; see third_party/README.md.
// Divergences from upstream, all preserving exact multisets: a magazine that
// cannot hold a round's burst sends the excess records directly to their
// destination with an individual reservation instead of clamping and losing
// them; true group or destination capacity overflow still sets a sticky error
// and discards the graph; final drains reserve exactly the records they copy
// (no zero padding, no overcounted populations, no null-record skipping); zero
// endpoints are ordinary records. The flusher lane computes all flush
// parameters and broadcasts them, so coalescing never depends on lanes
// independently reading shared state that the flusher mutates.
#ifndef TST_V3_SEED_CUH
#define TST_V3_SEED_CUH
#include <cuda_runtime.h>
#include "tst/detail/cuda_algorithm.hpp"
using namespace tst::cuda::algorithm;

// Magazine depths mirror upstream SeedA (flush 16 of 32) and SeedB (flush 8 of 16).
static constexpr unsigned V3_FLUSH_A = 16u, V3_MAG_A = 32u;
static constexpr unsigned V3_FLUSH_B = 8u, V3_MAG_B = 16u;
static constexpr unsigned V3_ROWS_MAX = 128u;   // coarse rows: node >> row_shift
static constexpr unsigned V3_DESTS_MAX = 256u; // fine buckets covered by one row

extern "C" {
// Stage 1: source-partitioned chains staged into coarse (row, column) groups.
// Each block hashes only its own chain range; per-row shared magazines batch
// records and each flush takes one grouped reservation before a warp-coalesced
// burst. No destination-dependent sweeps: every edge is hashed exactly once
// per two-pass chain (the admitted generate_block arithmetic).
__global__ void tst_v3_seed_a(unsigned long long k0, unsigned long long k1,
    unsigned long long k2, unsigned long long k3, unsigned mask, unsigned begin, unsigned count,
    Edge* coarse, unsigned* coarse_counts, unsigned coarse_cap,
    unsigned row_shift, unsigned rows, unsigned cols, unsigned* error) {
    __shared__ Edge mags[V3_ROWS_MAX][V3_MAG_A];
    __shared__ unsigned magc[V3_ROWS_MAX];
    const unsigned t = threadIdx.x, lane = t & 31u, warp = t >> 5u;
    const unsigned nwarps = blockDim.x >> 5u;
    const unsigned col = blockIdx.x % cols;
    for (unsigned r = t; r < rows; r += blockDim.x) magc[r] = 0;
    __syncthreads();
    const unsigned chains = count / 64u;
    const unsigned i = blockIdx.x * blockDim.x + t;
    const bool valid = i < chains;
    unsigned first = 0, last_u = 0, last_v = 0;
    if (valid) {
        first = begin + 64u * i;
        Keys st = {{k0, k1, k2, k3}}; unsigned long long raw = 0;
        for (unsigned j = 0; j < 64u; ++j)
            raw = advance(st, static_cast<unsigned long long>(first) + j);
        last_u = static_cast<unsigned>(raw); last_v = static_cast<unsigned>(raw >> 32);
    }
    Keys chain = {{k0, k1, k2, k3}}; // evolves across the whole 64-edge chain
    for (unsigned j = 0; j < 64u; ++j) {
        unsigned row = 0, slot = 0xffffffffu;
        if (valid) {
            unsigned long long raw = advance(chain, static_cast<unsigned long long>(first) + j);
            unsigned u = static_cast<unsigned>(raw), v = static_cast<unsigned>(raw >> 32);
            if (j < 63u) { u ^= last_u; v ^= last_v; }
            Edge e = {u & mask, v & mask};
            row = e.u >> row_shift;
            slot = atomicAdd(magc + row, 1u);
            if (slot < V3_MAG_A) mags[row][slot] = e;
            else {
                // Burst beyond the magazine: direct reservation, same group.
                const unsigned ticket = atomicAdd(coarse_counts + static_cast<unsigned long long>(row) * cols + col, 1u);
                if (static_cast<unsigned long long>(ticket) + 1 > coarse_cap) atomicExch(error, 1u);
                else coarse[static_cast<unsigned long long>(row * cols + col) * coarse_cap + ticket] = e;
            }
        }
        __syncthreads();
        // The lane that claimed the flush threshold leads the drain; it alone
        // reads/mutates the row counter and broadcasts the flush parameters.
        unsigned flush = __ballot_sync(0xffffffffu, slot == V3_FLUSH_A - 1u);
        while (flush) {
            const int leader = __ffs(flush) - 1;
            const unsigned frow = __shfl_sync(0xffffffffu, row, leader);
            unsigned nflush = 0, ticket = 0xffffffffu, keep = 0;
            if (lane == leader) {
                unsigned local = magc[frow];
                if (local > V3_MAG_A) local = V3_MAG_A;
                keep = local % V3_FLUSH_A; nflush = local - keep;
                if (nflush) {
                    ticket = atomicAdd(coarse_counts + static_cast<unsigned long long>(frow) * cols + col, nflush);
                    if (static_cast<unsigned long long>(ticket) + nflush > coarse_cap) {
                        atomicExch(error, 1u); ticket = 0xffffffffu;
                    }
                }
            }
            nflush = __shfl_sync(0xffffffffu, nflush, leader);
            ticket = __shfl_sync(0xffffffffu, ticket, leader);
            if (ticket != 0xffffffffu && lane < nflush)
                coarse[static_cast<unsigned long long>(frow * cols + col) * coarse_cap + ticket + lane] = mags[frow][lane];
            __syncwarp(0xffffffffu);
            if (lane == leader) {
                for (unsigned i2 = 0; i2 < keep; ++i2) mags[frow][i2] = mags[frow][i2 + nflush];
                magc[frow] = keep;
            }
            flush &= ~(1u << leader);
        }
        __syncthreads();
    }
    // Final drain: exact reservations, warp-collective, no padding records.
    __syncthreads();
    for (unsigned r = warp; r < rows; r += nwarps) {
        unsigned n = 0, ticket = 0xffffffffu;
        if (!lane) n = magc[r];
        n = __shfl_sync(0xffffffffu, n, 0);
        if (!n) continue;
        if (!lane) {
            ticket = atomicAdd(coarse_counts + static_cast<unsigned long long>(r) * cols + col, n);
            if (static_cast<unsigned long long>(ticket) + n > coarse_cap) {
                atomicExch(error, 1u); ticket = 0xffffffffu;
            }
            magc[r] = 0;
        }
        ticket = __shfl_sync(0xffffffffu, ticket, 0);
        if (ticket != 0xffffffffu && lane < n)
            coarse[static_cast<unsigned long long>(r * cols + col) * coarse_cap + ticket + lane] = mags[r][lane];
    }
}

// Stage 2: refine one coarse group into the exact fine buckets of the V2
// layout. A group's slab is split across `splits` blocks (contiguous spans) so
// full-size groups keep high occupancy; destinations are the fine buckets
// covered by the group's row, staged through shared magazines with grouped
// reservations.
__global__ void tst_v3_seed_b(const Edge* coarse, const unsigned* coarse_counts,
    unsigned coarse_cap, Edge* fine, unsigned* fine_counts, unsigned fine_cap,
    unsigned fine_bits, unsigned row_shift, unsigned rows, unsigned cols,
    unsigned splits, unsigned* error) {
    __shared__ Edge mags[V3_DESTS_MAX][V3_MAG_B];
    __shared__ unsigned magc[V3_DESTS_MAX];
    const unsigned t = threadIdx.x, lane = t & 31u, warp = t >> 5u;
    const unsigned nwarps = blockDim.x >> 5u;
    const unsigned group = blockIdx.x / splits;
    const unsigned row = group / cols;
    const unsigned n = coarse_counts[group];
    if (n > coarse_cap) { if (!t) atomicExch(error, 1u); return; }
    if (!n) return; // uniform before barriers
    // Contiguous span of this group's slab; splits beyond the population idle.
    const unsigned split = blockIdx.x % splits;
    const unsigned span = (n + splits - 1u) / splits;
    const unsigned lo = span * split < n ? span * split : n;
    const unsigned hi = lo + span < n ? lo + span : n;
    if (lo >= hi) return; // uniform before barriers
    const unsigned base = (row << row_shift) >> fine_bits;
    const unsigned dests = ((((row + 1u) << row_shift) - 1u) >> fine_bits) - base + 1u;
    for (unsigned m = t; m < dests; m += blockDim.x) magc[m] = 0;
    __syncthreads();
    const unsigned rounds = (hi - lo + blockDim.x - 1u) / blockDim.x;
    for (unsigned r = 0; r < rounds; ++r) {
        unsigned m = 0, slot = 0xffffffffu;
        const unsigned j = lo + r * blockDim.x + t;
        if (j < hi) {
            const Edge e = coarse[static_cast<unsigned long long>(group) * coarse_cap + j];
            m = (e.u >> fine_bits) - base;
            if (m >= dests) atomicExch(error, 1u);
            else {
                slot = atomicAdd(magc + m, 1u);
                if (slot < V3_MAG_B) mags[m][slot] = e;
                else {
                    // Burst beyond the magazine: direct reservation, same bucket.
                    const unsigned ticket = atomicAdd(fine_counts + base + m, 1u);
                    if (static_cast<unsigned long long>(ticket) + 1 > fine_cap) atomicExch(error, 1u);
                    else fine[static_cast<unsigned long long>(base + m) * fine_cap + ticket] = e;
                }
            }
        }
        __syncthreads();
        unsigned flush = __ballot_sync(0xffffffffu, slot == V3_FLUSH_B - 1u);
        while (flush) {
            const int leader = __ffs(flush) - 1;
            const unsigned fm = __shfl_sync(0xffffffffu, m, leader);
            unsigned nflush = 0, ticket = 0xffffffffu, keep = 0;
            if (lane == leader) {
                unsigned local = magc[fm];
                if (local > V3_MAG_B) local = V3_MAG_B;
                keep = local % V3_FLUSH_B; nflush = local - keep;
                if (nflush) {
                    ticket = atomicAdd(fine_counts + base + fm, nflush);
                    if (static_cast<unsigned long long>(ticket) + nflush > fine_cap) {
                        atomicExch(error, 1u); ticket = 0xffffffffu;
                    }
                }
            }
            nflush = __shfl_sync(0xffffffffu, nflush, leader);
            ticket = __shfl_sync(0xffffffffu, ticket, leader);
            if (ticket != 0xffffffffu && lane < nflush)
                fine[static_cast<unsigned long long>(base + fm) * fine_cap + ticket + lane] = mags[fm][lane];
            __syncwarp(0xffffffffu);
            if (lane == leader) {
                for (unsigned i2 = 0; i2 < keep; ++i2) mags[fm][i2] = mags[fm][i2 + nflush];
                magc[fm] = keep;
            }
            flush &= ~(1u << leader);
        }
        __syncthreads();
    }
    __syncthreads();
    for (unsigned m = warp; m < dests; m += nwarps) {
        unsigned c = 0, ticket = 0xffffffffu;
        if (!lane) c = magc[m];
        c = __shfl_sync(0xffffffffu, c, 0);
        if (!c) continue;
        if (!lane) {
            ticket = atomicAdd(fine_counts + base + m, c);
            if (static_cast<unsigned long long>(ticket) + c > fine_cap) {
                atomicExch(error, 1u); ticket = 0xffffffffu;
            }
            magc[m] = 0;
        }
        ticket = __shfl_sync(0xffffffffu, ticket, 0);
        if (ticket != 0xffffffffu && lane < c)
            fine[static_cast<unsigned long long>(base + m) * fine_cap + ticket + lane] = mags[m][lane];
    }
}
} // extern "C"
#endif
