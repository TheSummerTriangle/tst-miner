// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include "tst/solver.hpp"
#include "oracle.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
unsigned checks = 0;
bool batched_mode=false,profile_mode=false,early_mode=false,hash_batch_mode=false,efficiency_mode=false,pipeline_mode=false,indexing_mode=false,deferred_mode=false,compact_mode=false,probe_mode=false,active_tail_mode=false;
void check(bool value, const char* message) {
    ++checks; if (!value) throw std::runtime_error(message);
}
template<class F> void invalid(F operation) {
    try { operation(); }
    catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("invalid request was accepted");
}

void host_only() {
    using namespace tst;
    opencl::OpenClSolver gpu;
    check(gpu.name() == std::string_view("opencl-cuckaroo29s"), "solver name");
    opencl::SolverOptions merged;merged.hash_batch=true;
    invalid([&] { (void)opencl::OpenClSolver(merged).memory_required({10},{}); });
    merged.batched=true;
    invalid([&] { (void)opencl::OpenClSolver(merged).memory_required({10},{}); });
    merged.early_trim=true;
    auto control=merged;control.hash_batch=false;
    check(opencl::OpenClSolver(merged).memory_required({29},{})==
          opencl::OpenClSolver(control).memory_required({29},{}), "hash batching must retain the memory budget");
    opencl::SolverOptions efficient;efficient.kernel_efficiency=true;
    invalid([&] { (void)opencl::OpenClSolver(efficient).memory_required({29},{}); });
    efficient.batched=true;efficient.early_trim=true;
    invalid([&] { (void)opencl::OpenClSolver(efficient).memory_required({29},{}); });
    efficient.hash_batch=true;
    auto efficient_control=efficient;efficient_control.kernel_efficiency=false;
    check(opencl::OpenClSolver(efficient).memory_required({29},{})==
          opencl::OpenClSolver(efficient_control).memory_required({29},{}),"full-pass execution must retain the memory budget");
    opencl::SolverOptions pipe;pipe.pipeline=true;
    invalid([&] { (void)opencl::OpenClSolver(pipe).memory_required({29},{}); });
    pipe.batched=true;pipe.early_trim=true;pipe.hash_batch=true;
    invalid([&] { (void)opencl::OpenClSolver(pipe).memory_required({29},{}); });
    pipe.kernel_efficiency=true;
    auto pipe_control=pipe;pipe_control.pipeline=false;
    check(opencl::OpenClSolver(pipe).memory_required({29},{})==
          opencl::OpenClSolver(pipe_control).memory_required({29},{})+16,"pipeline host snapshot budget");
    auto indexing=pipe;indexing.shard_indexing=true;
    check(opencl::OpenClSolver(indexing).memory_required({29},{})==
          opencl::OpenClSolver(pipe).memory_required({29},{}),"shard indexing preserves memory budget");
    indexing.pipeline=false;
    invalid([&] { (void)opencl::OpenClSolver(indexing).memory_required({29},{}); });
    auto deferred=pipe;deferred.shard_indexing=true;deferred.deferred_recovery=true;
    check(opencl::OpenClSolver(deferred).memory_required({29},{})==
          opencl::OpenClSolver(pipe).memory_required({29},{})+32ULL*16*8,"deferred target-pair memory budget");
    auto bad_deferred=pipe;bad_deferred.deferred_recovery=true;
    invalid([&] { (void)opencl::OpenClSolver(bad_deferred).memory_required({29},{}); });
    auto full_flags=deferred;
    auto compact_flags=full_flags;compact_flags.compact_edges=true;
    solver::Limits full_limits{8ULL*1024*1024*1024,1ULL<<40,64};
    const auto control_device=opencl::OpenClSolver(full_flags).device_memory_required({29},full_limits);
    const auto compact_device=opencl::OpenClSolver(compact_flags).device_memory_required({29},full_limits);
    check(control_device-compact_device==2ULL*32768*(17407ULL+12287ULL),
          "split-plane records must save two bytes per bucket slot");
    check(control_device==7791722504ULL && compact_device==5845696520ULL,
          "29-bit split-plane payload boundary");
    auto bad_compact=pipe;bad_compact.compact_edges=true;
    invalid([&] { (void)opencl::OpenClSolver(bad_compact).memory_required({29},{}); });
    auto bad_compact_split=compact_flags;bad_compact_split.trim_split_diagnostic=true;bad_compact_split.profiling=true;
    invalid([&] { (void)opencl::OpenClSolver(bad_compact_split).memory_required({29},{}); });
    auto bad_probe=pipe;bad_probe.batched=false;bad_probe.prototype_passes=1;
    invalid([&] { (void)opencl::OpenClSolver(bad_probe).memory_required({29},{}); });
    auto probe_flags=full_flags;probe_flags.prototype_passes=1;
    check(opencl::OpenClSolver(probe_flags).memory_required({29},full_limits)==
          opencl::OpenClSolver(full_flags).memory_required({29},full_limits),
          "bounded prototype must not change the planned payload");
    auto active=full_flags;active.active_tail=true;
    check(opencl::OpenClSolver(active).device_memory_required({29},full_limits)==
          control_device+738u*4+8ULL*32768,"active tail scratch and list budget");
    auto incompatible=active;incompatible.compact_edges=true;
    invalid([&] { (void)opencl::OpenClSolver(incompatible).memory_required({29},{}); });
    incompatible=active;incompatible.prototype_passes=8;
    invalid([&] { (void)opencl::OpenClSolver(incompatible).memory_required({29},{}); });
    const auto small = gpu.memory_required({10}, {});
    const auto full = gpu.memory_required({29}, {});
    opencl::SolverOptions optimized;optimized.batched=true;optimized.profiling=true;optimized.early_trim=true;
    check(opencl::OpenClSolver(optimized).memory_required({29},{})<=full,"early trimming must not increase payload");
    check(small > 0 && small < 8ULL * 1024 * 1024, "reduced memory bound");
    check(full > small && full < 7680ULL * 1024 * 1024, "29-bit memory must fit 7.5 GiB");
    for (unsigned bits : {0u, 5u, 30u, 64u})
        invalid([&] { (void)gpu.memory_required({bits}, {}); });
    for (unsigned count : {0u, 65u}) {
        solver::Limits limits; limits.max_solutions = count;
        invalid([&] { (void)gpu.memory_required({10}, limits); });
    }
    solver::Limits no_work; no_work.work_steps = 0;
    invalid([&] { (void)gpu.memory_required({10}, no_work); });
    for (unsigned rounds : {0u, 257u}) {
        opencl::SolverOptions options; options.trim_rounds = rounds;
        invalid([&] { opencl::OpenClSolver s(options); (void)s.memory_required({10}, {}); });
    }
    for (unsigned capacity : {0u, (1u << 20) + 1}) {
        opencl::SolverOptions options; options.survivor_capacity = capacity;
        invalid([&] { opencl::OpenClSolver s(options); (void)s.memory_required({10}, {}); });
    }
    for (unsigned chunk : {0u, 63u, 65u}) {
        opencl::SolverOptions options; options.chunk_edges = chunk;
        invalid([&] { opencl::OpenClSolver s(options); (void)s.memory_required({10}, {}); });
    }
    opencl::SolverOptions bad_device; bad_device.ordinal = -1;
    invalid([&] { opencl::OpenClSolver s(bad_device); (void)s.memory_required({10}, {}); });
    const auto job = solver::synthetic_job(0, 18, {10});
    std::stop_source stopped; stopped.request_stop();
    const auto cancelled = gpu.solve(job, {}, stopped.get_token());
    check(cancelled.status == solver::Status::cancelled && cancelled.candidates.empty() &&
          cancelled.statistics.graphs_started == 0, "pre-cancel must avoid device access");
    solver::Limits short_memory; short_memory.memory_bytes = small - 1;
    const auto bounded = gpu.solve(job, short_memory);
    check(bounded.status == solver::Status::memory_limit && bounded.candidates.empty() &&
          bounded.statistics.graphs_started == 0, "memory bound must precede device access");
    check(gpu.release_resources() >= 0, "empty resource release");
}

