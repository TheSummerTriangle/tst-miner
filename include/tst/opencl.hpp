// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#pragma once
#include "tst/solver.hpp"
#include <atomic>
#include <array>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <span>
#include <vector>

namespace tst::opencl {

enum class ErrorCode {
    not_built, no_platform, no_device, invalid_device, driver,
    invalid_request, memory_limit, cancelled, kernels_unavailable, overflow
};

class Error final : public std::runtime_error {
public:
    Error(ErrorCode code, std::string message, int native_code = 0);
    ErrorCode code() const noexcept { return code_; }
    int native_code() const noexcept { return native_code_; }
private:
    ErrorCode code_;
    int native_code_;
};

std::string_view describe(ErrorCode) noexcept;

struct DeviceInfo {
    int ordinal = 0;
    std::string name, driver_version, device_version;
    int compute_units = 0, wavefront_size = 0, max_work_group_size = 0;
    std::uint32_t local_mem_bytes = 0;   // LDS/shared memory per compute unit (bytes)
    std::uint64_t total_memory_bytes = 0;
    bool is_amd = false;
    std::string pci_bus_id; // cl_khr_pci_bus_info, canonical domain:bus:device.function
    std::uint64_t max_allocation_bytes = 0;
};

struct MemoryInfo { std::uint64_t free_bytes = 0, total_bytes = 0; };

using Address = std::uintptr_t;  // opaque cl_mem handle cast to integer

// Narrow injectable Driver API boundary.  No OpenCL headers escape into consumers.
// Throw Error for operational failures; cleanup returns native status, zero = OK.
// Context lifetime: retain_context increments a per-ordinal reference count and
// returns an opaque handle; release_context decrements and clReleaseContext at zero.
class Driver {
public:
    virtual ~Driver() = default;
    virtual void initialize() = 0;                              // enumerate platforms + AMD GPUs
    virtual int device_count() = 0;
    virtual DeviceInfo device_info(int ordinal) = 0;
    virtual std::uintptr_t retain_context(int ordinal) = 0;    // opaque cl_context
    virtual int release_context(int ordinal) noexcept = 0;
    virtual MemoryInfo memory_info(std::uintptr_t context, int ordinal) = 0;
    virtual Address allocate(std::uintptr_t context, std::uint64_t bytes) = 0;  // clCreateBuffer
    virtual int free(Address) noexcept = 0;                     // clReleaseMemObject
};

bool native_built() noexcept;
std::shared_ptr<Driver> native_driver();
std::vector<DeviceInfo> detect(Driver&, std::stop_token = {});

// Destructors never throw.  Retain this record to observe failures after teardown.
struct CleanupStatus {
    std::atomic<unsigned> failures{0};
    std::atomic<int> last_native_error{0};
};

struct AllocationPolicy {
    std::uint64_t budget_bytes = 8 * 1024 * 1024;    // total outstanding payload
    std::uint64_t reserve_bytes = 256 * 1024 * 1024; // policy, NOT a solver estimate
};

namespace detail { struct State; }

class Buffer {
public:
    Buffer() = default;
    ~Buffer();
    Buffer(Buffer&&) noexcept;
    Buffer& operator=(Buffer&&) noexcept;
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Address address() const noexcept { return address_; }
    std::uint64_t size() const noexcept { return bytes_; }
    explicit operator bool() const noexcept { return address_ != 0; }
private:
    friend class Session;
    Buffer(std::shared_ptr<detail::State>, Address, std::uint64_t);
    void reset() noexcept;
    std::shared_ptr<detail::State> state_;
    Address address_ = 0;
    std::uint64_t bytes_ = 0;
};

// One worker at a time per session (including its buffers); no background work.
// Buffers retain the context even if the Session object has already gone away.
// Unlike CUDA, OpenCL has no thread-local context stack; with_context() calls fn()
// directly after a no-op context check, and is provided for API symmetry only.
class Session {
public:
    Session(std::shared_ptr<Driver>, int ordinal, AllocationPolicy = {},
            std::stop_token = {},
            std::shared_ptr<CleanupStatus> = std::make_shared<CleanupStatus>());
    const DeviceInfo& device() const noexcept;
    std::uintptr_t context() const noexcept;
    MemoryInfo memory(std::stop_token = {}) const;
    Buffer allocate(std::uint64_t bytes, std::stop_token = {}) const;
    std::shared_ptr<CleanupStatus> cleanup_status() const noexcept;
    void with_context(const std::function<void()>&, std::stop_token = {}) const;
private:
    std::shared_ptr<detail::State> state_;
};

struct Survivor {
    std::uint32_t u, v, id;
    bool operator==(const Survivor&) const = default;
};
static_assert(sizeof(Survivor) == 12);

// In-order queue event durations. Host wait overlaps device execution; do not add them.
enum class CommandKind : unsigned { generation, trimming, gather, hash, recovery, fill, read, trim_classify, trim_filter, status_copy, write, count };
struct CommandProfile {
    std::uint64_t commands = 0, bytes = 0;
    double execution_seconds = 0, maximum_seconds = 0, idle_before_seconds = 0;
    double queued_to_submit_seconds = 0, submit_to_start_seconds = 0;
};
struct TrimProfile {
    unsigned pass = 0, survivors = 0; // pass is the final index when pass_count>1
    double wall_seconds = 0, kernel_seconds = 0;
    unsigned pass_count = 1; // paired pipeline rows aggregate two completed passes
};
struct ExecutionProfile {
    bool event_profiling = false;
    std::uint64_t kernel_dispatches = 0, fill_commands = 0, blocking_reads = 0, finish_calls = 0;
    std::uint64_t read_bytes = 0, write_bytes = 0, write_calls = 0;
    std::uint64_t status_reads = 0, status_read_bytes = 0, status_copies = 0, pipeline_waits = 0;
    double status_read_host_seconds = 0, survivor_read_host_seconds = 0;
    double host_enqueue_seconds = 0, host_argument_seconds = 0, host_wait_seconds = 0;
    double device_execution_seconds = 0, device_span_seconds = 0, device_idle_gap_seconds = 0;
    double maximum_batch_wait_seconds = 0;
    std::array<CommandProfile,static_cast<unsigned>(CommandKind::count)> commands{};
    std::vector<TrimProfile> trim_passes;
};

struct SolverOptions {
    int ordinal = 0;
    std::string pci_bus_id; // mandatory native execution identity, never enumeration order alone
    unsigned chunk_edges = 1u << 20; // bounded dispatch; 64-aligned
    std::function<void(std::span<const Survivor>)> survivor_observer; // diagnostics, after checked recovery
    unsigned trim_rounds = 64;
    std::uint32_t survivor_capacity = 262144;
    bool reuse_resources = true;
    bool batched = false; // opt-in Phase 3C.1 execution; original path is control
    bool trim_split_diagnostic = false; // first 8 passes only; reuse recovery scratch
    bool shard_indexing = false; // Phase 3D.1, power-of-two endpoint address arithmetic
    bool deferred_recovery = false; // Phase 3E.2, endpoint-only search and conditional targeted IDs
    bool compact_edges = false; // Phase 3E.3, split-plane 48-bit bucket records
    unsigned prototype_passes = 0; // test-only bounded trim-pass prototype; no CLI
    bool pipeline = false; // Phase 3C.5, two-entry device status checkpoints
    std::uint32_t diagnostic_late_bucket_capacity = 0; // test-only paired overflow injection; no CLI
    bool kernel_efficiency = false; // Phase 3C.4, one bounded full-pass trim dispatch
    bool hash_batch = false; // Phase 3C.3, merge eight bounded generation/recovery chunks
    bool active_tail = false; // Phase 3F.2, one persistent OpenCL 2.0 launch for passes 8..
    bool early_trim = false; // Phase 3C.2, odd strides for GCN5 scatter locality
    std::uint32_t diagnostic_bucket_capacity = 0; // fault injection only; zero retains planned capacities
    bool diagnostic_deferred_duplicate_target = false; // test-only incomplete target mapping; no CLI
    bool profiling = false; // optional event timestamps, no additional device buffers
    std::function<void(const ExecutionProfile&)> profile_observer;
    std::function<void(unsigned)> trim_dispatch_observer; // diagnostics: first fused trim dispatch enqueued in each pass
    std::uint64_t reserve_bytes = 512ULL * 1024 * 1024;
};

bool kernels_built() noexcept;

class OpenClSolver final : public solver::Solver {
public:
    OpenClSolver();
    explicit OpenClSolver(const SolverOptions&);
    ~OpenClSolver();
    double release_resources() const;
    std::string_view name() const noexcept override { return "opencl-cuckaroo29s"; }
    std::uint64_t memory_required(solver::Graph, const solver::Limits&) const override;
    std::uint64_t device_memory_required(solver::Graph, const solver::Limits&) const;
    solver::Result solve(const solver::Job&, const solver::Limits& = {}, std::stop_token = {}) const override;
private:
    struct Configuration;
    std::shared_ptr<const Configuration> configuration_;
};

} // namespace tst::opencl
