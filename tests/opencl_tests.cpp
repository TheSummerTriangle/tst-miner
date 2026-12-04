// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#include "opencl_fake_driver.hpp"
#include <functional>
#include <iostream>
#include <map>
#include <utility>

using namespace tst::opencl;
using tst::opencl::testing::FakeDriver;
namespace {
unsigned checks = 0;
void check(bool value, const char* message) {
    ++checks; if (!value) throw std::runtime_error(message);
}
template<class F> void rejects(ErrorCode code, F operation) {
    try { operation(); } catch (const Error& error) {
        check(error.code() == code, "wrong OpenCL error category"); return;
    }
    throw std::runtime_error("expected OpenCL failure missing");
}
void detection() {
    FakeDriver fake;
    const auto devices = detect(fake);
    check(devices.size() == 2 && devices[1].ordinal == 1, "device enumeration");
    check(devices[0].compute_units == 64 && devices[0].wavefront_size == 64 &&
          devices[0].local_mem_bytes == 65536 && devices[0].total_memory_bytes == 2048 &&
          devices[0].max_work_group_size == 256 && devices[0].is_amd &&
          devices[0].name == "synthetic-amd-device", "capabilities lost");
    check(fake.retained == 0 && fake.allocations == 0, "detection acquired resources");
    fake.count = 0; check(detect(fake).empty(), "no-device discovery");
    fake.count = -1; rejects(ErrorCode::driver, [&] { detect(fake); });
    fake.init_error = true;
    rejects(ErrorCode::driver, [&] { detect(fake); });
    std::stop_source stop; stop.request_stop();
    const auto before = fake.initialized;
    rejects(ErrorCode::cancelled, [&] { detect(fake, stop.get_token()); });
    check(before == fake.initialized, "cancelled discovery initialized driver");
    if (!native_built()) rejects(ErrorCode::not_built, [] { native_driver(); });
}
void resources() {
    auto fake = std::make_shared<FakeDriver>();
    auto cleanup = std::make_shared<CleanupStatus>();
    Buffer surviving;
    {
        Session session(fake, 1, {512, 256}, {}, cleanup);
        check(session.device().ordinal == 1 && fake->retained == 1, "session device/context");
        check(session.memory().free_bytes == 1024 && fake->queries == 1, "VRAM query");
        auto a = session.allocate(256);
        check(a && a.size() == 256 && fake->blocks.size() == 1, "allocation ownership");
        auto b = session.allocate(128);
        const auto address = a.address();
        b = std::move(a);
        check(!a && a.size() == 0 && b.address() == address && fake->blocks.size() == 1,
              "move assignment leaked/double-owned resource");
        surviving = std::move(b);
        check(!b && surviving.size() == 256, "move construction/assignment ownership");
        check(fake->released == 0, "context released before last buffer");
    }
    check(fake->released == 0 && surviving, "context released before last buffer");
    surviving = Buffer{};
    check(fake->blocks.empty() && fake->frees == 2 && fake->released == 1,
          "buffer/context teardown");
    check(cleanup->failures.load() == 0, "healthy cleanup reported failure");
    {
        Session session(fake, 0, {512, 0});
        auto a = session.allocate(128);
        Buffer moved(std::move(a));
        check(!a && moved.size() == 128, "move constructor");
    }
    check(fake->blocks.empty() && fake->retained == fake->released, "repeat resource lifecycle");
}
void memory_limits() {
    auto fake = std::make_shared<FakeDriver>();
    Session session(fake, 0, {512, 256});
    rejects(ErrorCode::invalid_request, [&] { session.allocate(0); });
    rejects(ErrorCode::memory_limit, [&] { session.allocate(513); });
    check(fake->allocations == 0 && fake->queries == 0, "invalid request touched GPU memory");
    auto first = session.allocate(400);
    check(fake->blocks.size() == 1, "first allocation in budget");
    rejects(ErrorCode::memory_limit, [&] { session.allocate(400); });
    check(fake->blocks.size() == 1, "over-budget blocked");
    // reserve: vram.free=1024-400=624, reserve=256, available=368; 369 should fail
    rejects(ErrorCode::memory_limit, [&] { session.allocate(369); });
    auto second = session.allocate(100);
    check(fake->blocks.size() == 2, "within reserve");
}
void with_context_no_stack() {
    auto fake = std::make_shared<FakeDriver>();
    Session session(fake, 0, {512, 0});
    bool ran = false;
    // OpenCL has no push/pop; with_context just calls the lambda
    session.with_context([&] { ran = true; });
    check(ran, "with_context did not invoke lambda");
    check(fake->retained == 1, "unexpected extra retains from with_context");
}
void error_conditions() {
    {
        auto fake = std::make_shared<FakeDriver>();
        fake->retain_error = true;
        rejects(ErrorCode::driver, [&] { Session(fake, 0); });
        check(fake->released == 0, "failed retain must not release");
    }
    {
        auto fake = std::make_shared<FakeDriver>();
        fake->null_context = true;
        rejects(ErrorCode::driver, [&] { Session(fake, 0); });
    }
    {
        auto fake = std::make_shared<FakeDriver>();
        rejects(ErrorCode::invalid_device, [&] { Session(fake, 99); });
    }
}
}

int main() {
    try {
        detection();
        resources();
        memory_limits();
        with_context_no_stack();
        error_conditions();
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n'; return 1;
    }
    std::cout << checks << " opencl backend assertions passed\n";
    return 0;
}
