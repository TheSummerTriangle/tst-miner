// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include "tst/solver.hpp"
#include <charconv>
#include <csignal>
#include <chrono>
#include <condition_variable>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void interrupt_handler(int) { interrupted = 1; }
std::uint64_t number(std::string_view text) {
    std::uint64_t result = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size())
        throw std::invalid_argument("expected unsigned decimal integer");
    return result;
}
void help() {
    std::cout << "Usage: tst-opencl-solve (--plan | --run) [--seed N] [--nonce N] [--edge-bits N]\n"
                 "  [--device N] --pci-bus DDDD:BB:DD.F [--memory-bytes N] [--work-steps N] [--max-solutions N]\n"
                 "  [--trim-rounds N] [--survivors N] [--timeout-ms N] [--allow-full-size]\n"
                 "  [--graphs N] [--stop-after-proof] [--profile] [--batched] [--trim-split] [--early-trim] [--hash-batch] [--kernel-efficiency] [--pipeline] [--shard-indexing] [--deferred-recovery] [--compact-edges] [--active-tail]\n"
                 "Defaults: seed/nonce/device 0, bits 10, memory 8388608, work 1000000,\n"
                 "  solutions 16, trim rounds 64, survivors 262144, timeout 5000 ms.\n"
                 "Explicit offline synthetic work only, 1..128 consecutive nonces, no network.\n"
                 "--plan queries no driver. Execution accepts bits 6..14, or 29 with\n"
                 "--allow-full-size and explicit sufficient budgets.\n"
                 "--hash-batch requires --batched --early-trim; retains the eight-chunk work bound.\n"
                 "--kernel-efficiency additionally requires --hash-batch; checks each full trim pass (up to 32768 buckets).\n"
                 "--pipeline additionally requires --kernel-efficiency; pairs short status checkpoints.\n"
                 "--shard-indexing additionally requires --pipeline; strength-reduces shard addressing.\n"
                 "--deferred-recovery additionally requires --shard-indexing; searches endpoints before any ID sweep.\n"
                 "--compact-edges additionally requires --shard-indexing; stores 48-bit split-plane bucket records.\n"
                 "--active-tail requires --batched; runs passes 8.. in one persistent OpenCL 2.0 launch.\n"
                 "Exit: 0 complete/plan, 1 backend error, 2 bad arguments, 3 bounded partial.\n";
}
}

