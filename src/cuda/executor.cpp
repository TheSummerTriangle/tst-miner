// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/cuda_execution.hpp"
#include <cuda.h>
#include <cstdlib>
#include <iostream>
#include <array>
#include "tst_cuda_ptx.hpp"

namespace tst::cuda {
namespace {
void checked(CUresult result, const char* operation) {
    if (result == CUDA_SUCCESS) return;
    const char* name = nullptr;
    cuGetErrorName(result, &name);
    auto code = result == CUDA_ERROR_OUT_OF_MEMORY ? ErrorCode::memory_limit : ErrorCode::driver;
    throw Error(code, std::string(operation) + ": " + (name ? name : "CUDA error"), static_cast<int>(result));
}
class NativeExecutor final : public Executor {
public:
    NativeExecutor(const Workspace& workspace, const MemoryPlan& plan, std::shared_ptr<CleanupStatus> cleanup)
        : w_(workspace), plan_(plan), cleanup_(std::move(cleanup)) {
        static_assert(sizeof(CUdeviceptr) == sizeof(Address), "CUDA solver requires a 64-bit host");
        CUdevice dev{};
        checked(cuCtxGetDevice(&dev), "cuCtxGetDevice");
        int major = 0, minor = 0, threads = 0;
        checked(cuDeviceGetAttribute(&major, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev), "compute major");
        checked(cuDeviceGetAttribute(&minor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev), "compute minor");
        checked(cuDeviceGetAttribute(&threads, CU_DEVICE_ATTRIBUTE_MAX_THREADS_PER_BLOCK, dev), "block size");
        if (major*10+minor < TST_CUDA_PTX_ARCH || threads < 256)
            throw Error(ErrorCode::invalid_device, "Device cannot execute the configured PTX target/block size");
        try {
            checked(cuModuleLoadData(&module_, tst_cuda_ptx), "cuModuleLoadData (PTX JIT)");
            checked(cuModuleGetFunction(&generate_, module_, "tst_generate"), "tst_generate");
            checked(cuModuleGetFunction(&count_, module_, "tst_count"), "tst_count");
            checked(cuModuleGetFunction(&filter_, module_, "tst_filter"), "tst_filter");
            checked(cuModuleGetFunction(&compact_, module_, "tst_compact"), "tst_compact");
            checked(cuModuleGetFunction(&pack_, module_, "tst_active_pack"), "active pack");
            checked(cuModuleGetFunction(&active_clear_, module_, "tst_active_clear"), "active clear");
            checked(cuModuleGetFunction(&active_count_fn_, module_, "tst_active_count"), "active count");
            checked(cuModuleGetFunction(&active_filter_, module_, "tst_active_filter"), "active filter");
            checked(cuModuleGetFunction(&active_recover_, module_, "tst_active_recover"), "active recover");
            compaction_enabled_ = major == 8 && minor == 6 && !std::getenv("TST_CUDA_NO_COMPACTION");
            threshold_shift_ = std::getenv("TST_CUDA_COMPACT_EARLY") ? 3 : 4;
            checked(cuStreamCreate(&stream_, CU_STREAM_NON_BLOCKING), "cuStreamCreate");
            // Opt-in legacy path for differential measurements; other devices unchanged.
            batch_limit_ = major == 8 && minor == 6 && !std::getenv("TST_CUDA_LEGACY_TRIM") ? 32 : 1;
            profile_ = std::getenv("TST_CUDA_PROFILE") != nullptr;
            if (profile_) batch_limit_ = 1; // sample baseline without queued work
            if (profile_) {
                checked(cuEventCreate(&start_, CU_EVENT_DEFAULT), "profile start");
                checked(cuEventCreate(&end_, CU_EVENT_DEFAULT), "profile end");
            }
        } catch (...) { close(); throw; }
    }
    ~NativeExecutor() override { close(); }
    void generate(const c29s::Keys& input, std::uint32_t begin, std::uint32_t count) override {
        range(begin, count);
        if (begin%64 || count%64) throw Error(ErrorCode::invalid_request, "Unaligned CUDA block generation");
        auto keys = input;
        auto mask = plan_.edges-1;
        void* args[] = {&keys[0], &keys[1], &keys[2], &keys[3], &mask, &begin, &count, &w_.edges, &w_.alive};
        launch(generate_, count/64, args);
    }
    void clear_degrees(std::uint32_t begin, std::uint32_t count) override {
        range(begin, count);
        if (active_) { active_op(active_clear_, side_, begin, count); return; }
        profile_begin(0);
        checked(cuMemsetD32Async(w_.degrees+4ULL*begin, 0, count, stream_), "cuMemsetD32Async degrees");
        if (!sampling_) trim_submitted();
        profile_end(0);
    }
    void count_degrees(unsigned side, std::uint32_t begin, std::uint32_t count) override {
        range(begin, count); partition(side);
        if (active_) { active_op(active_count_fn_, side, begin, count); return; }
        void* args[] = {&w_.edges, &w_.alive, &w_.degrees, &side, &begin, &count};
        profile_begin(1); launch(count_, count, args, true); profile_end(1);
    }
    void filter(unsigned side, std::uint32_t begin, std::uint32_t count) override {
        range(begin, count); partition(side);
        side_ = side ^ 1; // next clear pass's partition
        if (active_) {
            filtering_ = true;
            if (begin >= active_count_) return;
            count = std::min(count, active_count_-begin);
            void* args[] = {&w_.edges, &ids_, &w_.degrees, &output_, &w_.counter, &side, &begin, &count};
            launch(active_filter_, count, args, true); return;
        }
        void* args[] = {&w_.edges, &w_.alive, &w_.degrees, &w_.counter, &side, &begin, &count};
        profile_begin(2); launch(filter_, count, args, true); profile_end(2);
    }
    void reset_counter() override {
        checked(cuMemsetD32Async(w_.counter, 0, 1, stream_), "cuMemsetD32Async counter"); sync();
    }
    std::uint32_t counter() override {
        sync(); // non-blocking stream must finish before the pageable host copy
        std::uint32_t count = 0;
        // Synchronous copy into ordinary pageable host memory; no pinned allocations.
        checked(cuMemcpyDtoH(&count, w_.counter, sizeof(count)), "cuMemcpyDtoH counter");
        if (filtering_) {
            filtering_ = false;
            if (count > active_count_) throw Error(ErrorCode::driver, "Active filter overflow");
            auto removed = active_count_-count; active_count_=count; std::swap(ids_,output_); return removed;
        }
        return count;
    }
    void compact(std::uint32_t begin, std::uint32_t count) override {
        range(begin, count);
        auto capacity = plan_.survivor_capacity;
        if (active_) {
            if (begin >= active_count_) return;
            count=std::min(count,active_count_-begin);
            void* args[] = {&w_.edges,&ids_,&w_.survivors,&w_.counter,&capacity,&begin,&count};
            launch(active_recover_,count,args); return;
        }
        void* args[] = {&w_.edges, &w_.alive, &w_.survivors, &w_.counter, &capacity, &begin, &count};
        launch(compact_, count, args);
    }
    std::uint64_t compaction_work(std::uint32_t live) const override {
        return compaction_enabled_ && !active_ && live && live <= (plan_.edges >> threshold_shift_) ? plan_.edges : 0;
    }
    void trim_round_done(std::uint32_t live, std::uint32_t chunk, std::stop_token stop) override {
        if (!compaction_work(live)) return;
        // Stage IDs in degrees, then reuse the alive byte allocation as two ID lists.
        // No original endpoint data is moved/overwritten and no extra allocation.
        reset_counter();
        auto capacity=plan_.edges/8;
        for (unsigned begin=0;begin<plan_.edges;) {
            if (stop.stop_requested()) throw Error(ErrorCode::cancelled,"Active pack cancelled");
            auto count=std::min(chunk,plan_.edges-begin);
            void* args[]={&w_.alive,&w_.degrees,&w_.counter,&capacity,&begin,&count};
            launch(pack_,count,args,true); begin+=count;
        }
        auto packed=counter();
        if (packed!=live || packed>capacity) throw Error(ErrorCode::driver,"Active pack population mismatch");
        checked(cuMemcpyDtoDAsync(w_.alive,w_.degrees,4ULL*packed,stream_),"copy active IDs"); sync();
        ids_=w_.alive; output_=w_.alive+plan_.edges/2;
        active_count_=packed; active_=true; side_=0;
    }
    void read(std::span<algorithm::Survivor> records) override {
        if (records.size() > plan_.survivor_capacity)
            throw Error(ErrorCode::invalid_request, "Survivor copy exceeds allocation");
        checked(cuMemcpyDtoH(records.data(), w_.survivors, records.size_bytes()), "cuMemcpyDtoH survivors");
    }
private:
    void active_op(CUfunction function, unsigned side, unsigned begin, unsigned count) {
        if (begin>=active_count_) return;
        count=std::min(count,active_count_-begin);
        void* args[]={&w_.edges,&ids_,&w_.degrees,&side,&begin,&count};
        launch(function,count,args,true);
    }
    void profile_begin(unsigned kind) {
        sampling_ = profile_ && (calls_[kind]++ % 512 == 0);
        if (sampling_) checked(cuEventRecord(start_, stream_), "profile record start");
    }
    void profile_end(unsigned kind) {
        if (!sampling_) return;
        checked(cuEventRecord(end_, stream_), "profile record end");
        checked(cuEventSynchronize(end_), "profile wait");
        float ms = 0; checked(cuEventElapsedTime(&ms, start_, end_), "profile elapsed");
        milliseconds_[kind] += ms; ++samples_[kind]; sampling_ = false;
    }
    void range(std::uint32_t begin, std::uint32_t count) const {
        if (!count || begin > plan_.edges || count > plan_.edges-begin || count > (1u << 20))
            throw Error(ErrorCode::invalid_request, "CUDA launch range exceeds workspace/chunk bound");
    }
    static void partition(unsigned side) {
        if (side > 1) throw Error(ErrorCode::invalid_request, "Invalid graph partition");
    }
    void sync() {
        checked(cuStreamSynchronize(stream_), "cuStreamSynchronize"); pending_ = 0;
    }
    void trim_submitted() {
        if (++pending_ >= batch_limit_) sync();
    }
    void launch(CUfunction function, std::uint32_t threads, void** args, bool trim = false) {
        checked(cuLaunchKernel(function, (threads+255)/256, 1, 1, 256, 1, 1, 0, stream_, args, nullptr), "cuLaunchKernel");
        if (!sampling_) {
            if (trim) trim_submitted(); else sync();
        } // orchestration checks stop tokens between submissions; queue bounded to 32
    }
    void record(CUresult code) noexcept {
        if (code != CUDA_SUCCESS) {
            cleanup_->last_native_error.store(static_cast<int>(code)); cleanup_->failures.fetch_add(1);
        }
    }
    void close() noexcept {
        // Drain even when cancellation/exception leaves a partial trim batch queued.
        // Executor dies before Workspace buffers; record asynchronous failures.
        if (stream_) record(cuStreamSynchronize(stream_));
        if (profile_) {
            for (unsigned i=0;i<3;++i) std::cerr << "CUDA_PROFILE " << i << " calls=" << calls_[i]
                << " samples=" << samples_[i] << " sampled_ms=" << milliseconds_[i] << '\n';
            profile_ = false;
        }
        if (start_) { record(cuEventDestroy(start_)); start_ = nullptr; }
        if (end_) { record(cuEventDestroy(end_)); end_ = nullptr; }
        if (stream_) { record(cuStreamDestroy(stream_)); stream_ = nullptr; }
        if (module_) { record(cuModuleUnload(module_)); module_ = nullptr; }
    }
    bool compaction_enabled_ = false, active_ = false, filtering_ = false;
    unsigned threshold_shift_=4, active_count_=0, side_=0;
    Address ids_=0, output_=0;
    CUfunction pack_{}, active_clear_{}, active_count_fn_{}, active_filter_{}, active_recover_{};
    unsigned batch_limit_ = 1, pending_ = 0;
    bool profile_ = false, sampling_ = false;
    CUevent start_ = nullptr, end_ = nullptr;
    std::array<unsigned,3> calls_{}, samples_{};
    std::array<double,3> milliseconds_{};
    Workspace w_;
    MemoryPlan plan_;
    std::shared_ptr<CleanupStatus> cleanup_;
    CUmodule module_ = nullptr;
    CUstream stream_ = nullptr;
    CUfunction generate_{}, count_{}, filter_{}, compact_{};
};
}
bool kernels_built() noexcept { return true; }
std::unique_ptr<Executor> native_executor(const Workspace& workspace, const MemoryPlan& plan, std::shared_ptr<CleanupStatus> cleanup) {
    return std::make_unique<NativeExecutor>(workspace, plan, std::move(cleanup));
}
} // namespace tst::cuda