struct Fixture { tst::c29s::Bytes pre_pow; std::uint32_t nonce; tst::c29s::Proof proof; };
tst::c29s::Proof parse_fixed_proof(const std::string& text) {
    const auto parsed = tst::c29s::parse_proof(text);
    tst::c29s::Proof result{};
    check(parsed.size() == result.size(), "fixture proof length");
    std::copy(parsed.begin(), parsed.end(), result.begin());
    return result;
}
Fixture fixture() {
    std::ifstream file(TST_SYNTHETIC_FIXTURE);
    if (!file) throw std::runtime_error("cannot open synthetic positive fixture");
    std::string pre_pow, nonce, edges, difficulty;
    if (!std::getline(file, pre_pow) || !std::getline(file, nonce) ||
        !std::getline(file, edges) || !std::getline(file, difficulty))
        throw std::runtime_error("fixture has fewer than four lines");
    Fixture f{tst::c29s::parse_hex(pre_pow), tst::c29s::parse_u32(nonce), parse_fixed_proof(edges)};
    check(tst::c29s::verify(f.pre_pow, f.nonce, f.proof, tst::c29s::parse_difficulty(difficulty)).error ==
          tst::c29s::Error::ok, "synthetic fixture independent verification");
    tst::c29s::Hash hash{};
    check(oracle::verify(f.pre_pow, f.nonce, f.proof, hash) == 0, "synthetic fixture official Swap oracle");
    return f;
}

std::vector<tst::opencl::Survivor> cpu_survivors(const tst::solver::Job& job, unsigned passes) {
    const std::uint32_t n = 1u << job.graph.edge_bits, mask = n - 1;
    const auto keys = tst::c29s::derive_keys(job.pre_pow, job.nonce);
    std::vector<tst::opencl::Survivor> edges; edges.reserve(n);
    for (std::uint32_t base = 0; base < n; base += 64) {
        const auto block = tst::c29s::sipblock64(keys, base);
        for (unsigned i = 0; i < 64; ++i)
            edges.push_back({static_cast<std::uint32_t>(block[i]) & mask,
                             static_cast<std::uint32_t>(block[i] >> 32) & mask, base + i});
    }
    std::vector<unsigned> degree(n);
    for (unsigned pass = 0; pass < passes; ++pass) {
        std::fill(degree.begin(), degree.end(), 0);
        for (const auto e : edges) ++degree[pass & 1 ? e.v : e.u];
        edges.erase(std::remove_if(edges.begin(), edges.end(), [&](auto e) {
            return degree[pass & 1 ? e.v : e.u] < 2;
        }), edges.end());
    }
    return edges;
}
std::vector<tst::c29s::Proof> proofs(const tst::solver::Result& result) {
    std::vector<tst::c29s::Proof> out;
    for (const auto& candidate : result.candidates) out.push_back(candidate.edges);
    std::sort(out.begin(), out.end()); return out;
}

tst::solver::Result bounded_solve(tst::opencl::OpenClSolver& gpu,
                                  const tst::solver::Job& job,
                                  const tst::solver::Limits& limits,
                                  unsigned seconds = 30) {
    std::stop_source cancellation;
    std::mutex mutex;
    std::condition_variable_any condition;
    std::jthread timer([&](std::stop_token stop) {
        std::unique_lock lock(mutex);
        condition.wait_for(lock, stop, std::chrono::seconds(seconds), [] { return false; });
        if (!stop.stop_requested()) cancellation.request_stop();
    });
    const auto result = gpu.solve(job, limits, cancellation.get_token());
    timer.request_stop();
    return result;
}

