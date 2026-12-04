// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#pragma once
#include "tst/opencl.hpp"
#include <functional>
#include <map>
namespace tst::opencl::testing {
// Values describe an invented test device, not a hardware compatibility receipt.
class FakeDriver final : public Driver {
public:
    int count = 2, initialized = 0, retained = 0, released = 0;
    int queries = 0, allocations = 0, frees = 0;
    int free_error = 0, release_error = 0;
    bool init_error = false, retain_error = false, memory_error = false, alloc_error = false;
    bool null_alloc = false, null_context = false;
    std::uintptr_t context_base = 1000;
    MemoryInfo vram{1024, 2048};
    std::map<Address, std::uint64_t> blocks;
    std::map<std::uintptr_t, int> contexts;  // handle → ordinal
    std::function<void()> on_retain, on_allocate, on_query;
    Address next_addr = 500;

    void initialize() override {
        ++initialized;
        if (init_error) throw Error(ErrorCode::driver, "test driver unavailable", 999);
    }
    int device_count() override { return count; }
    DeviceInfo device_info(int ordinal) override {
        if (ordinal < 0 || ordinal >= count)
            throw Error(ErrorCode::invalid_device, "test invalid device");
        return {ordinal, "synthetic-amd-device", "synthetic", "OpenCL 2.0",
                64, 64, 256, 65536, vram.total_bytes, true};
    }
    std::uintptr_t retain_context(int) override {
        if (retain_error) throw Error(ErrorCode::driver, "test context failure", 123);
        if (null_context) return 0;
        const auto handle = context_base++;
        ++retained; contexts[handle] = 0;
        if (on_retain) on_retain();
        return handle;
    }
    int release_context(int) noexcept override { ++released; return release_error; }
    MemoryInfo memory_info(std::uintptr_t, int) override {
        ++queries;
        if (memory_error) throw Error(ErrorCode::driver, "test memory query failure", 201);
        if (on_query) on_query();
        return vram;
    }
    Address allocate(std::uintptr_t, std::uint64_t bytes) override {
        ++allocations;
        if (alloc_error) throw Error(ErrorCode::memory_limit, "test allocation race", 2);
        if (null_alloc) return 0;
        const auto address = next_addr++;
        blocks.emplace(address, bytes); vram.free_bytes -= bytes;
        if (on_allocate) on_allocate();
        return address;
    }
    int free(Address address) noexcept override {
        ++frees;
        if (free_error) return free_error;
        const auto found = blocks.find(address);
        if (found == blocks.end()) return 1;
        vram.free_bytes += found->second; blocks.erase(found); return 0;
    }
};
}
