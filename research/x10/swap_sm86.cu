// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

#include "tail_pipeline.hpp"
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
using x10::Clock;
using x10::seconds_since;
using Proof = tst::c29s::Proof;
using FastSolver = std::unique_ptr<SolverCtx, decltype(&destroy_solver_ctx)>;

void check_cuda(cudaError_t status) {
    if (status != cudaSuccess)
        throw std::runtime_error(cudaGetErrorString(status));
}

FastSolver open_fast_solver(bool profile) {
    // The SM 8.6 build's 64-register cap lets two 512-thread seed blocks
    // fit in the SM register file. SeedA still covers the full nonce domain.
    constexpr u32 seed_threads = 512;
    constexpr u32 seed_edges_per_block = seed_threads * EDGE_BLOCK_SIZE;
    static_assert(NEDGES % seed_edges_per_block == 0);

    SolverParams params{};
    fill_default_params(&params);
    params.mutate_nonce = false;
    params.genablocks = NEDGES / seed_edges_per_block;
    params.genatpb = seed_threads;
    params.genbtpb = seed_threads;
    FastSolver solver(create_solver_ctx(&params), destroy_solver_ctx);
    if (!solver || !solver->trimmer.initsuccess || !solver->recoverIndexes)
        throw std::runtime_error("unable to allocate standalone workspace");
    solver->trimmer.x10_profile_buckets = profile;
    return solver;
}

struct GraphAttempt {
    tst::solver::Job job;
    siphash_keys keys;
    Clock::time_point start;
    x10::TailTiming timing;
    unsigned fault = 0;
    u32 survivors = 0;
    double recovery_seconds = 0;
    double fallback_seconds = 0;
    // Borrowed until CPU search finishes. Recovery inputs are owned here.
    const uint2* edges = nullptr;
    graph<word_t>* search_graph = nullptr;
    X10CycleCandidates cycles;
    std::vector<Proof> proofs;
};

void trim_fast(SolverCtx& solver, GraphAttempt& attempt, uint2* edges) {
    solver.trimmer.sipkeys = attempt.keys;
    solver.trimmer.x10_nonce = attempt.job.nonce;
    const unsigned clear = 0;
    attempt.timing.trim.begin = Clock::now();
    check_cuda(cudaMemcpyToSymbol(x10_trim_fault, &clear, sizeof(clear)));
    const auto trim = solver.trim_copy_to_checked(edges, 0);
    attempt.timing.trim.end = Clock::now();
    check_cuda(trim.cuda_error);
    attempt.fault = solver.trimmer.x10_capacity_fault;
    if (trim.uncapped_nedges > MAXEDGES)
        attempt.fault |= X10_TAIL_CAPACITY;
    if (attempt.fault)
        return;
    if (!trim.nedges) {
        attempt.fault = X10_EMPTY_TAIL;
        return;
    }
    attempt.survivors = trim.nedges;
    attempt.edges = edges;
    attempt.search_graph = &solver.cg;
}

void recover_fast(SolverCtx& solver, GraphAttempt& attempt) {
    std::vector<u32> recovered;
    check_cuda(static_cast<cudaError_t>(
        solver.x10_recover_candidates(attempt.cycles, attempt.keys, recovered, attempt.fault)));
    if (attempt.fault)
        return;

    for (std::size_t s = 0; s < recovered.size(); s += PROOFSIZE) {
        Proof proof;
        std::copy_n(recovered.begin() + s, proof.size(), proof.begin());
        if (!tst::c29s::verify(attempt.job.pre_pow, attempt.job.nonce, proof)) {
            attempt.fault = X10_INVALID_PROOF;
            return;
        }
        attempt.proofs.push_back(proof);
    }
    std::sort(attempt.proofs.begin(), attempt.proofs.end());
    if (std::adjacent_find(attempt.proofs.begin(), attempt.proofs.end()) != attempt.proofs.end())
        attempt.fault = X10_INVALID_PROOF;
}

