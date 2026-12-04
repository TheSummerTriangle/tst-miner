// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include "tst/solver.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
unsigned checks = 0;
void check(bool value, const char* message) {
    ++checks; if (!value) throw std::runtime_error(message);
}

void not_built_or_stub() {
    if (!tst::opencl::native_built()) {
        try {
            tst::opencl::OpenClSolver solver;
            (void)solver;
            throw std::runtime_error("expected not_built exception");
        } catch (const tst::opencl::Error& e) {
            check(e.code() == tst::opencl::ErrorCode::not_built, "wrong error code for not-built");
        }
        return;
    }
    // Built: solver should construct and return an empty result (no kernels in phase 3a)
    tst::opencl::OpenClSolver solver;
    check(solver.name() == std::string_view("opencl-cuckaroo29s"), "solver name wrong");
    const auto mem = solver.memory_required(tst::solver::Graph{10}, {});
    check(mem > 0, "memory_required returned zero");
    const auto job = tst::solver::synthetic_job(42, 0);
    const auto result = solver.solve(job);
    check(result.status == tst::solver::Status::complete, "stub solver not complete");
    check(result.candidates.empty(), "stub solver returned phantom candidates");
    check(result.statistics.graphs_started == 1, "graphs_started not set");
}

void fixture_format() {
#ifndef TST_SYNTHETIC_FIXTURE
    std::cerr << "note: TST_SYNTHETIC_FIXTURE not defined, skipping fixture test\n";
    return;
#else
    std::ifstream file(TST_SYNTHETIC_FIXTURE);
    if (!file) throw std::runtime_error("cannot open " TST_SYNTHETIC_FIXTURE);
    std::string pre_pow_hex, nonce_str, edges_str, difficulty_str;
    if (!std::getline(file, pre_pow_hex) || !std::getline(file, nonce_str) ||
        !std::getline(file, edges_str) || !std::getline(file, difficulty_str))
        throw std::runtime_error("fixture has fewer than 4 lines");
    const auto pre_pow   = tst::c29s::parse_hex(pre_pow_hex);
    const auto nonce     = tst::c29s::parse_u32(nonce_str);
    const auto edges     = tst::c29s::parse_proof(edges_str);
    const auto difficulty = tst::c29s::parse_difficulty(difficulty_str);
    check(edges.size() == 32, "fixture does not have 32 edges");
    const auto result = tst::c29s::verify(pre_pow, nonce, edges, difficulty);
    check(result.error == tst::c29s::Error::ok,
          "fixture failed consensus verify");
#endif
}
}

int main() {
    try {
        not_built_or_stub();
        fixture_format();
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n'; return 1;
    }
    std::cout << checks << " opencl solver assertions passed\n";
    return 0;
}
