// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Leaf peeling + incremental adjacency/DFS adapted from Tromp Cuckaroo mean.cu
// and graph.hpp; (c) 2013-2020 John Tromp, (c) 2018-2020 Jiri Vadura (photon)
// and John Tromp. GPL-2.0-or-later option selected; third_party/README.md.
#include "tst/cuda_execution.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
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
    // Device: endpoints 8N + live bytes N + one partition's degree array 4N.
    plan.device_bytes = 13ULL*plan.edges + 12ULL*plan.survivor_capacity + 4;
    // Host: records 12C + labels 8C + heads 8C + links 16C + visited 2C.
    plan.host_bytes = 46ULL*plan.survivor_capacity + limits.max_solutions*sizeof(solver::Candidate);
    return plan;
}
struct CudaSolver::Configuration {
    SolverOptions options;
    std::shared_ptr<Driver> driver;
    ExecutorFactory factory;
};
CudaSolver::CudaSolver() : CudaSolver(SolverOptions{}) {}
CudaSolver::CudaSolver(const SolverOptions& options) : CudaSolver(options, {}, native_executor) {}
CudaSolver::CudaSolver(const SolverOptions& options, std::shared_ptr<Driver> driver, ExecutorFactory factory)
    : configuration_(std::make_shared<Configuration>(Configuration{options, std::move(driver), std::move(factory)})) {
    validate({10}, {}, options);
    if (!configuration_->factory) throw std::invalid_argument("CUDA executor factory required");
}
CudaSolver::~CudaSolver() = default;
std::uint64_t CudaSolver::memory_required(solver::Graph graph, const solver::Limits& limits) const {
    return memory_plan(graph, limits, configuration_->options).total_bytes();
}
solver::Result CudaSolver::solve(const solver::Job& job, const solver::Limits& limits, std::stop_token stop) const {
    const auto& options = configuration_->options;
    const auto plan = memory_plan(job.graph, limits, options);
    if (job.pre_pow.size() > c29s::max_pre_pow_bytes) throw std::invalid_argument("pre_pow exceeds verifier bound");
    solver::Result result;
    const auto begin = Clock::now();
    auto cleanup = std::make_shared<CleanupStatus>();
    try {
        Control control(limits, stop, result);
        control.check();
        if (plan.total_bytes() > limits.memory_bytes || plan.total_bytes() > std::numeric_limits<std::size_t>::max())
            throw Halt{solver::Status::memory_limit};
        if (plan.edges > limits.work_steps) throw Halt{solver::Status::work_limit};
        result.candidates.reserve(limits.max_solutions);
        const auto slots = result.candidates.capacity()*sizeof(solver::Candidate);
        if (slots > limits.max_solutions*sizeof(solver::Candidate) &&
            slots - limits.max_solutions*sizeof(solver::Candidate) > limits.memory_bytes-plan.total_bytes())
            throw Halt{solver::Status::memory_limit};
        auto driver = configuration_->driver ? configuration_->driver : native_driver();
        {
            Session session(driver, options.ordinal, {plan.device_bytes, options.reserve_bytes}, stop, cleanup);
            session.with_context([&] {
                auto edges = session.allocate(8ULL*plan.edges, stop);
                auto alive = session.allocate(plan.edges, stop);
                auto degrees = session.allocate(4ULL*plan.edges, stop);
                auto survivors = session.allocate(12ULL*plan.survivor_capacity, stop);
                auto counter = session.allocate(4, stop);
                result.statistics.device_payload_bytes = plan.device_bytes;
                result.statistics.host_payload_bytes = slots;
                result.statistics.workspace_peak_bytes = plan.device_bytes + slots;
                Workspace workspace{edges.address(), alive.address(), degrees.address(), survivors.address(), counter.address()};
                auto executor = configuration_->factory(workspace, plan, cleanup);
                if (!executor) throw Error(ErrorCode::driver, "CUDA executor factory returned null");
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
            }, stop);
        } // buffers/executor/primary context released before inspecting cleanup errors
    } catch (const Halt& halted) { result.status = halted.status; }
    catch (const Error& error) {
        if (error.code() == ErrorCode::cancelled) result.status = solver::Status::cancelled;
        else throw;
    } catch (const std::bad_alloc&) { result.status = solver::Status::memory_limit; }
    if (cleanup->failures.load())
        throw Error(ErrorCode::driver, "CUDA cleanup failure; session discarded", cleanup->last_native_error.load());
    // Cancellation also invalidates any candidates found just before job replacement.
    if (stop.stop_requested()) result.status = solver::Status::cancelled;
    if (result.status == solver::Status::cancelled) {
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
#endif
} // namespace tst::cuda
