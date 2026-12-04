// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include <chrono>

namespace tst::opencl {

bool kernels_built() noexcept { return false; }  // phase 3a: no kernels yet

struct OpenClSolver::Configuration {
    SolverOptions options;
    std::shared_ptr<Driver> driver;
};

OpenClSolver::OpenClSolver() : OpenClSolver(SolverOptions{}) {}
OpenClSolver::OpenClSolver(const SolverOptions& options) {
    auto config = std::make_shared<Configuration>();
    config->options = options;
    config->driver = native_driver();  // throws not_built when TST_HAS_OPENCL absent
    configuration_ = std::move(config);
}
OpenClSolver::~OpenClSolver() = default;
double OpenClSolver::release_resources() const { return 0.0; }

std::uint64_t OpenClSolver::memory_required(solver::Graph graph, const solver::Limits&) const {
    // Phase 3a estimate: two edge-endpoint buffers × 4 bytes/entry
    return 2ULL * (1ULL << graph.edge_bits) * 4;
}

solver::Result OpenClSolver::solve(const solver::Job&, const solver::Limits&,
                                    std::stop_token stop) const {
    if (stop.stop_requested()) return {solver::Status::cancelled, {}, {}};
    solver::Result result;
    result.status = solver::Status::complete;
    result.statistics.graphs_started = 1;
    result.statistics.graphs_completed = kernels_built() ? 1 : 0;
    return result;
}

} // namespace tst::opencl
