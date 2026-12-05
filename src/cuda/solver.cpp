// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Leaf peeling + incremental adjacency/DFS adapted from Tromp Cuckaroo mean.cu
// and graph.hpp; (c) 2013-2020 John Tromp, (c) 2018-2020 Jiri Vadura (photon)
// and John Tromp. GPL-2.0-or-later option selected; third_party/README.md.
#include "tst/cuda_execution.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <mutex>
#include <utility>

namespace tst::cuda {
namespace {
using Clock = std::chrono::steady_clock;
struct Timer {
    double& seconds;
    Clock::time_point begin = Clock::now();
    ~Timer() { seconds += std::chrono::duration<double>(Clock::now() - begin).count(); }
};
struct Halt { solver::Status status; };
class Control {
public:
    Control(const solver::Limits& limits, std::stop_token stop, solver::Result& result)
        : limits_(limits), stop_(stop), result_(result) {}
    void check() const { if (stop_.stop_requested()) throw Halt{solver::Status::cancelled}; }
    template<class F> void perform(std::uint64_t steps, F operation) {
        check();
        if (steps > limits_.work_steps - result_.statistics.work_steps) throw Halt{solver::Status::work_limit};
        operation(); result_.statistics.work_steps += steps; check();
    }
    void step() { perform(1, [] {}); }
private:
    const solver::Limits& limits_;
    std::stop_token stop_;
    solver::Result& result_;
};
void validate(solver::Graph graph, const solver::Limits& limits, const SolverOptions& options) {
    if (options.v2 && (options.bucketed_trimming || options.endpoint_locality || options.fused_rebucket))
        throw std::invalid_argument("V2 cannot be combined with V1 experiments");
    if (options.staged_seeding && !options.v2)
        throw std::invalid_argument("staged seeding requires the V2 pipeline");
    if (graph.edge_bits < 6 || graph.edge_bits > 29)
        throw std::invalid_argument("CUDA development graph bits must be 6..29");
    if (!limits.work_steps || !limits.max_solutions || limits.max_solutions > 64)
        throw std::invalid_argument("positive work budget and 1..64 solution slots required");
    if (options.ordinal < 0 || !options.trim_rounds || options.trim_rounds > 256 ||
        !options.survivor_capacity || options.survivor_capacity > (1u << 20) ||
        options.chunk_edges < 64 || options.chunk_edges > (1u << 20) || options.chunk_edges % 64)
        throw std::invalid_argument("invalid CUDA device, trim, survivor or aligned chunk options");
}
constexpr auto nil = std::numeric_limits<std::uint32_t>::max();
struct Link { std::uint32_t next, to; };
// Sorted original IDs make discovery independent of GPU compaction scheduling.
// Exact endpoint compression (no hashing collisions) bounds host storage by survivors.
class Recovery {
public:
    Recovery(algorithm::Survivor* records, std::uint32_t count, const solver::Job& job,
             const solver::Limits& limits, solver::Result& result, Control& control)
        : records_(records), count_(count), job_(job), limits_(limits), result_(result), control_(control),
          labels_(std::make_unique<std::uint32_t[]>(2ULL*count)),
          heads_(std::make_unique<std::uint32_t[]>(2ULL*count)),
          links_(std::make_unique<Link[]>(2ULL*count)),
          visited_(std::make_unique<std::uint8_t[]>(2ULL*count)) {}
    void run() {
        control_.check();
        std::sort(records_, records_ + count_, [](auto a, auto b) { return a.id < b.id; });
        const auto n = std::uint32_t{1} << job_.graph.edge_bits;
        for (std::uint32_t i = 0; i < count_; ++i) {
            control_.step();
            const auto& edge = records_[i];
            if (edge.id >= n || edge.u >= n || edge.v >= n || (i && edge.id == records_[i-1].id))
                throw Error(ErrorCode::driver, "GPU returned invalid/duplicate survivor IDs or endpoints");
            labels_[2ULL*i] = edge.u; labels_[2ULL*i+1] = edge.v + n;
        }
        std::sort(labels_.get(), labels_.get() + 2ULL*count_);
        const auto end = std::unique(labels_.get(), labels_.get() + 2ULL*count_);
        const auto nodes = static_cast<std::uint32_t>(end - labels_.get());
        std::fill_n(heads_.get(), 2ULL*count_, nil);
        for (std::uint32_t i = 0; i < count_; ++i) {
            control_.step();
            const auto& edge = records_[i];
            const auto u = static_cast<std::uint32_t>(std::lower_bound(labels_.get(), end, edge.u) - labels_.get());
            const auto v = static_cast<std::uint32_t>(std::lower_bound(labels_.get(), end, edge.v+n) - labels_.get());
            if (u >= nodes || v >= nodes) throw Error(ErrorCode::driver, "Endpoint compression failed");
            if (heads_[u] != nil && heads_[v] != nil) {
                path_[0] = edge.id;
                search(1, u, v);
            }
            links_[2ULL*i] = {heads_[u], v}; heads_[u] = 2*i;
            links_[2ULL*i+1] = {heads_[v], u}; heads_[v] = 2*i+1;
        }
    }
private:
    void search(unsigned length, std::uint32_t u, std::uint32_t destination) {
        control_.step();
        if (visited_[u]) return;
        if (u == destination) {
            if (length == solver::Graph::cycle_size) {
                solver::Candidate candidate{job_.identity, job_.nonce, path_};
                std::sort(candidate.edges.begin(), candidate.edges.end());
                if (solver::validate_candidate(job_, candidate) != c29s::Error::ok ||
                    (job_.graph.mainnet_parameters() && !c29s::verify(job_.pre_pow, job_.nonce, candidate.edges)))
                    throw Error(ErrorCode::driver, "Recovered GPU proof failed independent CPU verification");
                result_.candidates.push_back(candidate);
                if (result_.candidates.size() == limits_.max_solutions) throw Halt{solver::Status::solution_limit};
            }
            return;
        }
        if (length == solver::Graph::cycle_size) return;
        visited_[u] = 1;
        for (auto link = heads_[u]; link != nil; link = links_[link].next) {
            path_[length] = records_[link/2].id;
            search(length+1, links_[link].to, destination);
        }
        visited_[u] = 0;
    }
    algorithm::Survivor* records_;
    std::uint32_t count_;
    const solver::Job& job_;
    const solver::Limits& limits_;
    solver::Result& result_;
    Control& control_;
    std::unique_ptr<std::uint32_t[]> labels_, heads_;
    std::unique_ptr<Link[]> links_;
    std::unique_ptr<std::uint8_t[]> visited_;
    c29s::Proof path_{};
};
}
MemoryPlan memory_plan(solver::Graph graph, const solver::Limits& limits, const SolverOptions& options) {
    validate(graph, limits, options);
    MemoryPlan plan;
    plan.edges = std::uint32_t{1} << graph.edge_bits;
    plan.survivor_capacity = std::min(plan.edges, options.survivor_capacity);
    plan.edge_bytes=8ULL*plan.edges; plan.alive_bytes=plan.edges;
    // Device: endpoints 8N + live bytes N + one partition's degree array 4N.
    plan.fused_rebucket=options.fused_rebucket;
    plan.endpoint_locality=options.endpoint_locality || options.fused_rebucket;
    plan.buckets = (options.bucketed_trimming || plan.endpoint_locality) ? std::max(1u, plan.edges >> 12) : 0;
    // Reuse 4N degree bytes for bucket IDs; direct layout adds a 2N-byte endpoint
    // plane. Counts, exact offsets, scan groups and total/overflow status add
    // 1,050,636 metadata bytes at 29 bits.
    plan.degree_bytes = (plan.endpoint_locality ? 6ULL : 4ULL)*plan.edges;
    if (plan.fused_rebucket) plan.degree_bytes += 4ULL*plan.buckets;
    if (plan.buckets) plan.degree_bytes += 4ULL*(2*plan.buckets+1+(plan.buckets+255)/256+2);
    plan.device_bytes = 9ULL*plan.edges + plan.degree_bytes + 12ULL*plan.survivor_capacity + 4;
    // Host: records 12C + labels 8C + heads 8C + links 16C + visited 2C.
    plan.host_bytes = 46ULL*plan.survivor_capacity + limits.max_solutions*sizeof(solver::Candidate);
    if (options.v2) {
        plan.v2=true;
        plan.local_bits=std::min(graph.edge_bits,14u);
        const auto nodes=1u<<plan.local_bits;
        plan.buckets=plan.edges>>plan.local_bits;
        // Subtract one slot when multi-bucket to create odd uint2 strides, breaking
        // L2 cache partition aliasing (1152×128 and 768×128 byte strides map all
        // bucket-row starts to the same L2 slice when capacity is a round multiple).
        // Mirrors AMD Phase 3C.2 odd-stride fix; tested on reduced graphs only.
        const bool odd_stride=plan.buckets>1;
        plan.capacity_a=nodes+nodes/8-(odd_stride?1:0);
        plan.capacity_b=3*nodes/4-(odd_stride?1:0);
        plan.edge_bytes=8ULL*plan.buckets*plan.capacity_a;
        plan.alive_bytes=8ULL*plan.buckets*plan.capacity_b;
        plan.hash_slots=1;
        while (plan.hash_slots<2*plan.survivor_capacity) plan.hash_slots*=2;
        plan.degree_bytes=8ULL*plan.hash_slots+8ULL*plan.buckets+4;
        plan.device_bytes=plan.edge_bytes+plan.alive_bytes+plan.degree_bytes+12ULL*plan.survivor_capacity+4;
        if (options.staged_seeding) {
            // Two-level staged seeding (V3 feasibility): a transient coarse stage
            // keyed by the top row bits replaces the per-edge global scatter. One
            // row-group per 2^row_shift nodes keeps every block's destination
            // magazine table inside shared memory; the deferred trim buffer never
            // coexists with the coarse region. Column sub-splitting is rejected:
            // per-block column assignment concentrates all traffic when a chunk
            // yields fewer blocks than columns.
            plan.staged_seeding=true;
            const auto row_bits=std::min(7u,graph.edge_bits-1u);
            plan.coarse_rows=1u<<row_bits;
            plan.coarse_cols=1;
            plan.coarse_groups=plan.coarse_rows;
            const unsigned row_shift=graph.edge_bits-row_bits;
            if (row_shift>plan.local_bits+8u)
                throw std::invalid_argument("staged seeding geometry exceeds the magazine bound");
            const auto mean=static_cast<unsigned long long>(plan.edges)/plan.coarse_groups;
            const auto deviation=static_cast<unsigned long long>(std::sqrt(static_cast<double>(mean))+0.5);
            // Fail-closed headroom: V2's 12.5% plus eight Poisson deviations.
            plan.coarse_capacity=static_cast<unsigned>(mean+mean/8+8*deviation+16-1);
            plan.coarse_bytes=8ULL*plan.coarse_groups*plan.coarse_capacity;
        }
    }
    return plan;
}
namespace {
struct Resources {
    MemoryPlan plan{};
    std::shared_ptr<CleanupStatus> cleanup = std::make_shared<CleanupStatus>();
    std::unique_ptr<Session> session;
    Buffer edges, alive, degrees, survivors, counter;
    std::unique_ptr<Executor> executor;
    ~Resources() {
        // Executor must drain its stream under the owning context before buffers die.
        if (executor) {
            try { session->with_context([&] { executor.reset(); }); }
            catch (...) { cleanup->failures.fetch_add(1); executor.reset(); }
        }
    }
    void initialize(const MemoryPlan& p, const SolverOptions& options, std::shared_ptr<Driver> driver,
                    const ExecutorFactory& factory, std::stop_token stop, solver::Statistics& stats) {
        plan=p;
        { Timer timer{stats.context_seconds};
          session=std::make_unique<Session>(std::move(driver),options.ordinal,
              AllocationPolicy{p.device_bytes,options.reserve_bytes},stop,cleanup); }
        { Timer timer{stats.allocation_seconds};
          edges=session->allocate(p.edge_bytes,stop);
          // Staged seeding defers the trim buffer to the executor: the transient
          // coarse region replaces it during generation and the two never coexist.
          if (!p.staged_seeding) alive=session->allocate(p.alive_bytes,stop);
          degrees=session->allocate(p.degree_bytes,stop);
          survivors=session->allocate(12ULL*p.survivor_capacity,stop); counter=session->allocate(4,stop); }
        { Timer timer{stats.initialization_seconds};
          session->with_context([&] {
              Workspace w{edges.address(),alive.address(),degrees.address(),survivors.address(),counter.address()};
              executor=factory(w,p,cleanup);
              if (!executor) throw Error(ErrorCode::driver,"CUDA executor factory returned null");
          },stop); }
    }
};
void check_cleanup(const std::shared_ptr<CleanupStatus>& cleanup) {
    if (cleanup->failures.load())
        throw Error(ErrorCode::driver,"CUDA cleanup failure; session discarded",cleanup->last_native_error.load());
}
}
struct CudaSolver::Configuration {
    SolverOptions options;
    std::shared_ptr<Driver> driver;
    ExecutorFactory factory;
    mutable std::mutex mutex;
    mutable std::unique_ptr<Resources> resources;
    Configuration(SolverOptions o,std::shared_ptr<Driver> d,ExecutorFactory f)
        : options(o),driver(std::move(d)),factory(std::move(f)) {
        if (std::getenv("TST_CUDA_NO_PERSISTENCE")) options.reuse_resources=false;
    }
};
CudaSolver::CudaSolver() : CudaSolver(SolverOptions{}) {}
CudaSolver::CudaSolver(const SolverOptions& options) : CudaSolver(options, {}, native_executor) {}
CudaSolver::CudaSolver(const SolverOptions& options, std::shared_ptr<Driver> driver, ExecutorFactory factory)
    : configuration_(std::make_shared<Configuration>(options, std::move(driver), std::move(factory))) {
    validate({10}, {}, options);
    if (!configuration_->factory) throw std::invalid_argument("CUDA executor factory required");
}
CudaSolver::~CudaSolver() = default;
double CudaSolver::release_resources() const {
    std::unique_lock lock(configuration_->mutex,std::try_to_lock);
    if (!lock.owns_lock()) throw Error(ErrorCode::invalid_request,"CUDA solver is already executing");
    const auto begin=Clock::now();
    if (configuration_->resources) {
        auto cleanup=configuration_->resources->cleanup;
        configuration_->resources.reset(); check_cleanup(cleanup);
    }
    return std::chrono::duration<double>(Clock::now()-begin).count();
}
std::uint64_t CudaSolver::memory_required(solver::Graph graph, const solver::Limits& limits) const {
    return memory_plan(graph, limits, configuration_->options).total_bytes();
}
solver::Result CudaSolver::solve(const solver::Job& job, const solver::Limits& limits, std::stop_token stop) const {
    std::unique_lock lock(configuration_->mutex,std::try_to_lock);
    if (!lock.owns_lock()) throw Error(ErrorCode::invalid_request,"CUDA solver is already executing");
    auto& resources=configuration_->resources;
    const auto& options = configuration_->options;
    const auto plan = memory_plan(job.graph, limits, options);
    if (job.pre_pow.size() > c29s::max_pre_pow_bytes) throw std::invalid_argument("pre_pow exceeds verifier bound");
    solver::Result result;
    const auto begin = Clock::now();
    auto cleanup = std::make_shared<CleanupStatus>();
    bool graph_began=false;
    try {
        Control control(limits, stop, result);
        control.check();
        if (plan.peak_total_bytes() > limits.memory_bytes || plan.peak_total_bytes() > std::numeric_limits<std::size_t>::max())
            throw Halt{solver::Status::memory_limit};
        if (plan.edges > limits.work_steps) throw Halt{solver::Status::work_limit};
        result.candidates.reserve(limits.max_solutions);
        const auto slots = result.candidates.capacity()*sizeof(solver::Candidate);
        if (slots > limits.max_solutions*sizeof(solver::Candidate) &&
            slots - limits.max_solutions*sizeof(solver::Candidate) > limits.memory_bytes-plan.peak_total_bytes())
            throw Halt{solver::Status::memory_limit};
        if (resources && (resources->plan.v2!=plan.v2 || resources->plan.staged_seeding!=plan.staged_seeding || resources->plan.edges!=plan.edges || resources->plan.survivor_capacity!=plan.survivor_capacity || resources->plan.buckets!=plan.buckets || resources->plan.endpoint_locality!=plan.endpoint_locality || resources->plan.fused_rebucket!=plan.fused_rebucket)) {
            Timer timer{result.statistics.teardown_seconds};
            auto previous=resources->cleanup; resources.reset(); check_cleanup(previous);
        }
        result.statistics.resources_reused=bool(resources);
        if (!resources) {
            resources=std::make_unique<Resources>(); cleanup=resources->cleanup;
            auto driver = configuration_->driver ? configuration_->driver : native_driver();
            resources->initialize(plan,options,std::move(driver),configuration_->factory,stop,result.statistics);
        }
        cleanup=resources->cleanup;
        resources->session->with_context([&] {
                if (resources->session->memory(stop).free_bytes < options.reserve_bytes)
                    throw Error(ErrorCode::memory_limit,"Insufficient free VRAM reserve for next graph");
                auto& executor=resources->executor;
                { Timer timer{result.statistics.initialization_seconds}; graph_began=true; executor->begin_graph(); }
                result.statistics.device_payload_bytes = plan.device_bytes;
                result.statistics.host_payload_bytes = slots;
                result.statistics.workspace_peak_bytes = plan.device_bytes + slots;
                control.check();
                const auto chunks = [&](auto operation) {
                    for (std::uint32_t base = 0; base < plan.edges;) {
                        const auto count = std::min(options.chunk_edges, plan.edges-base);
                        control.perform(count, [&] { operation(base, count); });
                        base += count;
                    }
                };
                result.statistics.graphs_started = 1;
                {
                    Timer timer{result.statistics.generation_seconds};
                    const auto keys = c29s::derive_keys(job.pre_pow, job.nonce);
                    chunks([&](auto base, auto count) {
                        executor->generate(keys, base, count); result.statistics.edges_generated += count;
                    });
                }
                {
                    Timer timer{result.statistics.trimming_seconds};
                    std::uint32_t live = plan.edges;
                    for (unsigned round = 0; round < options.trim_rounds; ++round) {
                        std::uint64_t removed = 0;
                        for (unsigned side = 0; side < 2; ++side) {
                            chunks([&](auto base, auto count) { executor->clear_degrees(base, count); });
                            chunks([&](auto base, auto count) { executor->count_degrees(side, base, count); });
                            control.check(); executor->reset_counter();
                            chunks([&](auto base, auto count) { executor->filter(side, base, count); });
                            control.check();
                            const auto changed = executor->counter();
                            if (changed > plan.edges) throw Error(ErrorCode::driver, "Invalid trim counter");
                            if (changed > live) throw Error(ErrorCode::driver, "Trim count exceeds live population");
                            live -= changed;
                            removed += changed; ++result.statistics.trim_passes;
                        }
                        if (std::getenv("TST_CUDA_POPULATION")) std::cerr << "ACTIVE round=" << round+1 << " edges=" << live << '\n';
                        if (!removed) break;
                        { Timer compact_timer{result.statistics.compaction_seconds};
                          control.perform(executor->compaction_work(live), [&] {
                              executor->trim_round_done(live, options.chunk_edges, stop); }); }
                        control.check();
                    }
                }
                {
                    Timer timer{result.statistics.recovery_seconds};
                    control.check(); executor->reset_counter();
                    chunks([&](auto base, auto count) { executor->compact(base, count); });
                    control.check();
                    const auto count = executor->counter();
                    if (count > plan.edges) throw Error(ErrorCode::driver, "Invalid survivor counter");
                    result.statistics.survivors = count;
                    if (count > plan.survivor_capacity) throw Halt{solver::Status::memory_limit};
                    if (count) {
                        auto records = std::make_unique<algorithm::Survivor[]>(count);
                        control.perform(count, [&] { executor->read({records.get(), count}); });
                        Timer cpu_timer{result.statistics.cpu_recovery_seconds};
                        Recovery recovery(records.get(), count, job, limits, result, control);
                        result.statistics.host_payload_bytes = 46ULL*count + slots;
                        result.statistics.workspace_peak_bytes = plan.device_bytes + result.statistics.host_payload_bytes;
                        recovery.run();
                    }
                }
                control.check(); result.statistics.graphs_completed = 1;
                executor->on_solve_complete();
            }, stop);
    } catch (const Halt& halted) { result.status = halted.status; }
    catch (const Error& error) {
        if (error.code() == ErrorCode::cancelled) result.status = solver::Status::cancelled;
        else {
            if (resources) { cleanup=resources->cleanup; resources.reset(); }
            check_cleanup(cleanup); throw;
        }
    } catch (const std::bad_alloc&) { result.status = solver::Status::memory_limit; }
    catch (...) {
        if (resources) { cleanup=resources->cleanup; resources.reset(); }
        check_cleanup(cleanup); throw;
    }
    if (graph_began && resources && resources->executor) {
        const auto t=resources->executor->timings();
        result.statistics.transfer_seconds=t.transfer_seconds;
        result.statistics.synchronization_seconds=t.synchronization_seconds;
        result.statistics.transfers=t.transfers; result.statistics.synchronizations=t.synchronizations;
    }
    // Partial/cancelled/failed graphs never leave reusable state behind.
    if (resources && (!options.reuse_resources || result.status!=solver::Status::complete || stop.stop_requested())) {
        Timer timer{result.statistics.teardown_seconds};
        cleanup=resources->cleanup; resources.reset();
    }
    if (cleanup->failures.load() && resources) {
        Timer timer{result.statistics.teardown_seconds}; resources.reset();
    }
    check_cleanup(cleanup);
    // Cancellation also invalidates any candidates found just before job replacement.
    if (stop.stop_requested()) result.status = solver::Status::cancelled;
    if (result.status == solver::Status::cancelled) {
        if (resources) {
            Timer timer{result.statistics.teardown_seconds};
            cleanup=resources->cleanup; resources.reset(); check_cleanup(cleanup);
        }
        result.candidates.clear(); result.statistics.graphs_completed = 0;
    }
    result.statistics.elapsed_seconds = std::chrono::duration<double>(Clock::now()-begin).count();
    return result;
}
#ifndef TST_HAS_CUDA
bool kernels_built() noexcept { return false; }
std::unique_ptr<Executor> native_executor(const Workspace&, const MemoryPlan&, std::shared_ptr<CleanupStatus>) {
    throw Error(ErrorCode::not_built, "CUDA kernels were not built");
}
// Disabled-build stubs keep the gen2d/staged CLI factories linkable; the
// pre-existing missing v2 stub broke CPU-only tst-cuda-solve links.
std::unique_ptr<Executor> v2_executor(const Workspace&, const MemoryPlan&, std::shared_ptr<CleanupStatus>) {
    throw Error(ErrorCode::not_built, "CUDA kernels were not built");
}
std::unique_ptr<Executor> v3_executor(const Workspace&, const MemoryPlan&, std::shared_ptr<CleanupStatus>) {
    throw Error(ErrorCode::not_built, "CUDA kernels were not built");
}
#endif
} // namespace tst::cuda
