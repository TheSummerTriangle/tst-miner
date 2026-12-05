// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>

#include "tst/cuckaroo29s.hpp"

#ifdef _MSC_VER
#include <cstdlib>
#define __builtin_prefetch(...) ((void)0)
#define PORTABLE_ENDIAN_H__
#define htole32(x) (x)
#define htole64(x) (x)
#define le32toh(x) (x)
#define le64toh(x) (x)
#endif

#define SQUASH_OUTPUT 1
#define main tari_reference_main
#include "mean_c29.cu"
#undef main

static_assert(PROOFSIZE == 32 && EDGEBITS == 29);
static_assert(!TRIM_CUDA_GRAPH && !ROUND0_DST_HASH_DYNAMIC_BITS);
static_assert(!FUSE_FINAL_TAIL_CURRENT && LATE_ROUND_BPB == 1);

namespace {
void check_cuda(cudaError_t status) {
    if (status != cudaSuccess)
        throw std::runtime_error(cudaGetErrorString(status));
}

int run(std::uint32_t first, std::uint32_t count) {
    if (count == 0 || count > 128 || UINT32_MAX - first < count - 1)
        throw std::invalid_argument("expected 1 to 128 graph attempts within the uint32 nonce range");

    // Exact seed-0 synthetic job from solver::synthetic_job and the retained fixture.
    const auto pre_pow = tst::c29s::parse_hex(
        "545354204d696e65722073796e746865746963204375636b61726f6f3239732076310000000000000000");
    check_cuda(cudaSetDevice(0));
    cudaDeviceProp device{};
    check_cuda(cudaGetDeviceProperties(&device, 0));
    if (device.major != 8 || device.minor != 6)
        throw std::runtime_error("this research build requires an SM 8.6 GPU");

    SolverParams params{};
    fill_default_params(&params);
    params.mutate_nonce = false;
    std::unique_ptr<SolverCtx, decltype(&destroy_solver_ctx)> solver(
        create_solver_ctx(&params), destroy_solver_ctx);
    if (!solver || !solver->trimmer.initsuccess)
        throw std::runtime_error("unable to allocate standalone workspace");

    std::uint64_t total_survivors = 0;
    unsigned proofs = 0;
    const auto start = std::chrono::steady_clock::now();
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto nonce = first + i;
        const auto keys = tst::c29s::derive_keys(pre_pow, nonce);
        solver->trimmer.sipkeys = {keys[0], keys[1], keys[2], keys[3]};
        solver->sols.clear();
        unsigned trim_fault = 0;
        check_cuda(cudaMemcpyToSymbol(x10_trim_fault, &trim_fault, sizeof(trim_fault)));
        const auto trim = solver->trim_copy_checked(0);
        check_cuda(trim.cuda_error);
        check_cuda(cudaMemcpyFromSymbol(&trim_fault, x10_trim_fault, sizeof(trim_fault)));
        if (trim_fault || trim.uncapped_nedges > MAXEDGES)
            throw std::runtime_error("trim capacity exceeded for nonce " + std::to_string(nonce)
                                     + " (flags " + std::to_string(trim_fault) + ")");
        if (trim.nedges == 0)
            throw std::runtime_error("empty trim result requires investigation");
        const auto node_overflows = solver->cg.compressu->overflows + solver->cg.compressv->overflows;
        check_cuda(static_cast<cudaError_t>(solver->findcycles_copied_status(trim.nedges)));
        if (solver->cg.compressu->overflows + solver->cg.compressv->overflows != node_overflows
            || solver->cg.nsols == MAXSOLS)
            throw std::runtime_error("host graph or solution capacity reached");

        total_survivors += trim.nedges;
        for (std::size_t s = 0; s < solver->sols.size(); s += PROOFSIZE) {
            const std::span edges(solver->sols.data() + s, PROOFSIZE);
            const auto result = tst::c29s::verify(pre_pow, nonce, edges);
            if (!result)
                throw std::runtime_error(std::string(tst::c29s::describe(result.error)));
            std::printf("proof %u", nonce);
            for (auto edge : edges)
                std::printf(" %u", edge);
            std::printf("\n");
            ++proofs;
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%u graphs, %u proofs, %llu survivors, %.6f seconds, %.3f graphs/s\n",
                count, proofs, static_cast<unsigned long long>(total_survivors), seconds, count / seconds);
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: tst_x10_swap FIRST_NONCE GRAPH_COUNT\n");
        return 2;
    }
    try {
        return run(tst::c29s::parse_u32(argv[1]), tst::c29s::parse_u32(argv[2]));
    } catch (const std::exception& error) {
        std::fprintf(stderr, "X10 graph run failed: %s\n", error.what());
        return 1;
    }
}
