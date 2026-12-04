// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/cuda_execution.hpp"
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
    const auto [end, error] = std::from_chars(text.data(), text.data()+text.size(), result);
    if (text.empty() || error != std::errc{} || end != text.data()+text.size())
        throw std::invalid_argument("expected unsigned decimal integer");
    return result;
}
void help() {
    std::cout << "Usage: tst-cuda-solve (--plan | --run) [--seed N] [--nonce N] [--edge-bits N]\n"
                 "  [--device N] [--memory-bytes N] [--work-steps N] [--max-solutions N]\n"
                 "  [--trim-rounds N] [--survivors N] [--timeout-ms N] [--allow-full-size]\n"
                 "Defaults: seed/nonce/device 0, bits 10, memory 8388608, work 1000000,\n"
                 "  solutions 16, trim rounds 64, survivors 262144, timeout 5000 ms.\n"
                 "Explicit offline synthetic work only, one graph, no network or CPU fallback.\n"
                 "--plan queries no driver. Execution accepts bits 6..14, or 29 with\n"
                 "--allow-full-size and explicit sufficient budgets. Maximum timeout 600000 ms.\n"
                 "Hardware is unverified. Reduced proofs are not mainnet validation.\n"
                 "Exit: 0 complete/plan, 1 backend error, 2 bad arguments, 3 bounded partial.\n";
}
}
int main(int argc, char** argv) {
    using namespace tst;
    try {
        if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) { help(); return 0; }
        bool run = false, plan_only = false, full = false;
        std::map<std::string_view, std::uint64_t> arguments;
        for (int i = 1; i < argc; ++i) {
            const std::string_view name(argv[i]);
            if (name == "--run" || name == "--plan" || name == "--allow-full-size") {
                bool& flag = name == "--run" ? run : name == "--plan" ? plan_only : full;
                if (flag) throw std::invalid_argument("duplicate flag"); flag = true; continue;
            }
            if (name != "--seed" && name != "--nonce" && name != "--edge-bits" && name != "--device" &&
                name != "--memory-bytes" && name != "--work-steps" && name != "--max-solutions" &&
                name != "--trim-rounds" && name != "--survivors" && name != "--timeout-ms")
                throw std::invalid_argument("unknown option");
            if (++i == argc) throw std::invalid_argument("missing argument");
            if (!arguments.emplace(name, number(argv[i])).second) throw std::invalid_argument("duplicate option");
        }
        if (run == plan_only) throw std::invalid_argument("select exactly one of --run or --plan");
        const auto get = [&](std::string_view name, std::uint64_t fallback) {
            const auto found = arguments.find(name); return found == arguments.end() ? fallback : found->second;
        };
        const auto small = [&](std::string_view name, std::uint32_t fallback, std::uint64_t maximum) {
            const auto value = get(name, fallback);
            if (value > maximum) throw std::invalid_argument("option exceeds integer/control bound");
            return static_cast<std::uint32_t>(value);
        };
        const auto bits = small("--edge-bits", 10, 29);
        if (bits < 6 || (bits > 14 && bits != 29)) throw std::invalid_argument("bits must be 6..14 or 29");
        if (run && bits == 29 && !full) throw std::invalid_argument("29-bit execution requires --allow-full-size");
        const auto nonce = small("--nonce", 0, 0xffffffffULL);
        cuda::SolverOptions options;
        options.ordinal = static_cast<int>(small("--device", 0, 0x7fffffff));
        options.trim_rounds = small("--trim-rounds", 64, 256);
        options.survivor_capacity = small("--survivors", 262144, 1u<<20);
        solver::Limits limits{get("--memory-bytes", 8*1024*1024), get("--work-steps", 1'000'000), small("--max-solutions", 16, 64)};
        const auto timeout = small("--timeout-ms", 5000, 600000);
        if (!timeout || !limits.memory_bytes || limits.memory_bytes > 12ULL*1024*1024*1024 || limits.work_steps > (1ULL<<40))
            throw std::invalid_argument("invalid finite timeout, memory or work bound");
        const auto plan = cuda::memory_plan({bits}, limits, options);
        if (plan_only) {
            std::cout << "{\"device_payload_bytes\":" << plan.device_bytes << ",\"host_payload_bound_bytes\":" << plan.host_bytes
                      << ",\"total_payload_bound_bytes\":" << plan.total_bytes()
                      << ",\"driver_overhead_included\":false,\"hardware_verified\":false}\n";
            return 0;
        }
        // Deadline is cooperative: synchronous driver calls cannot be preempted.
        std::stop_source stop;
        std::jthread deadline([&](std::stop_token timer_stop) {
            std::mutex mutex; std::condition_variable_any condition;
            std::unique_lock lock(mutex);
            condition.wait_for(lock, timer_stop, std::chrono::milliseconds(timeout), [] { return false; });
            if (!timer_stop.stop_requested()) stop.request_stop();
        });
        cuda::CudaSolver gpu(options);
        const auto result = gpu.solve(solver::synthetic_job(get("--seed", 0), nonce, {bits}), limits, stop.get_token());
        deadline.request_stop();
        const auto& s = result.statistics;
        std::cout << std::setprecision(12) << "{\"backend\":\"" << gpu.name()
                  << "\",\"synthetic\":true,\"mainnet_validation\":false,\"hardware_verified\":false,\"edge_bits\":" << bits
                  << ",\"status\":\"" << solver::describe(result.status) << "\",\"graphs_started\":" << s.graphs_started
                  << ",\"graphs_completed\":" << s.graphs_completed << ",\"edges_generated\":" << s.edges_generated
                  << ",\"work_steps\":" << s.work_steps << ",\"elapsed_seconds\":" << s.elapsed_seconds
                  << ",\"generation_seconds\":" << s.generation_seconds << ",\"trimming_seconds\":" << s.trimming_seconds
                  << ",\"recovery_seconds\":" << s.recovery_seconds
                  << ",\"compaction_seconds\":" << s.compaction_seconds
                  << ",\"cpu_recovery_seconds\":" << s.cpu_recovery_seconds << ",\"graphs_per_second\":"
                  << (s.elapsed_seconds > 0 ? static_cast<double>(s.graphs_completed)/s.elapsed_seconds : 0)
                  << ",\"device_payload_bytes\":" << s.device_payload_bytes << ",\"host_payload_bytes\":" << s.host_payload_bytes
                  << ",\"workspace_peak_bytes\":" << s.workspace_peak_bytes << ",\"survivors\":" << s.survivors
                  << ",\"trim_passes\":" << s.trim_passes << ",\"candidates\":[";
        for (std::size_t i = 0; i < result.candidates.size(); ++i) {
            if (i) std::cout << ',';
            const auto& candidate = result.candidates[i];
            std::cout << "{\"job_id\":" << candidate.identity.job_id << ",\"generation\":" << candidate.identity.generation
                      << ",\"nonce\":" << candidate.nonce << ",\"edges\":[";
            for (unsigned j = 0; j < 32; ++j) { if (j) std::cout << ','; std::cout << candidate.edges[j]; }
            std::cout << "]}";
        }
        std::cout << "]}\n";
        return result.status == solver::Status::complete ? 0 : 3;
    } catch (const std::invalid_argument& error) { std::cerr << error.what() << '\n'; return 2; }
    catch (const cuda::Error& error) {
        std::cerr << cuda::describe(error.code()) << ": " << error.what() << " native=" << error.native_code() << '\n'; return 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
