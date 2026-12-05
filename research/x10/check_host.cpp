// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>

using u32 = std::uint32_t;
using word_t = u32;
#define EDGEBITS 29
#define PROOFSIZE 32
#define GRAPH_UNION_SKIP 1
#define SQUASH_OUTPUT 1
#ifdef _MSC_VER
#define __builtin_prefetch(...) ((void)0)
#endif
#include "graph.hpp"

namespace {
void expect(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

void check_compressor() {
    compressor<word_t> nodes(29, 9);
    nodes.reset();
    for (u32 slot = 0; slot < 8; ++slot)
        nodes.compress((slot << 9) | 1);
    // These endpoints used to compare equal once zero's probe crossed slot 8.
    const auto far = nodes.compress(4096);
    const auto zero = nodes.compress(0);
    expect(far != zero && nodes.compress(0) == zero && nodes.compress(4096) == far,
           "compressor aliased distinct endpoint keys");
    nodes.reset_sparse();
    expect(nodes.compress(0) == 0 && nodes.compress(4096) == 1, "sparse reset retained stale keys");

    compressor<word_t> small(5, 3);
    small.reset();
    for (u32 u = 0; u < 4; ++u)
        expect(small.compress(u) == u, "unexpected compressor capacity failure");
    expect(small.compress(4) == UINT32_MAX && small.overflows == 1,
           "compressor overflow returned an existing vertex");

    nodes.reset();
    for (u32 u = 0; u < 256; ++u)
        expect(nodes.compress(u) == u, "unexpected probe budget failure");
    expect(nodes.compress(256) == UINT32_MAX && nodes.nnodes == 256,
           "compressor exceeded its probe bound");
}

void check_parallel_cycle() {
    graph<word_t> ring(64, 64, 4, 23);
    ring.reset();
    for (u32 u = 0; u < PROOFSIZE / 2; ++u) {
        ring.add_compress_edge(u, u);
        ring.add_compress_edge((u + 1) % (PROOFSIZE / 2), u);
    }
    expect(ring.nsols == 1 && ring.sols[0][0] == 0, "zero endpoint pair lost from 32-cycle");
    ring.add_compress_edge(0, 0);
    expect(ring.nsols == 2 && ring.sols[1][0] == 1 && ring.sols[1][31] == 32,
           "parallel edge did not create a distinct proof ordinal");

    ring.steps_left = 0;
    ring.add_compress_edge(0, 0);
    expect(ring.search_limited, "bounded DFS failed to flag incomplete search");
}
}

int main() {
    try {
        check_compressor();
        check_parallel_cycle();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    std::puts("X10 compressor and host cycle checks passed");
}
