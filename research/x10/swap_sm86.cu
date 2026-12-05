// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string_view>

#include "tst/cuda_execution.hpp"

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
static_assert(TARI_C29_DEFAULT_NTRIMS == 50);

namespace {
using Clock = std::chrono::steady_clock;
using Proof = tst::c29s::Proof;
using FastSolver = std::unique_ptr<SolverCtx, decltype(&destroy_solver_ctx)>;

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

void check_cuda(cudaError_t status) {
    if (status != cudaSuccess)
        throw std::runtime_error(cudaGetErrorString(status));
}

FastSolver open_fast_solver(bool profile) {
    SolverParams params{};
    fill_default_params(&params);
    params.mutate_nonce = false;
    FastSolver solver(create_solver_ctx(&params), destroy_solver_ctx);
    if (!solver || !solver->trimmer.initsuccess || !solver->recoverIndexes)
        throw std::runtime_error("unable to allocate standalone workspace");
    solver->trimmer.x10_profile_buckets = profile;
    return solver;
}

struct Attempt {
    unsigned fault = 0;
    u32 survivors = 0;
    double trim_seconds = 0;
    double cpu_seconds = 0;
    double recovery_seconds = 0;
    std::vector<Proof> proofs;
};

Attempt try_fast(SolverCtx& solver, const tst::solver::Job& job) {
    Attempt attempt;
    const auto keys = tst::c29s::derive_keys(job.pre_pow, job.nonce);
    solver.trimmer.sipkeys = {keys[0], keys[1], keys[2], keys[3]};
    solver.trimmer.x10_nonce = job.nonce;
    solver.sols.clear();
    const unsigned clear = 0;
    const auto trim_start = Clock::now();
    check_cuda(cudaMemcpyToSymbol(x10_trim_fault, &clear, sizeof(clear)));
    const auto trim = solver.trim_copy_checked(0);
    check_cuda(trim.cuda_error);
    attempt.trim_seconds = seconds_since(trim_start);
    attempt.fault = solver.trimmer.x10_capacity_fault;
    if (trim.uncapped_nedges > MAXEDGES)
        attempt.fault |= X10_TAIL_CAPACITY;
    if (attempt.fault)
        return attempt;
    if (!trim.nedges) {
        attempt.fault = X10_EMPTY_TAIL;
        return attempt;
    }

    attempt.survivors = trim.nedges;
    const auto search_start = Clock::now();
    check_cuda(static_cast<cudaError_t>(solver.findcycles_copied_status(trim.nedges)));
    attempt.cpu_seconds = solver.last_host_search_sec;
    attempt.recovery_seconds = std::max(0.0, seconds_since(search_start) - attempt.cpu_seconds);
    attempt.fault = solver.x10_search_fault;
    if (attempt.fault)
        return attempt;

    for (std::size_t s = 0; s < solver.sols.size(); s += PROOFSIZE) {
        Proof proof;
        std::copy_n(solver.sols.begin() + s, proof.size(), proof.begin());
        if (!tst::c29s::verify(job.pre_pow, job.nonce, proof)) {
            attempt.fault = X10_INVALID_PROOF;
            return attempt;
        }
        attempt.proofs.push_back(proof);
    }
    std::sort(attempt.proofs.begin(), attempt.proofs.end());
    if (std::adjacent_find(attempt.proofs.begin(), attempt.proofs.end()) != attempt.proofs.end())
        attempt.fault = X10_INVALID_PROOF;
    return attempt;
}

void run_fallback(tst::cuda::CudaSolver& reference, const tst::solver::Job& job, Attempt& attempt) {
    constexpr tst::solver::Limits limits{8589934592ULL, 300000000000ULL, 64};
    auto result = reference.solve(job, limits);
    reference.release_resources();
    if (result.status != tst::solver::Status::complete || result.statistics.graphs_completed != 1)
        throw std::runtime_error(std::string("V2 fallback incomplete: ") + std::string(tst::solver::describe(result.status)));

    attempt.proofs.clear();
    attempt.survivors = static_cast<u32>(result.statistics.survivors);
    for (const auto& candidate : result.candidates) {
        if (candidate.identity != job.identity || candidate.nonce != job.nonce ||
            !tst::c29s::verify(job.pre_pow, job.nonce, candidate.edges))
            throw std::runtime_error("invalid V2 fallback proof or identity");
        attempt.proofs.push_back(candidate.edges);
    }
    std::sort(attempt.proofs.begin(), attempt.proofs.end());
    if (std::adjacent_find(attempt.proofs.begin(), attempt.proofs.end()) != attempt.proofs.end())
        throw std::runtime_error("duplicate V2 fallback proof");
}

int run(std::uint32_t first, std::uint32_t count, bool profile) {
    if (count == 0 || count > 128 || UINT32_MAX - first < count - 1)
        throw std::invalid_argument("expected 1 to 128 graph attempts within the uint32 nonce range");

    check_cuda(cudaSetDevice(0));
    cudaDeviceProp device{};
    check_cuda(cudaGetDeviceProperties(&device, 0));
    if (device.major != 8 || device.minor != 6)
        throw std::runtime_error("this research build requires an SM 8.6 GPU");

    const auto start = Clock::now();
    auto fast = open_fast_solver(profile);
    tst::cuda::SolverOptions options;
    options.v2 = true;
    tst::cuda::CudaSolver reference(options);
    unsigned proofs = 0;
    unsigned fallbacks = 0;
    for (u32 i = 0; i < count; ++i) {
        const auto nonce = first + i;
        const auto job = tst::solver::synthetic_job(0, nonce, {29});
        const auto graph_start = Clock::now();
        if (!fast)
            fast = open_fast_solver(profile);
        auto attempt = try_fast(*fast, job);
        double fallback_seconds = 0;
        if (attempt.fault) {
            std::printf("retry %u %u\n", nonce, attempt.fault);
            std::fflush(stdout);
            const auto fallback_start = Clock::now();
            fast.reset(); // V2 must never overlap the fast arena, even on the fault path.
            run_fallback(reference, job, attempt);
            fallback_seconds = seconds_since(fallback_start);
            ++fallbacks;
        }
        for (const auto& proof : attempt.proofs) {
            std::printf("proof %u", nonce);
            for (auto edge : proof)
                std::printf(" %u", edge);
            std::printf("\n");
            ++proofs;
        }
        std::printf("graph %u %u %u %zu %.6f %.6f %.6f %.6f %.6f\n",
                    nonce, attempt.fault, attempt.survivors, attempt.proofs.size(), attempt.trim_seconds,
                    attempt.cpu_seconds, attempt.recovery_seconds, fallback_seconds, seconds_since(graph_start));
        std::fflush(stdout);
    }
    fast.reset();
    check_cuda(cudaGetLastError());
    const double seconds = seconds_since(start);
    std::printf("%u graphs, %u proofs, %u fallbacks, %.6f seconds, %.3f graphs/s\n",
                count, proofs, fallbacks, seconds, count / seconds);
    return 0;
}
}

int main(int argc, char** argv) {
    const bool profile = argc == 4 && std::string_view(argv[3]) == "--profile-buckets";
    if (argc != 3 && !profile) {
        std::fprintf(stderr, "usage: tst_x10_swap FIRST_NONCE GRAPH_COUNT [--profile-buckets]\n");
        return 2;
    }
    try {
        return run(tst::c29s::parse_u32(argv[1]), tst::c29s::parse_u32(argv[2]), profile);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "X10 graph run failed: %s\n", error.what());
        return 1;
    }
}