void native_reduced(const std::string& pci) {
    using namespace tst;
    check(opencl::native_built() && opencl::kernels_built(), "native OpenCL kernels required");
    const solver::Limits limits{64ULL * 1024 * 1024, 20'000'000, 64};
    for (unsigned bits : {10u, 12u}) {
        std::vector<opencl::Survivor> observed;
        opencl::SolverOptions options; options.batched=batched_mode;options.early_trim=early_mode;options.hash_batch=hash_batch_mode;options.kernel_efficiency=efficiency_mode;options.pipeline=pipeline_mode;options.shard_indexing=indexing_mode;options.compact_edges=compact_mode;options.profiling=profile_mode;options.pci_bus_id = pci; options.trim_rounds = 8;
        options.survivor_observer = [&](std::span<const opencl::Survivor> records) {
            observed.assign(records.begin(), records.end());
        };
        opencl::OpenClSolver gpu(options);
        bool first = true;
        for (const auto seed : {0ULL, 7ULL}) {
            const auto nonce = bits == 10 && seed == 0 ? 18u : 3u;
            const auto job = solver::synthetic_job(seed, nonce, {bits});
            observed.clear();
            const auto got = bounded_solve(gpu, job, limits);
            check(got.status == solver::Status::complete, "native reduced graph did not complete");
            check(got.statistics.graphs_started == 1 && got.statistics.graphs_completed == 1,
                  "native graph completion accounting");
            check(got.statistics.edges_generated == (1ULL << bits), "generation accounting");
            check(got.statistics.resources_reused == !first, "persistent resource reuse accounting");
            first = false;
            auto expected = cpu_survivors(job, 2 * options.trim_rounds);
            std::sort(observed.begin(), observed.end(), [](auto a, auto b) { return a.id < b.id; });
            check(observed == expected, "GPU survivors differ from CPU reference");
            check(got.statistics.survivors == expected.size(), "survivor accounting");
            const auto reference = solver::CpuReferenceSolver{}.solve(job, limits);
            check(reference.status == solver::Status::complete, "CPU comparison did not complete");
            check(proofs(got) == proofs(reference), "GPU proof set differs from CPU reference");
            for (const auto& candidate : got.candidates)
                check(solver::validate_candidate(job, candidate) == c29s::Error::ok, "GPU candidate verification");
            if (bits == 10 && seed == 0) {
                const auto known = parse_fixed_proof("1,3,25,35,73,81,87,92,116,162,178,185,201,214,297,407,410,471,501,511,534,585,735,744,748,766,790,847,894,927,962,975");
                const auto set = proofs(got);
                check(std::find(set.begin(), set.end(), known) != set.end(), "known reduced deterministic proof missing");
            }
        }
        // A previously allocated workspace must still honor cancellation and bounds.
        const auto job = solver::synthetic_job(0, 18, {bits});
        std::stop_source stop; stop.request_stop();
        const auto cancelled = gpu.solve(job, limits, stop.get_token());
        check(cancelled.status == solver::Status::cancelled && cancelled.candidates.empty(), "reused pre-cancel");
        auto short_work = limits; short_work.work_steps = 1;
        const auto bounded = bounded_solve(gpu, job, short_work);
        check(bounded.status == solver::Status::work_limit && bounded.candidates.empty(), "native work bound");
        check(gpu.release_resources() >= 0, "native resource release");
    }
    opencl::SolverOptions tiny; tiny.batched=batched_mode;tiny.early_trim=early_mode;tiny.hash_batch=hash_batch_mode;tiny.kernel_efficiency=efficiency_mode;tiny.pipeline=pipeline_mode;tiny.shard_indexing=indexing_mode;tiny.compact_edges=compact_mode;tiny.profiling=profile_mode;tiny.pci_bus_id = pci; tiny.trim_rounds = 1; tiny.survivor_capacity = 1;
    opencl::OpenClSolver overflowing(tiny);
    bool rejected = false;
    try { (void)bounded_solve(overflowing, solver::synthetic_job(0, 18, {10}), limits); }
    catch (const opencl::Error& error) { rejected = error.code() == opencl::ErrorCode::overflow; }
    check(rejected, "survivor overflow must invalidate the graph");
    opencl::SolverOptions small_buckets;small_buckets.pci_bus_id=pci;
    small_buckets.batched=batched_mode;small_buckets.early_trim=early_mode;small_buckets.hash_batch=hash_batch_mode;small_buckets.kernel_efficiency=efficiency_mode;small_buckets.pipeline=pipeline_mode;small_buckets.shard_indexing=indexing_mode;small_buckets.compact_edges=compact_mode;
    small_buckets.diagnostic_bucket_capacity=64;
    opencl::OpenClSolver bucket_overflow(small_buckets);
    rejected=false;
    try {(void)bounded_solve(bucket_overflow,solver::synthetic_job(0,3,{15}),limits);}
    catch(const opencl::Error& e) {rejected=e.code()==opencl::ErrorCode::overflow;}
    check(rejected,"bucket overflow must reject rather than silently drop edges");
}

void native_shards_and_cancellation(const std::string& pci) {
    using namespace tst;
    const solver::Limits limits{64ULL * 1024 * 1024, 20'000'000, 64};
    // 15/16 bits cross two/four shards; 17 bits also uses two buckets per shard.
    for (unsigned bits : {15u, 16u, 17u}) {
        opencl::SolverOptions options; options.batched=batched_mode;options.early_trim=early_mode;options.hash_batch=hash_batch_mode;options.kernel_efficiency=efficiency_mode;options.pipeline=pipeline_mode;options.shard_indexing=indexing_mode;options.compact_edges=compact_mode;options.profiling=profile_mode;options.pci_bus_id = pci; options.trim_rounds = 8;
        options.chunk_edges = 64;
        std::vector<opencl::Survivor> observed;
        options.survivor_observer = [&](std::span<const opencl::Survivor> records) {
            observed.assign(records.begin(), records.end());
        };
        opencl::OpenClSolver gpu(options);
        const auto job = solver::synthetic_job(0, 3, {bits});
        const auto expected = cpu_survivors(job, 2 * options.trim_rounds);
        if (bits == 16) {
            std::stop_source cancellation;
            std::jthread timer([&] {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                cancellation.request_stop();
            });
            const auto cancelled = gpu.solve(job, limits, cancellation.get_token());
            check(cancelled.status == solver::Status::cancelled && cancelled.statistics.graphs_completed == 0,
                  "cold initialization cancellation did not return a partial graph");
        }
        const auto first = bounded_solve(gpu, job, limits);
        check(first.status == solver::Status::complete, "multi-shard reduced graph incomplete");
        check(observed == expected, "multi-shard survivors differ from CPU reference");
        if (bits == 16) {
            std::stop_source cancellation;
            std::jthread timer([&] {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                cancellation.request_stop();
            });
            const auto cancelled = gpu.solve(job, limits, cancellation.get_token());
            check(cancelled.status == solver::Status::cancelled, "in-flight cancellation did not stop graph");
            check(cancelled.statistics.graphs_completed == 0, "cancelled graph marked complete");
            check(cancelled.statistics.resources_reused, "in-flight cancellation did not use warm resources");
            observed.clear();
            const auto next = bounded_solve(gpu, job, limits);
            check(next.status == solver::Status::complete && next.statistics.resources_reused,
                  "workspace did not recover after in-flight cancellation");
            check(observed == expected && proofs(first) == proofs(next),
                  "cancellation contaminated the next graph");
        }
        check(gpu.release_resources() >= 0, "multi-shard cleanup");
    }
}

