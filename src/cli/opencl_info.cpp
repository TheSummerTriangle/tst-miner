// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << "Usage: tst-opencl-info --list [--memory]\n"
                     "--list: query AMD device identity/capabilities without retaining a context.\n"
                     "--memory: additionally retain/release each context to query free VRAM.\n"
                     "No allocations, kernels or mining. Detection does not establish support.\n";
        return 0;
    }
    if (argc < 2 || argc > 3 || std::string_view(argv[1]) != "--list" ||
        (argc == 3 && std::string_view(argv[2]) != "--memory")) {
        std::cerr << "Invalid arguments; use --help\n"; return 2;
    }
    try {
        auto driver = tst::opencl::native_driver();
        const auto devices = tst::opencl::detect(*driver);
        std::cout << "devices=" << devices.size()
                  << " mining_kernels=" << (tst::opencl::kernels_built() ? "built-unverified" : "not-built")
                  << " hardware_support=unverified\n";
        for (const auto& device : devices) {
            std::cout << "device=" << device.ordinal
                      << " pci_bus=" << device.pci_bus_id
                      << " max_allocation_bytes=" << device.max_allocation_bytes
                      << " name=" << device.name
                      << " driver=" << device.driver_version
                      << " opencl=" << device.device_version
                      << " compute_units=" << device.compute_units
                      << " wavefront_size=" << device.wavefront_size
                      << " local_mem_bytes=" << device.local_mem_bytes
                      << " total_vram_bytes=" << device.total_memory_bytes
                      << " is_amd=" << (device.is_amd ? "yes" : "no") << '\n';
            if (argc == 3) {
                auto cleanup = std::make_shared<tst::opencl::CleanupStatus>();
                {
                    tst::opencl::Session session(driver, device.ordinal, {}, {}, cleanup);
                    const auto memory = session.memory();
                    std::cout << "device=" << device.ordinal
                              << " free_vram_bytes=" << memory.free_bytes
                              << " context_total_bytes=" << memory.total_bytes << '\n';
                }
                if (cleanup->failures.load()) {
                    std::cerr << "OpenCL cleanup failed: native=" << cleanup->last_native_error.load() << '\n';
                    return 1;
                }
            }
        }
        return 0;
    } catch (const tst::opencl::Error& error) {
        std::cerr << tst::opencl::describe(error.code()) << ": " << error.what()
                  << " native=" << error.native_code() << '\n';
        return 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