int main(int argc, char** argv) {
    using namespace tst;
    try {
        if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) { help(); return 0; }
        bool run = false, plan_only = false, full = false, stop_after_proof = false;
        std::string pci_bus;
        bool profile=false,batched=false,split=false,early=false,hash_batch=false,efficiency=false,pipeline=false,indexing=false,deferred=false,compact=false,active_tail=false;
        std::map<std::string_view, std::uint64_t> arguments;
        for (int i = 1; i < argc; ++i) {
            const std::string_view name(argv[i]);
            if(name=="--active-tail") {
                if(active_tail) throw std::invalid_argument("duplicate execution flag");
                active_tail=true;continue;
            }
            if(name=="--profile" || name=="--batched" || name=="--trim-split" || name=="--early-trim" || name=="--hash-batch" || name=="--kernel-efficiency" || name=="--pipeline" || name=="--shard-indexing" || name=="--deferred-recovery" || name=="--compact-edges") {
                auto& flag=name=="--profile" ? profile : name=="--batched" ? batched : name=="--trim-split" ? split : name=="--early-trim" ? early : name=="--hash-batch" ? hash_batch : name=="--kernel-efficiency" ? efficiency : name=="--pipeline" ? pipeline : name=="--shard-indexing" ? indexing : name=="--deferred-recovery" ? deferred : compact;
                if(flag) throw std::invalid_argument("duplicate execution flag");
                flag=true;continue;
            }
            if(name=="--pci-bus") {
                if(!pci_bus.empty() || ++i==argc) throw std::invalid_argument("missing or duplicate PCI identity");
                pci_bus=argv[i];continue;
            }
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
        if(get("--device",0)>2147483647 || get("--nonce",0)>0xffffffffULL)
            throw std::invalid_argument("device or nonce out of range");
        const auto device = static_cast<int>(get("--device", 0));
        const auto nonce_start = static_cast<std::uint32_t>(get("--nonce", 0));
        const auto seed = get("--seed", 0);
        const auto num_graphs = small("--graphs", 1, 128);
        const auto timeout_ms = get("--timeout-ms", 5000);

        if(!timeout_ms || timeout_ms>300000 || num_graphs-1>0xffffffffULL-nonce_start)
            throw std::invalid_argument("timeout (1..300000 ms) or nonce range invalid");
        if(run && pci_bus.empty()) throw std::invalid_argument("--run requires --pci-bus identity");
        if (edge_bits == 29 && !full)
            throw std::invalid_argument("full-size (edge-bits 29) requires --allow-full-size");
        if (edge_bits < 6 || (edge_bits > 14 && edge_bits !=29))
            throw std::invalid_argument("--edge-bits must be 6..14 or explicitly enabled 29");

        opencl::SolverOptions opts;
        opts.ordinal = device;
        opts.profiling=profile;opts.batched=batched;opts.trim_split_diagnostic=split;opts.early_trim=early;opts.hash_batch=hash_batch;opts.kernel_efficiency=efficiency;opts.pipeline=pipeline;opts.shard_indexing=indexing;opts.deferred_recovery=deferred;opts.compact_edges=compact;opts.active_tail=active_tail;
        opencl::ExecutionProfile execution;
        opts.profile_observer=[&](const auto& p){execution=p;};
        opts.pci_bus_id = pci_bus;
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
                const auto device = solver.device_memory_required(graph, limits);
                std::cout << "plan edge_bits=" << edge_bits << " memory_required=" << required
                          << " device_payload_bytes=" << device
                          << " host_payload_bytes=" << required-device
                          << " budget=" << memory_bytes
                          << " fits=" << (required <= memory_bytes ? "yes" : "no") << '\n';
            } catch (const opencl::Error& e) {
                std::cout << "plan edge_bits=" << edge_bits << " budget=" << memory_bytes
                          << " backend=" << opencl::describe(e.code()) << '\n';
            }
            return 0;
        }

        // Run mode
        std::signal(SIGINT, interrupt_handler);
        std::signal(SIGTERM, interrupt_handler);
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
            std::mutex timer_mutex;
            std::condition_variable_any timer_cv;
            std::jthread timer([&](std::stop_token timer_stop) {
                std::unique_lock lock(timer_mutex);
                while(!timer_stop.stop_requested()) {
                    if(interrupted || std::chrono::steady_clock::now()>=deadline) {stop.request_stop();break;}
                    timer_cv.wait_for(lock,timer_stop,std::chrono::milliseconds(100),[]{return false;});
                }
            });
            const auto result = solver.solve(job, limits, stop.get_token());
            timer.request_stop();timer_cv.notify_all();timer.join();

            const auto& s = result.statistics;
            std::cout << std::fixed << std::setprecision(6) << "nonce=" << nonce
                      << " status=" << solver::describe(result.status)
                      << " graphs_started=" << s.graphs_started
                      << " graphs_completed=" << s.graphs_completed
                      << " survivors=" << s.survivors << " trim_passes=" << s.trim_passes
                      << " deferred_search_graphs=" << s.deferred_search_graphs << " endpoint_cycles=" << s.endpoint_cycles_found
                      << " targeted_recoveries=" << s.targeted_recovery_graphs << " recovery_fallbacks=" << s.targeted_recovery_fallbacks
                      << " device_payload_bytes=" << s.device_payload_bytes
                      << " host_payload_bytes=" << s.host_payload_bytes
                      << " resources_reused=" << s.resources_reused
                      << " generation_s=" << s.generation_seconds
                      << " trimming_s=" << s.trimming_seconds
                      << " recovery_s=" << s.recovery_seconds
                      << " cpu_recovery_s=" << s.cpu_recovery_seconds
                      << " allocation_s=" << s.allocation_seconds
                      << " initialization_s=" << s.initialization_seconds
                      << " synchronizations=" << s.synchronizations
                      << " batched=" << batched << " early_trim=" << early << " hash_batch=" << hash_batch << " kernel_efficiency=" << efficiency << " pipeline=" << pipeline << " shard_indexing=" << indexing << " deferred_recovery=" << deferred << " compact_edges=" << compact << " active_tail=" << active_tail
                      << " kernel_dispatches=" << execution.kernel_dispatches
                      << " finish_calls=" << execution.finish_calls
                      << " blocking_reads=" << execution.blocking_reads
                      << " status_copies=" << execution.status_copies << " pipeline_waits=" << execution.pipeline_waits
                      << " read_bytes=" << execution.read_bytes << " write_bytes=" << execution.write_bytes << " write_calls=" << execution.write_calls
                      << " status_reads=" << execution.status_reads << " status_read_bytes=" << execution.status_read_bytes
                      << " status_read_host_s=" << execution.status_read_host_seconds
                      << " survivor_read_host_s=" << execution.survivor_read_host_seconds
                      << " host_wait_s=" << execution.host_wait_seconds
                      << " maximum_batch_wait_s=" << execution.maximum_batch_wait_seconds
                      << " solutions=" << result.candidates.size()
                      << " elapsed=" << std::fixed << std::setprecision(6) << s.elapsed_seconds << "s\n";

            if(profile) {
                static constexpr const char* names[]={"generate","trim","gather","hash","recover","fill","read","trim_classify","trim_filter","status_copy","write"};
                std::cout << "profile nonce=" << nonce << " batched=" << batched << " early_trim=" << early << " hash_batch=" << hash_batch << " kernel_efficiency=" << efficiency << " pipeline=" << pipeline << " shard_indexing=" << indexing << " deferred_recovery=" << deferred << " compact_edges=" << compact << " active_tail=" << active_tail
                          << " kernel_dispatches=" << execution.kernel_dispatches
                          << " fill_commands=" << execution.fill_commands
                          << " blocking_reads=" << execution.blocking_reads
                      << " status_copies=" << execution.status_copies << " pipeline_waits=" << execution.pipeline_waits
                      << " read_bytes=" << execution.read_bytes << " write_bytes=" << execution.write_bytes << " write_calls=" << execution.write_calls
                      << " status_reads=" << execution.status_reads << " status_read_bytes=" << execution.status_read_bytes
                      << " status_read_host_s=" << execution.status_read_host_seconds
                      << " survivor_read_host_s=" << execution.survivor_read_host_seconds
                          << " finish_calls=" << execution.finish_calls
                          << " host_enqueue_s=" << execution.host_enqueue_seconds
                          << " host_argument_s=" << execution.host_argument_seconds
                          << " host_wait_s=" << execution.host_wait_seconds
                          << " device_busy_s=" << execution.device_execution_seconds
                          << " device_span_s=" << execution.device_span_seconds
                          << " device_idle_gap_s=" << execution.device_idle_gap_seconds
                          << " maximum_batch_wait_s=" << execution.maximum_batch_wait_seconds;
                for(unsigned j=0;j<execution.commands.size();++j) {
                    const auto& c=execution.commands[j];
                    std::cout << ' ' << names[j] << "_commands=" << c.commands
                              << ' ' << names[j] << "_device_s=" << c.execution_seconds
                              << ' ' << names[j] << "_idle_before_s=" << c.idle_before_seconds
                              << ' ' << names[j] << "_bytes=" << c.bytes
                              << ' ' << names[j] << "_max_s=" << c.maximum_seconds
                              << ' ' << names[j] << "_queued_submit_sum_s=" << c.queued_to_submit_seconds
                              << ' ' << names[j] << "_submit_start_sum_s=" << c.submit_to_start_seconds;
                }
                std::cout << '\n';
                for(const auto& pass:execution.trim_passes)
                    std::cout << "trim_profile nonce=" << nonce << " pass=" << pass.pass
                              << " pass_count=" << pass.pass_count << " survivors=" << pass.survivors << " wall_s=" << pass.wall_seconds
                              << " kernel_s=" << pass.kernel_seconds << '\n';
            }

            for (const auto& c : result.candidates) {
                if (edge_bits == 29) {
                    const auto vr = c29s::verify(job.pre_pow, c.nonce, c.edges);
                    std::cout << "  proof nonce=" << c.nonce
                              << " verify=" << c29s::describe(vr.error) << '\n';
                }
                if (stop_after_proof && !result.candidates.empty()) { any_proof = true; break; }
            }
            if (result.status != solver::Status::complete) { any_partial = true; break; }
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