void native_pipeline_limits(const std::string& pci) {
    if(!pipeline_mode) return;
    using namespace tst;
    const solver::Limits limits{64ULL*1024*1024,20'000'000,64};
    const auto job=solver::synthetic_job(0,3,{15});
    const auto expected=cpu_survivors(job,16);
    for(bool recording:{false,true}) {
        opencl::SolverOptions opts;opts.pci_bus_id=pci;opts.batched=opts.early_trim=opts.hash_batch=opts.kernel_efficiency=opts.pipeline=true;opts.shard_indexing=indexing_mode;opts.compact_edges=compact_mode;
        opts.chunk_edges=64;opts.trim_rounds=8;opts.profiling=recording;
        opencl::ExecutionProfile execution;std::vector<opencl::Survivor> observed;
        bool cancelling=false;unsigned cancel_pass=8;std::stop_source cancel;
        opts.trim_dispatch_observer=[&](unsigned pass) {if(cancelling && pass==cancel_pass) cancel.request_stop();};
        opts.profile_observer=[&](const auto& p) {execution=p;};
        opts.survivor_observer=[&](auto records) {observed.assign(records.begin(),records.end());};
        opencl::OpenClSolver gpu(opts);
        auto short_work=limits;short_work.work_steps=512;
        const auto first=bounded_solve(gpu,job,short_work);
        check(first.status==solver::Status::work_limit && !first.statistics.graphs_completed,"partial async generation work limit");
        check(execution.status_copies==1 && execution.finish_calls==1,"pending generation snapshot was not drained");
        const auto good=bounded_solve(gpu,job,limits);
        check(good.status==solver::Status::complete && good.statistics.resources_reused && observed==expected,"async generation work-limit reuse contamination");
        short_work.work_steps=(1u<<15)+9*2;observed.clear();
        const auto later=bounded_solve(gpu,job,short_work);
        check(later.status==solver::Status::work_limit && !later.statistics.graphs_completed,"partial async trim work limit");
        check(execution.status_copies%2==1 && execution.finish_calls==1,"pending trim snapshot was not drained");
        const auto again=bounded_solve(gpu,job,limits);
        check(again.status==solver::Status::complete && observed==expected,"async trim work-limit reuse contamination");
        check(execution.read_bytes==execution.status_read_bytes+12*again.statistics.survivors,"async reduced read byte accounting");
        for(unsigned pass:{8u,9u}) {
            cancel_pass=pass;cancel=std::stop_source{};cancelling=true;observed.clear();
            const auto stopped=gpu.solve(job,limits,cancel.get_token());cancelling=false;
            check(stopped.status==solver::Status::cancelled && !stopped.statistics.graphs_completed && observed.empty(),
                  "pending paired trim cancellation published output");
            check(execution.status_copies%2==(pass==8 ? 1u : 0u) && execution.finish_calls==1,
                  "pending paired cancellation was not drained");
            const auto resumed=bounded_solve(gpu,job,limits);
            check(resumed.status==solver::Status::complete && observed==expected,"paired cancellation reuse contamination");
        }
        check(gpu.release_resources()>=0,"pipeline work-limit resource cleanup");
    }
    opencl::SolverOptions fault;fault.pci_bus_id=pci;
    fault.batched=fault.early_trim=fault.hash_batch=fault.kernel_efficiency=fault.pipeline=true;fault.shard_indexing=indexing_mode;fault.compact_edges=compact_mode;
    fault.trim_rounds=8;fault.diagnostic_late_bucket_capacity=1;
    bool pass8=false,pass9=false,published=false;
    fault.trim_dispatch_observer=[&](unsigned p) {pass8|=p==8;pass9|=p==9;};
    fault.survivor_observer=[&](auto) {published=true;};
    opencl::OpenClSolver overflow(fault);bool rejected=false;
    try {(void)bounded_solve(overflow,job,limits);}
    catch(const opencl::Error& e) {rejected=e.code()==opencl::ErrorCode::overflow;}
    check(rejected && pass8 && pass9 && !published,"paired trim overflow did not reject all queued output");
    fault.diagnostic_late_bucket_capacity=0;fault.survivor_capacity=1;pass8=pass9=false;
    opencl::OpenClSolver tiny(fault);rejected=false;
    try {(void)bounded_solve(tiny,job,limits);}
    catch(const opencl::Error& e) {rejected=e.code()==opencl::ErrorCode::overflow;}
    check(rejected && pass8 && pass9,"tiny tail did not fall back through late passes");
    auto stable_opts=fault;stable_opts.survivor_capacity=262144;stable_opts.trim_rounds=32;
    std::vector<opencl::Survivor> stable_records;
    stable_opts.survivor_observer=[&](auto records) {stable_records.assign(records.begin(),records.end());};
    opencl::OpenClSolver stable_gpu(stable_opts);
    const auto stable_job=solver::synthetic_job(0,3,{10});
    const auto stable_result=bounded_solve(stable_gpu,stable_job,limits);
    check(stable_result.status==solver::Status::complete && stable_result.statistics.trim_passes==30 &&
          stable_result.statistics.survivors==2 && stable_records==cpu_survivors(stable_job,64),
          "stability crossed on first snapshot of pair was mishandled");
}

void native_active_tail(const std::string& pci) {
    using namespace tst;
    const solver::Limits limits{64ULL*1024*1024,20'000'000,64};
    opencl::SolverOptions options;
    options.pci_bus_id=pci;options.active_tail=options.batched=options.profiling=true;
    options.early_trim=options.hash_batch=options.kernel_efficiency=options.pipeline=options.shard_indexing=true;
    options.trim_rounds=16;
    std::vector<opencl::Survivor> observed;
    opencl::ExecutionProfile profile;
    std::stop_source stop;
    bool cancel=false;
    options.survivor_observer=[&](auto records){observed.assign(records.begin(),records.end());};
    options.profile_observer=[&](const auto& result){profile=result;};
    options.trim_dispatch_observer=[&](unsigned pass){if(cancel && pass==8) stop.request_stop();};
    opencl::OpenClSolver gpu(options);
    for(unsigned bits:{10u,12u,15u,16u,17u}) {
        const auto job=solver::synthetic_job(0,3,{bits});
        std::cout<<"active_tail_reduced bits="<<bits<<std::endl;
        const auto result=bounded_solve(gpu,job,limits);
        check(result.status==solver::Status::complete && observed==cpu_survivors(job,32),
              "active tail reduced survivor multiset differs from CPU");
        check(profile.commands[static_cast<unsigned>(opencl::CommandKind::trimming)].commands==9,
              "active tail did not replace late trim dispatches");
        if(bits==10) check(result.statistics.trim_passes==29 && observed.size()==2,"active tail stability stop");
    }
    const auto job=solver::synthetic_job(0,3,{15});
    auto short_work=limits;short_work.work_steps=(1u<<15)+9*2;
    observed.clear();
    const auto bounded=bounded_solve(gpu,job,short_work);
    check(bounded.status==solver::Status::work_limit && bounded.statistics.trim_passes==9 &&
          bounded.statistics.work_steps==short_work.work_steps && observed.empty(),"active tail work limit");
    cancel=true;
    const auto stopped=gpu.solve(job,limits,stop.get_token());
    cancel=false;
    check(stopped.status==solver::Status::cancelled && observed.empty(),"active tail cancellation published output");
    const auto resumed=bounded_solve(gpu,job,limits);
    check(resumed.status==solver::Status::complete && resumed.statistics.resources_reused &&
          observed==cpu_survivors(job,32),"active tail cancelled workspace reuse");
    options.diagnostic_late_bucket_capacity=1;
    opencl::OpenClSolver overflow(options);
    observed.clear();
    bool rejected=false;
    try {(void)bounded_solve(overflow,job,limits);}
    catch(const opencl::Error& e) {rejected=e.code()==opencl::ErrorCode::overflow;}
    check(rejected && observed.empty(),"active tail overflow published output");
}

