// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include "tst/solver.hpp"
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>

namespace {
std::uint64_t number(std::string_view text) {
    std::uint64_t result = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size())
        throw std::invalid_argument("expected unsigned decimal integer");
    return result;
}
void help() {
    std::cout << "Usage: tst-opencl-solve (--plan | --run) [--seed N] [--nonce N] [--edge-bits N]\n"
                 "  [--device N] [--memory-bytes N] [--work-steps N] [--max-solutions N]\n"
                 "  [--trim-rounds N] [--survivors N] [--timeout-ms N] [--allow-full-size]\n"
                 "  [--graphs N] [--stop-after-proof]\n"
                 "Defaults: seed/nonce/device 0, bits 10, memory 8388608, work 1000000,\n"
                 "  solutions 16, trim rounds 64, survivors 262144, timeout 5000 ms.\n"
                 "Explicit offline synthetic work only, 1..128 consecutive nonces, no network.\n"
                 "--plan queries no driver. Execution accepts bits 6..14, or 29 with\n"
                 "--allow-full-size and explicit sufficient budgets.\n"
                 "Exit: 0 complete/plan, 1 backend error, 2 bad arguments, 3 bounded partial.\n";
}
}

int main(int argc, char** argv) {
    using namespace tst;
    try {
        if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) { help(); return 0; }
        bool run = false, plan_only = false, full = false, stop_after_proof = false;
        std::map<std::string_view, std::uint64_t> arguments;
        for (int i = 1; i < argc; ++i) {
            const std::string_view name(argv[i]);
            if (name == "--run" || name == "--plan" || name == "--allow-full-size" || name == "--stop-after-proof") {
                bool& flag = name == "--run" ? run : name == "--plan" ? plan_only :
                             name == "--allow-full-size" ? full : stop_after_proof;
                if (flag) throw std::invalid_argument("duplicate flag");
                flag = true; continue;
            }
            if (name != "--seed" && name != "--nonce" && name != "--edge-bits" && name != "--device" &&
                name != "--memory-bytes" && name != "--work-steps" && name != "--max-solutions" &&
                name != "--trim-rounds" && name != "--survivors" && name != "--timeout-ms" && name != "--graphs")
                throw std::invalid_argument("unknown option");
            if (++i == argc) throw std::invalid_argument("missing argument");
            if (!arguments.emplace(name, number(argv[i])).second) throw std::invalid_argument("duplicate option");
        }
        if (run == plan_only) throw std::invalid_argument("select exactly one of --run or --plan");
        const auto get = [&](std::string_view name, std::uint64_t fallback) {
            const auto found = arguments.find(name); return found == arguments.end() ? fallback : found->second;
        };
        const auto small = [&](std::string_view name, std::uint32_t fallback, std::uint64_t maximum) {
            const auto v = get(name, fallback);
            if (v == 0 || v > maximum) throw std::invalid_argument(std::string(name) + " out of range");
            return static_cast<std::uint32_t>(v);
        };

        const auto edge_bits = small("--edge-bits", 10, 29);
        const auto memory_bytes = get("--memory-bytes", 8 * 1024 * 1024);
        const auto work_steps = get("--work-steps", 1'000'000);
        const auto max_solutions = small("--max-solutions", 16, 64);
        const auto trim_rounds = small("--trim-rounds", 64, 256);
        const auto survivor_capacity = small("--survivors", 262144, 1u << 20);
        const auto device = static_cast<int>(get("--device", 0));
        const auto nonce_start = static_cast<std::uint32_t>(get("--nonce", 0));
        const auto seed = get("--seed", 0);
        const auto num_graphs = small("--graphs", 1, 128);
        const auto timeout_ms = get("--timeout-ms", 5000);

        if (edge_bits == 29 && !full)
            throw std::invalid_argument("full-size (edge-bits 29) requires --allow-full-size");
        if (edge_bits < 6 || edge_bits > 29)
            throw std::invalid_argument("--edge-bits must be 6..29");

        opencl::SolverOptions opts;
        opts.ordinal = device;
        opts.trim_rounds = trim_rounds;
        opts.survivor_capacity = survivor_capacity;
        opts.reserve_bytes = 512ULL * 1024 * 1024;

        const solver::Graph graph{edge_bits};
        const solver::Limits limits{memory_bytes, work_steps, max_solutions};

        if (plan_only) {
            // Plan mode: instantiate solver and query memory, no driver initialization
            try {
                opencl::OpenClSolver solver(opts);
                const auto required = solver.memory_required(graph, limits);
                std::cout << "plan edge_bits=" << edge_bits << " memory_required=" << required
                          << " budget=" << memory_bytes
                          << " fits=" << (required <= memory_bytes ? "yes" : "no") << '\n';
            } catch (const opencl::Error& e) {
                std::cout << "plan edge_bits=" << edge_bits << " budget=" << memory_bytes
                          << " backend=" << opencl::describe(e.code()) << '\n';
            }
            return 0;
        }

        // Run mode
        opencl::OpenClSolver solver(opts);
        bool any_partial = false;
        bool any_proof = false;
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(timeout_ms);

        for (std::uint32_t i = 0; i < num_graphs; ++i) {
            if (std::chrono::steady_clock::now() >= deadline) { any_partial = true; break; }
            const auto nonce = nonce_start + i;
            const auto job = solver::synthetic_job(seed, nonce, graph);
            std::stop_source stop;
            std::thread timer([&] {
                const auto remaining = deadline - std::chrono::steady_clock::now();
                if (remaining > std::chrono::milliseconds(0))
                    std::this_thread::sleep_for(remaining);
                stop.request_stop();
            });
            const auto result = solver.solve(job, limits, stop.get_token());
            stop.request_stop(); timer.join();

            const auto& s = result.statistics;
            std::cout << "nonce=" << nonce
                      << " status=" << solver::describe(result.status)
                      << " graphs_started=" << s.graphs_started
                      << " solutions=" << result.candidates.size()
                      << " elapsed=" << std::fixed << std::setprecision(3) << s.elapsed_seconds << "s\n";

            for (const auto& c : result.candidates) {
                if (edge_bits == 29) {
                    const auto vr = c29s::verify(job.pre_pow, c.nonce, c.edges);
                    std::cout << "  proof nonce=" << c.nonce
                              << " verify=" << c29s::describe(vr.error) << '\n';
                }
                if (stop_after_proof && !result.candidates.empty()) { any_proof = true; break; }
            }
            if (result.status == solver::Status::cancelled) { any_partial = true; break; }
            if (any_proof) break;
        }
        return any_partial ? 3 : 0;
    } catch (const opencl::Error& error) {
        std::cerr << opencl::describe(error.code()) << ": " << error.what()
                  << " native=" << error.native_code() << '\n';
        return 1;
    } catch (const std::invalid_argument& e) { std::cerr << "Invalid arguments: " << e.what() << '\n'; return 2; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