void run_fallback(tst::cuda::CudaSolver& reference, GraphAttempt& attempt, std::stop_token stop) {
    constexpr tst::solver::Limits limits{8589934592ULL, 300000000000ULL, 64};
    const auto& job = attempt.job;
    auto result = reference.solve(job, limits, stop);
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

tst::cuda::SolverOptions fallback_options() {
    tst::cuda::SolverOptions options;
    options.v2 = true;
    return options;
}

struct RunOptions {
    bool async = true;
    bool profile = false;
    u32 timeout_ms = 55000;
};

class Batch {
public:
    using Attempt = GraphAttempt;

    Batch(u32 first, RunOptions options)
        : first_(first), options_(options), fast_(open_fast_solver(options.profile)) {
        if (options_.async)
            other_survivors_.emplace();
    }

    Attempt prepare(unsigned index, std::size_t slot) {
        Attempt attempt{};
        attempt.start = Clock::now();
        attempt.job = tst::solver::synthetic_job(0, first_ + index, {29});
        attempt.job.identity.generation = index;
        const auto keys = tst::c29s::derive_keys(attempt.job.pre_pow, attempt.job.nonce);
        attempt.keys = {keys[0], keys[1], keys[2], keys[3]};
        auto& solver = fast_solver();
        trim_fast(solver, attempt, slot == 0 ? solver.edges : other_survivors_->data);
        return attempt;
    }

    void search(Attempt& attempt, std::stop_token stop) {
        attempt.timing.search.begin = Clock::now();
        attempt.cycles = x10_find_cycle_candidates(*attempt.search_graph, attempt.edges, attempt.survivors,
                                                   [stop] { return stop.stop_requested(); });
        attempt.timing.search.end = Clock::now();
        attempt.fault = attempt.cycles.fault;
        attempt.edges = nullptr;
        attempt.search_graph = nullptr;
    }

    void recover(Attempt& attempt) {
        if (!attempt.cycles.count)
            return;
        const auto start = Clock::now();
        recover_fast(fast_solver(), attempt);
        attempt.recovery_seconds = seconds_since(start);
    }

    void retry(Attempt& attempt, std::stop_token stop) {
        std::printf("retry %u %u\n", attempt.job.nonce, attempt.fault);
        std::fflush(stdout);
        const auto start = Clock::now();
        fast_.reset();
        check_cuda(cudaGetLastError());
        run_fallback(reference_, attempt, stop);
        attempt.fallback_seconds = seconds_since(start);
        ++fallbacks_;
    }

    void publish(const Attempt& attempt) {
        const auto nonce = attempt.job.nonce;
        if (nonce != first_ + completed_ || attempt.job.identity != tst::solver::Identity{0, completed_})
            throw std::logic_error("X10 graph completion out of order");

        for (const auto& proof : attempt.proofs) {
            std::printf("proof %u", nonce);
            for (auto edge : proof)
                std::printf(" %u", edge);
            std::printf("\n");
            ++proofs_;
        }
        std::printf("graph %u %u %u %zu %.6f %.6f %.6f %.6f %.6f\n",
                    nonce, attempt.fault, attempt.survivors, attempt.proofs.size(), attempt.timing.trim.seconds(),
                    attempt.timing.search.seconds(), attempt.recovery_seconds, attempt.fallback_seconds,
                    seconds_since(attempt.start));
        if (options_.async) {
            std::printf("tail %u %.6f %.6f\n", nonce, attempt.timing.next_trim_overlap_seconds,
                        attempt.timing.wait_seconds);
        }
        std::fflush(stdout);
        last_completion_ = Clock::now();
        if (++completed_ == 1)
            first_completion_ = last_completion_;
    }

    void summary(Clock::time_point start) const {
        const double seconds = seconds_since(start);
        const double steady = std::chrono::duration<double>(last_completion_ - first_completion_).count();
        if (completed_ > 1 && steady > 0)
            std::printf("steady %u %.6f %.3f graphs/s\n", completed_ - 1, steady, (completed_ - 1) / steady);
        std::printf("%u graphs, %u proofs, %u fallbacks, %.6f seconds, %.3f graphs/s\n",
                    completed_, proofs_, fallbacks_, seconds, completed_ / seconds);
    }

    void close() {
        fast_.reset();
        other_survivors_.reset();
    }

private:
    SolverCtx& fast_solver() {
        if (!fast_)
            fast_ = open_fast_solver(options_.profile);
        return *fast_;
    }

    u32 first_;
    RunOptions options_;
    FastSolver fast_;
    std::optional<X10HostSurvivors> other_survivors_;
    tst::cuda::CudaSolver reference_{fallback_options()};
    unsigned completed_ = 0;
    unsigned proofs_ = 0;
    unsigned fallbacks_ = 0;
    Clock::time_point first_completion_{}, last_completion_{};
};

int run(u32 first, u32 count, RunOptions options) {
    if (count == 0 || count > 128 || UINT32_MAX - first < count - 1)
        throw std::invalid_argument("expected 1 to 128 graph attempts within the uint32 nonce range");

    const auto start = Clock::now();
    std::stop_source stop;
    std::jthread deadline([&](std::stop_token timer_stop) {
        std::mutex mutex;
        std::condition_variable_any condition;
        std::unique_lock lock(mutex);
        condition.wait_until(lock, timer_stop, start + std::chrono::milliseconds(options.timeout_ms),
                             [] { return false; });
        if (!timer_stop.stop_requested())
            stop.request_stop();
    });

    check_cuda(cudaSetDevice(0));
    cudaDeviceProp device{};
    check_cuda(cudaGetDeviceProperties(&device, 0));
    if (device.major != 8 || device.minor != 6)
        throw std::runtime_error("this research build requires an SM 8.6 GPU");

    x10::check_cancelled(stop.get_token());
    Batch batch(first, options);
    x10::run_tails(batch, count, options.async, stop.get_token());
    batch.close();
    check_cuda(cudaGetLastError());
    deadline.request_stop();
    deadline.join();
    batch.summary(start);
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: tst_x10_swap FIRST_NONCE GRAPH_COUNT [--serial] [--profile-buckets] [--timeout-ms MS]\n");
        return 2;
    }
    try {
        RunOptions options;
        for (int i = 3; i < argc; ++i) {
            const std::string_view flag = argv[i];
            if (flag == "--serial") {
                options.async = false;
            } else if (flag == "--profile-buckets") {
                options.profile = true;
            } else if (flag == "--timeout-ms" && i + 1 < argc) {
                options.timeout_ms = tst::c29s::parse_u32(argv[++i]);
                if (options.timeout_ms == 0 || options.timeout_ms > 600000)
                    throw std::invalid_argument("timeout must be 1 to 600000 ms");
            } else {
                throw std::invalid_argument("invalid X10 option");
            }
        }
        return run(tst::c29s::parse_u32(argv[1]), tst::c29s::parse_u32(argv[2]), options);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "X10 graph run failed: %s\n", error.what());
        return 1;
    }
}