void native_deferred(const std::string& pci) {
    using namespace tst;
    const solver::Limits limits{64ULL*1024*1024,20'000'000,64};
    for(unsigned bits:{10u,12u}) {
        opencl::SolverOptions base;base.batched=base.early_trim=base.hash_batch=base.kernel_efficiency=base.pipeline=base.shard_indexing=true;
        base.compact_edges=compact_mode;base.pci_bus_id=pci;base.trim_rounds=8;
        auto control_options=base;auto deferred_options=base;deferred_options.deferred_recovery=true;
        opencl::OpenClSolver control(control_options),deferred(deferred_options);
        for(const auto seed:{0ULL,7ULL}) {
            const auto nonce=bits==10&&seed==0 ? 18u : 3u;
            const auto job=solver::synthetic_job(seed,nonce,{bits});
            const auto expected=solver::CpuReferenceSolver{}.solve(job,limits);
            check(expected.status==solver::Status::complete,"deferred CPU comparison did not complete");
            const auto eager=bounded_solve(control,job,limits);
            const auto lazy=bounded_solve(deferred,job,limits);
            check(lazy.status==solver::Status::complete || lazy.status==solver::Status::solution_limit,
                  "deferred reduced graph incomplete");
            check(eager.statistics.survivors==lazy.statistics.survivors,"deferred survivor count mismatch");
            check(proofs(eager)==proofs(lazy),"deferred proof set differs from eager control");
            check(proofs(lazy)==proofs(expected),"deferred proof set differs from CPU reference");
            check(lazy.statistics.deferred_search_graphs==1,"deferred search not accounted");
            if(lazy.statistics.endpoint_cycles_found==0)
                check(lazy.statistics.targeted_recovery_graphs==0 && lazy.statistics.targeted_recovery_fallbacks==0,
                      "zero-cycle graph performed an ID sweep");
            else
                check(lazy.statistics.targeted_recovery_graphs+lazy.statistics.targeted_recovery_fallbacks>=1,
                      "candidate graph did not recover or fall back");
            for(const auto& candidate:lazy.candidates)
                check(solver::validate_candidate(job,candidate)==c29s::Error::ok,"deferred candidate verification");
            const auto again=bounded_solve(deferred,job,limits);
            check(again.status==lazy.status && again.statistics.resources_reused &&
                  proofs(again)==proofs(lazy),"deferred reuse contamination");
        }
        const auto job=solver::synthetic_job(0,18,{bits});
        auto short_work=limits;short_work.work_steps=1;
        const auto bounded=bounded_solve(deferred,job,short_work);
        check(bounded.status==solver::Status::work_limit && bounded.candidates.empty(),"deferred work bound");
        std::stop_source stop;stop.request_stop();
        const auto cancelled=deferred.solve(job,limits,stop.get_token());
        check(cancelled.status==solver::Status::cancelled && cancelled.candidates.empty(),"deferred pre-cancel");
        const auto recovered=bounded_solve(deferred,job,limits);
        check(recovered.status==solver::Status::complete,"deferred reuse after cancellation");
        // A one-solution cap on a multi-cycle graph must fall back rather than
        // silently select a different candidate subset.
        auto one=limits;one.max_solutions=1;
        opencl::SolverOptions one_control=control_options,one_deferred=deferred_options;
        opencl::OpenClSolver eager_one(one_control),lazy_one(one_deferred);
        const auto eager_result=bounded_solve(eager_one,job,one);
        const auto lazy_result=bounded_solve(lazy_one,job,one);
        check(proofs(eager_result)==proofs(lazy_result),"deferred max-solution selection mismatch");
        if(bits==10) {
            opencl::SolverOptions forced_fallback=deferred_options;
            forced_fallback.diagnostic_deferred_duplicate_target=true;
            opencl::OpenClSolver fallback(forced_fallback);
            const auto forced=bounded_solve(fallback,job,limits);
            check(forced.status==solver::Status::complete && proofs(forced)==proofs(recovered),
                  "incomplete target mapping did not fall back to eager recovery");
            check(forced.statistics.targeted_recovery_graphs==1 &&
                  forced.statistics.targeted_recovery_fallbacks==1,"deferred fallback accounting");
            check(fallback.release_resources()>=0,"forced fallback cleanup");
        }
        check(deferred.release_resources()>=0 && control.release_resources()>=0,"deferred cleanup");
    }
}

void native_deferred_full(const std::string& pci,const Fixture& positive) {
    using namespace tst;
    opencl::SolverOptions options;options.batched=options.early_trim=options.hash_batch=options.kernel_efficiency=options.pipeline=options.shard_indexing=true;
    options.deferred_recovery=true;options.compact_edges=compact_mode;options.active_tail=active_tail_mode;options.pci_bus_id=pci;
    opencl::OpenClSolver gpu(options);
    const solver::Limits limits{8ULL*1024*1024*1024,1ULL<<40,64};
    const auto positive_job=solver::synthetic_job(0,41,{29});
    const auto with_proof=bounded_solve(gpu,positive_job,limits,300);
    check(with_proof.status==solver::Status::complete,"deferred full positive graph incomplete");
    const auto recovered=proofs(with_proof);
    check(std::find(recovered.begin(),recovered.end(),positive.proof)!=recovered.end(),
          "deferred full nonce-41 proof missing");
    check(with_proof.statistics.survivors==132054 && with_proof.statistics.deferred_search_graphs==1 &&
          with_proof.statistics.targeted_recovery_graphs==1 && with_proof.statistics.targeted_recovery_fallbacks==0 &&
          with_proof.statistics.endpoint_cycles_found>=1,"deferred full positive recovery accounting");
    for(const auto& candidate:with_proof.candidates) {
        c29s::Hash hash{};check(oracle::verify(positive_job.pre_pow,positive_job.nonce,candidate.edges,hash)==0,
                              "deferred full official Swap verification");
    }
    for(const auto nonce:{40u,42u}) {
        const auto job=solver::synthetic_job(0,nonce,{29});
        const auto result=bounded_solve(gpu,job,limits,300);
        check(result.status==solver::Status::complete && result.candidates.empty(),
              "deferred full negative graph did not complete");
        check(result.statistics.deferred_search_graphs==1 && result.statistics.targeted_recovery_graphs==0 &&
              result.statistics.targeted_recovery_fallbacks==0 && result.statistics.endpoint_cycles_found==0,
              "deferred full negative graph performed redundant ID recovery");
    }
    check(gpu.release_resources()>=0,"deferred full cleanup");
}

void native_compact_prototype(const std::string& pci) {
    using namespace tst;
    // Exact single/two-pass multiset parity at 15/16 bits (two/four shards).
    const solver::Limits reduced_limits{512ULL*1024*1024,1ULL<<40,64};
    for(unsigned bits:{15u,16u}) {
        for(unsigned passes:{1u,2u}) {
            opencl::SolverOptions base;
            base.batched=base.early_trim=base.hash_batch=base.kernel_efficiency=base.pipeline=base.shard_indexing=true;
            base.pci_bus_id=pci;base.trim_rounds=8;base.prototype_passes=passes;
            auto control_options=base,compact_options=base;
            compact_options.compact_edges=true;
            std::vector<opencl::Survivor> control_records,compact_records;
            control_options.survivor_observer=[&](std::span<const opencl::Survivor> r) {
                control_records.assign(r.begin(),r.end());
            };
            compact_options.survivor_observer=[&](std::span<const opencl::Survivor> r) {
                compact_records.assign(r.begin(),r.end());
            };
            opencl::OpenClSolver control(control_options),compact(compact_options);
            const auto job=solver::synthetic_job(0,3,{bits});
            const auto c=control.solve(job,reduced_limits);
            const auto k=compact.solve(job,reduced_limits);
            check(c.status==solver::Status::complete && k.status==solver::Status::complete,
                  "compact prototype did not complete");
            check(c.statistics.trim_passes==passes && k.statistics.trim_passes==passes,
                  "compact prototype pass accounting");
            check(c.statistics.edges_generated==(1ULL<<bits) && k.statistics.edges_generated==(1ULL<<bits),
                  "compact prototype generation accounting");
            check(c.statistics.survivors==k.statistics.survivors,
                  "compact prototype survivor count mismatch");
            check(control_records.size()==c.statistics.survivors &&
                  compact_records.size()==k.statistics.survivors,
                  "compact prototype observer population mismatch");
            const auto by_pair=[](auto& records) {
                std::sort(records.begin(),records.end(),[](const auto& a,const auto& b) {
                    return a.u!=b.u ? a.u<b.u : a.v<b.v;
                });
            };
            by_pair(control_records);by_pair(compact_records);
            check(control_records.size()==compact_records.size() &&
                  std::equal(control_records.begin(),control_records.end(),compact_records.begin(),
                             [](const auto& a,const auto& b) {return a.u==b.u && a.v==b.v;}),
                  "compact prototype survivor multiset differs from control");
            auto expected=cpu_survivors(job,passes);
            by_pair(expected);
            check(expected.size()==compact_records.size() &&
                  std::equal(expected.begin(),expected.end(),compact_records.begin(),
                             [](const auto& a,const auto& b) {return a.u==b.u && a.v==b.v;}),
                  "compact prototype survivor multiset differs from CPU reference");
            std::cout<<std::fixed<<std::setprecision(6)
                     <<"compact_prototype_reduced bits="<<bits<<" passes="<<passes
                     <<" control_survivors="<<c.statistics.survivors
                     <<" compact_survivors="<<k.statistics.survivors
                     <<" control_generation_s="<<c.statistics.generation_seconds
                     <<" compact_generation_s="<<k.statistics.generation_seconds
                     <<" control_trim_s="<<c.statistics.trimming_seconds
                     <<" compact_trim_s="<<k.statistics.trimming_seconds<<'\n';
            check(control.release_resources()>=0 && compact.release_resources()>=0,
                  "compact prototype cleanup");
        }
    }
    // Bounded full-size single-pass timing. No observer: the tail is not read
    // back, so this measures generation plus the densest filter/rebucket pass.
    // One controlled pair exposes split-store cost independently of clocks.
    // Reallocating the same multi-GiB footprint in one process is driver-cached,
    // so alternation across modes is measured by the external paired harness.
    {
        opencl::SolverOptions base;
        base.batched=base.early_trim=base.hash_batch=base.kernel_efficiency=base.pipeline=base.shard_indexing=true;
        base.pci_bus_id=pci;base.trim_rounds=8;base.prototype_passes=1;
        auto control_options=base,compact_options=base;
        compact_options.compact_edges=true;
        const solver::Limits limits{8ULL*1024*1024*1024,1ULL<<40,64};
        const auto job=solver::synthetic_job(0,41,{29});
        struct Arm {double generation,trimming;std::uint64_t survivors,payload;};
        std::array<Arm,2> arms{};
        std::array<std::vector<double>,2> generations,trimmings;
        for(unsigned pair=0;pair<1;++pair) {
            const bool compact_first=false;
            for(unsigned slot=0;slot<2;++slot) {
                const bool compact=(slot==0)!=compact_first;
                for(unsigned attempt=0;;++attempt) {
                    try {
                        opencl::OpenClSolver gpu(compact ? compact_options : control_options);
                        const auto result=gpu.solve(job,limits);
                        check(result.status==solver::Status::complete &&
                              result.statistics.trim_passes==1 &&
                              result.statistics.survivors>0 &&
                              result.statistics.survivors<(1ULL<<29),
                              "full-size compact prototype incomplete");
                        auto& arm=arms[compact ? 1 : 0];
                        arm={result.statistics.generation_seconds,result.statistics.trimming_seconds,
                             result.statistics.survivors,result.statistics.device_payload_bytes};
                        generations[compact ? 1 : 0].push_back(arm.generation);
                        trimmings[compact ? 1 : 0].push_back(arm.trimming);
                        check(gpu.release_resources()>=0,"full-size compact prototype cleanup");
                        break;
                    } catch(const opencl::Error& error) {
                        if(error.code()!=opencl::ErrorCode::memory_limit || attempt>=20) throw;
                        std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    }
                }
            }
            check(arms[0].survivors==arms[1].survivors,
                  "full-size compact prototype survivor mismatch");
            std::cout<<std::fixed<<std::setprecision(6)
                     <<"compact_prototype_full pair="<<pair+1
                     <<" order="<<(compact_first ? "compact/control" : "control/compact")
                     <<" survivors="<<arms[0].survivors
                     <<" control_generation_s="<<arms[0].generation
                     <<" compact_generation_s="<<arms[1].generation
                     <<" control_trim_s="<<arms[0].trimming
                     <<" compact_trim_s="<<arms[1].trimming<<'\n';
        }
        const auto central=[](std::vector<double> values) {
            std::sort(values.begin(),values.end());
            const auto middle=values.size()/2;
            return values.size()%2 ? values[middle] : (values[middle-1]+values[middle])/2;
        };
        std::cout<<std::fixed<<std::setprecision(6)
                 <<"compact_prototype_full_summary"
                 <<" control_generation_s="<<central(generations[0])
                 <<" compact_generation_s="<<central(generations[1])
                 <<" control_trim_s="<<central(trimmings[0])
                 <<" compact_trim_s="<<central(trimmings[1])
                 <<" control_device_payload="<<arms[0].payload
                 <<" compact_device_payload="<<arms[1].payload<<'\n';
    }
}

void native_full(const std::string& pci, const Fixture& positive) {
    using namespace tst;
    opencl::SolverOptions options; options.batched=batched_mode;options.early_trim=early_mode;options.hash_batch=hash_batch_mode;options.kernel_efficiency=efficiency_mode;options.pipeline=pipeline_mode;options.shard_indexing=indexing_mode;options.compact_edges=compact_mode;options.profiling=profile_mode;options.pci_bus_id = pci;
    opencl::OpenClSolver gpu(options);
    const auto job = solver::synthetic_job(0, 41, {29});
    check(job.pre_pow == positive.pre_pow && job.nonce == positive.nonce, "full fixture identity");
    const auto result = bounded_solve(gpu, job, {8ULL * 1024 * 1024 * 1024, 1ULL << 40, 64}, 300);
    check(result.status == solver::Status::complete, "full graph did not complete");
    const auto recovered = proofs(result);
    check(std::find(recovered.begin(), recovered.end(), positive.proof) != recovered.end(), "nonce-41 synthetic proof missing");
    for (const auto& candidate : result.candidates) {
        c29s::Hash hash{};
        check(oracle::verify(job.pre_pow, job.nonce, candidate.edges, hash) == 0, "full proof official Swap verification");
    }
    const auto& s = result.statistics;
    std::cout << std::fixed << std::setprecision(6) << "full nonce=41 survivors=" << s.survivors << " proofs=" << result.candidates.size()
              << " elapsed_seconds=" << s.elapsed_seconds << " generation_seconds=" << s.generation_seconds
              << " trimming_seconds=" << s.trimming_seconds << " recovery_seconds=" << s.recovery_seconds
              << " cpu_recovery_seconds=" << s.cpu_recovery_seconds
              << " initialization_seconds=" << s.initialization_seconds
              << " allocation_seconds=" << s.allocation_seconds
              << " trim_passes=" << s.trim_passes
              << " synchronizations=" << s.synchronizations
              << " host_payload_bytes=" << s.host_payload_bytes
              << " device_payload_bytes=" << s.device_payload_bytes << '\n';
}
void compare_full(const std::string& pci,const Fixture& positive,const std::string& capture,const std::string& compare) {
    using namespace tst;
    const auto job=solver::synthetic_job(0,41,{29});
    const solver::Limits limits{8ULL*1024*1024*1024,1ULL<<40,64};
    std::vector<opencl::Survivor> reference;
    std::vector<c29s::Proof> reference_proofs;
    if(!compare.empty()) {
        std::ifstream file(compare,std::ios::binary);reference.resize(132054);
        file.read(reinterpret_cast<char*>(reference.data()),static_cast<std::streamsize>(reference.size()*sizeof(opencl::Survivor)));
        check(file && file.peek()==std::char_traits<char>::eof(),"invalid saved control survivor records");
    }
    const bool batched=!compare.empty();
    {
        opencl::SolverOptions options;options.pci_bus_id=pci;options.batched=true;options.early_trim=early_mode || batched;options.hash_batch=hash_batch_mode;options.kernel_efficiency=efficiency_mode;options.pipeline=pipeline_mode;options.shard_indexing=indexing_mode;options.compact_edges=compact_mode;options.active_tail=active_tail_mode;options.profiling=true;
        opencl::ExecutionProfile profile;
        bool cancel_first_trim=false;unsigned cancel_target=0;
        std::stop_source trim_cancellation;
        std::chrono::steady_clock::time_point trim_request;
        options.trim_dispatch_observer=[&](unsigned pass) {
            if(cancel_first_trim && pass==cancel_target) {
                trim_request=std::chrono::steady_clock::now();trim_cancellation.request_stop();
            }
        };
        options.profile_observer=[&](const auto& p){profile=p;};
        options.survivor_observer=[&](std::span<const opencl::Survivor> records) {
            if(!batched) reference.assign(records.begin(),records.end());
            else check(std::equal(records.begin(),records.end(),reference.begin(),reference.end()),"full exact survivor mismatch");
        };
        opencl::OpenClSolver gpu(options);
        const auto result=bounded_solve(gpu,job,limits);
        check(result.status==solver::Status::complete && result.statistics.survivors==132054,"full graph incomplete/population mismatch");
        const auto recovered=proofs(result);
        check(std::find(recovered.begin(),recovered.end(),positive.proof)!=recovered.end(),"known nonce-41 proof missing");
        for(const auto& c:result.candidates) {
            c29s::Hash hash{};check(oracle::verify(job.pre_pow,job.nonce,c.edges,hash)==0,"official Swap oracle rejected proof");
        }
        check(profile.event_profiling && profile.commands[static_cast<unsigned>(opencl::CommandKind::trimming)].commands>0,"trim events missing");
        check(profile.device_execution_seconds>0 && profile.device_idle_gap_seconds>=0,"invalid event timing");
        std::cout<<std::fixed<<std::setprecision(6)<<"kernel_diagnostic shard_indexing="<<indexing_mode
                 <<" generation_device_s="<<profile.commands[static_cast<unsigned>(opencl::CommandKind::generation)].execution_seconds
                 <<" trim_device_s="<<profile.commands[static_cast<unsigned>(opencl::CommandKind::trimming)].execution_seconds
                 <<" first_trim_device_s="<<profile.trim_passes.front().kernel_seconds
                 <<" recovery_device_s="<<profile.commands[static_cast<unsigned>(opencl::CommandKind::recovery)].execution_seconds<<'\n';
        if(!batched) {
            std::ofstream file(capture,std::ios::binary);
            file.write(reinterpret_cast<const char*>(reference.data()),static_cast<std::streamsize>(reference.size()*sizeof(opencl::Survivor)));
            check(static_cast<bool>(file),"failed to save control survivors");
        } else {
            reference_proofs={positive.proof};
            check(recovered==reference_proofs,"full proof set mismatch");
            check(profile.kernel_dispatches==(active_tail_mode ? 142u : efficiency_mode ? 261u : hash_batch_mode ? 645u : 1541u) && profile.finish_calls==0,"unexpected full dispatch/finish count");
            check(profile.blocking_reads==(active_tail_mode ? 79u : pipeline_mode ? 138u : efficiency_mode ? 262u : 646u),"unexpected completion checkpoint count");
            check(profile.commands[static_cast<unsigned>(opencl::CommandKind::generation)].commands==(hash_batch_mode ? 64u : 512u) &&
                  profile.commands[static_cast<unsigned>(opencl::CommandKind::recovery)].commands==(hash_batch_mode ? 64u : 512u),
                  "unexpected hash dispatch count");
            check(profile.commands[static_cast<unsigned>(opencl::CommandKind::trimming)].commands==(active_tail_mode ? 9u : efficiency_mode ? 128u : 512u),
                  "unexpected trim dispatch count");
            check(profile.maximum_batch_wait_seconds<1.0,"full completed checkpoint exceeded one-second validation bound");
            check(profile.status_copies==(active_tail_mode ? 128u : pipeline_mode ? 248u : 0u) &&
                  profile.pipeline_waits==(active_tail_mode ? 64u : pipeline_mode ? 124u : 0u),"unexpected async checkpoint count");
            check(profile.read_bytes==profile.status_read_bytes+12*132054ULL,"read byte accounting mismatch");
            double gaps=0;for(const auto& c:profile.commands) gaps+=c.idle_before_seconds;
            check(std::abs(gaps-profile.device_idle_gap_seconds)<1e-6,"command idle-gap attribution mismatch");
            std::vector<bool> occupied(32768);
            for(const auto& e:reference) occupied[e.u>>14]=true;
            std::cout<<"final_empty_buckets="<<std::count(occupied.begin(),occupied.end(),false)<<" total_buckets=32768\n";
            // Request after the first (densest) trim dispatch is enqueued.
            // This exercises the enlarged full-pass window without timer guesses.
            cancel_first_trim=true;
            const auto stopped=gpu.solve(job,limits,trim_cancellation.get_token());
            const auto returned=std::chrono::steady_clock::now();
            cancel_first_trim=false;
            const auto latency=std::chrono::duration<double>(returned-trim_request).count();
            check(stopped.status==solver::Status::cancelled && !stopped.statistics.graphs_completed,"full in-flight cancellation failed");
            check(profile.commands[static_cast<unsigned>(opencl::CommandKind::trimming)].commands>0 &&
                  profile.commands[static_cast<unsigned>(opencl::CommandKind::recovery)].commands==0,"cancellation did not exercise trimming");
            check(latency>=0 && latency<1.0,"full cancellation exceeded 1-second validation bound");
            std::cout<<std::fixed<<std::setprecision(6)<<"trim_cancel_latency_seconds="<<latency
                     <<" maximum_batch_wait_seconds="<<profile.maximum_batch_wait_seconds<<'\n';
            const auto again=bounded_solve(gpu,job,limits);
            check(again.status==solver::Status::complete && again.statistics.resources_reused,"full cancelled workspace did not recover");
            check(proofs(again)==reference_proofs,"proof set contaminated by cancellation");
            if(pipeline_mode) {
                cancel_target=active_tail_mode ? 8u : 9u;trim_cancellation=std::stop_source{};cancel_first_trim=true;
                const auto late=gpu.solve(job,limits,trim_cancellation.get_token());
                const auto late_returned=std::chrono::steady_clock::now();cancel_first_trim=false;
                const auto late_latency=std::chrono::duration<double>(late_returned-trim_request).count();
                check(late.status==solver::Status::cancelled && !late.statistics.graphs_completed &&
                      profile.status_copies%2==0 && profile.finish_calls==(active_tail_mode ? 0u : 1u),"full paired cancellation/drain failed");
                check(late_latency>=0 && late_latency<1,"paired cancellation exceeded validation bound");
                std::cout<<"paired_trim_cancel_latency_seconds="<<late_latency<<'\n';
                const auto resumed=bounded_solve(gpu,job,limits);
                check(resumed.status==solver::Status::complete && resumed.statistics.resources_reused &&
                      proofs(resumed)==reference_proofs,"full paired cancellation reuse failed");
            }
        }
        check(gpu.release_resources()>=0,"full cleanup failed");
    }
}

}

int main(int argc, char** argv) {
    try {
        std::string pci,capture_file,compare_file; bool full = false,compare=false;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if((arg=="--capture-survivors" || arg=="--compare-survivors") && i+1<argc) {
                auto& path=arg=="--capture-survivors" ? capture_file : compare_file;
                if(!path.empty()) throw std::invalid_argument("duplicate survivor file");
                path=argv[++i];compare=true;
            }
            else if(arg=="--shard-indexing" && !indexing_mode) indexing_mode=true;
            else if(arg=="--deferred-recovery" && !deferred_mode) deferred_mode=true;
            else if(arg=="--compact-edges" && !compact_mode) compact_mode=true;
            else if(arg=="--active-tail" && !active_tail_mode) active_tail_mode=true;
            else if(arg=="--compact-probe" && !probe_mode) probe_mode=true;
            else if(arg=="--pipeline" && !pipeline_mode) pipeline_mode=true;
            else if(arg=="--kernel-efficiency" && !efficiency_mode) efficiency_mode=true;
            else if(arg=="--hash-batch" && !hash_batch_mode) hash_batch_mode=true;
            else if(arg=="--early-trim" && !early_mode) early_mode=true;
            else if(arg=="--batched" && !batched_mode) batched_mode=true;
            else if(arg=="--profile" && !profile_mode) profile_mode=true;
            else if (arg == "--native" && ++i < argc && pci.empty()) pci = argv[i];
            else if (arg == "--full" && !full) full = true;
            else throw std::invalid_argument("usage: tst-opencl-solver-tests [--native PCI-BDF [--batched] [--early-trim] [--hash-batch] [--kernel-efficiency] [--pipeline] [--shard-indexing] [--deferred-recovery] [--compact-edges] [--active-tail] [--compact-probe] [--profile] [--full | --capture-survivors FILE | --compare-survivors FILE]]");
        }
        if(compare && (capture_file.empty()==compare_file.empty())) throw std::invalid_argument("select one survivor file mode");
        if ((full || compare || probe_mode) && pci.empty()) throw std::invalid_argument("native modes require --native PCI-BDF");
        host_only();
        const auto positive = fixture();
        if(active_tail_mode && !pci.empty() && !full && !compare) native_active_tail(pci);
        else if(probe_mode) { native_compact_prototype(pci); }
        else if (!pci.empty() && !full && !compare) { native_reduced(pci); native_shards_and_cancellation(pci); native_pipeline_limits(pci); if(deferred_mode) native_deferred(pci); }
        if (!probe_mode && full) { if(deferred_mode) native_deferred_full(pci,positive); else native_full(pci, positive); }
        if(!probe_mode && compare) compare_full(pci,positive,capture_file,compare_file);
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n'; return 1;
    }
    std::cout << checks << " OpenCL solver assertions passed\n";
    return 0;
}
