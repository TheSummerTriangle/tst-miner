// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/opencl.hpp"
#ifdef TST_HAS_OPENCL
#define CL_TARGET_OPENCL_VERSION 200
#include <CL/cl.h>
#include <CL/cl_ext.h>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace tst::opencl {
namespace {

void checked(cl_int result, const char* operation) {
    if (result == CL_SUCCESS) return;
    ErrorCode code = ErrorCode::driver;
    if (result == CL_DEVICE_NOT_FOUND)   code = ErrorCode::no_device;
    if (result == CL_INVALID_DEVICE)     code = ErrorCode::invalid_device;
    if (result == CL_MEM_OBJECT_ALLOCATION_FAILURE ||
        result == CL_OUT_OF_RESOURCES ||
        result == CL_OUT_OF_HOST_MEMORY) code = ErrorCode::memory_limit;
    throw Error(code, std::string(operation) + " failed", static_cast<int>(result));
}

std::string device_string(cl_device_id id, cl_device_info key) {
    std::size_t size = 0;
    clGetDeviceInfo(id, key, 0, nullptr, &size);
    if (!size) return {};
    std::string result(size, '\0');
    clGetDeviceInfo(id, key, size, result.data(), nullptr);
    while (!result.empty() && result.back() == '\0') result.pop_back();
    return result;
}

cl_uint device_uint(cl_device_id id, cl_device_info key) {
    cl_uint value = 0;
    clGetDeviceInfo(id, key, sizeof(value), &value, nullptr);
    return value;
}

cl_ulong device_ulong(cl_device_id id, cl_device_info key) {
    cl_ulong value = 0;
    clGetDeviceInfo(id, key, sizeof(value), &value, nullptr);
    return value;
}

std::size_t device_size(cl_device_id id, cl_device_info key) {
    std::size_t value = 0;
    checked(clGetDeviceInfo(id,key,sizeof(value),&value,nullptr), "clGetDeviceInfo size");
    return value;
}

struct DeviceEntry { cl_device_id device_id; cl_platform_id platform_id; };

class NativeDriver final : public Driver {
public:
    void initialize() override {
        std::lock_guard lock(mutex_);
        if (!devices_.empty()) return;
        cl_uint num_platforms = 0;
        checked(clGetPlatformIDs(0, nullptr, &num_platforms), "clGetPlatformIDs count");
        if (num_platforms == 0) throw Error(ErrorCode::no_platform, "No OpenCL platforms found");
        std::vector<cl_platform_id> platforms(num_platforms);
        checked(clGetPlatformIDs(num_platforms, platforms.data(), nullptr), "clGetPlatformIDs fill");
        for (auto platform : platforms) {
            cl_uint num_devices = 0;
            const auto rc = clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 0, nullptr, &num_devices);
            if (rc == CL_DEVICE_NOT_FOUND || num_devices == 0) continue;
            checked(rc, "clGetDeviceIDs count");
            std::vector<cl_device_id> devs(num_devices);
            checked(clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, num_devices, devs.data(), nullptr),
                    "clGetDeviceIDs fill");
            for (auto dev : devs) {
                const auto vendor = device_string(dev, CL_DEVICE_VENDOR);
                if (vendor.find("AMD") == std::string::npos &&
                    vendor.find("Advanced Micro Devices") == std::string::npos) continue;
                devices_.push_back({dev, platform});
            }
        }
        if (devices_.empty()) throw Error(ErrorCode::no_platform, "No AMD OpenCL GPU found");
    }

    int device_count() override {
        std::lock_guard lock(mutex_);
        return static_cast<int>(devices_.size());
    }

    DeviceInfo device_info(int ordinal) override {
        std::lock_guard lock(mutex_);
        if (ordinal < 0 || ordinal >= static_cast<int>(devices_.size()))
            throw Error(ErrorCode::invalid_device, "Invalid device ordinal");
        const auto id = devices_[static_cast<std::size_t>(ordinal)].device_id;
        DeviceInfo info;
        info.ordinal = ordinal;
        // Query only: no context/kernel is created during identity discovery.
        struct Pci { cl_uint domain, bus, device, function; } pci{};
        if (clGetDeviceInfo(id, 0x410F /* CL_DEVICE_PCI_BUS_INFO_KHR */,
                            sizeof(pci), &pci, nullptr) == CL_SUCCESS) {
            char bdf[32];
            std::snprintf(bdf, sizeof(bdf), "%04x:%02x:%02x.%x",
                          pci.domain, pci.bus, pci.device, pci.function);
            info.pci_bus_id = bdf;
        }
        info.max_allocation_bytes = device_ulong(id, CL_DEVICE_MAX_MEM_ALLOC_SIZE);
        info.name           = device_string(id, CL_DEVICE_NAME);
        info.driver_version = device_string(id, CL_DRIVER_VERSION);
        info.device_version = device_string(id, CL_DEVICE_VERSION);
        info.compute_units      = static_cast<int>(device_uint(id, CL_DEVICE_MAX_COMPUTE_UNITS));
        info.max_work_group_size = static_cast<int>(device_size(id, CL_DEVICE_MAX_WORK_GROUP_SIZE));
        info.local_mem_bytes    = static_cast<std::uint32_t>(device_ulong(id, CL_DEVICE_LOCAL_MEM_SIZE));
        info.total_memory_bytes = device_ulong(id, CL_DEVICE_GLOBAL_MEM_SIZE);
        info.is_amd = true;
        // Wavefront: AMD extension first, default 64 for GCN/RDNA
        cl_uint wavefront = 64;
#ifdef CL_DEVICE_WAVEFRONT_WIDTH_AMD
        clGetDeviceInfo(id, CL_DEVICE_WAVEFRONT_WIDTH_AMD, sizeof(wavefront), &wavefront, nullptr);
#endif
        info.wavefront_size = static_cast<int>(wavefront);
        return info;
    }

    std::uintptr_t retain_context(int ordinal) override {
        std::lock_guard lock(mutex_);
        if (ordinal < 0 || ordinal >= static_cast<int>(devices_.size()))
            throw Error(ErrorCode::invalid_device, "Invalid device ordinal for context");
        auto& entry = contexts_[ordinal];
        if (!entry.context) {
            const auto id = devices_[static_cast<std::size_t>(ordinal)].device_id;
            cl_int err = CL_SUCCESS;
            entry.context = clCreateContext(nullptr, 1, &id, nullptr, nullptr, &err);
            if (err != CL_SUCCESS || !entry.context)
                throw Error(ErrorCode::driver, "clCreateContext failed", err);
        } else {
            checked(clRetainContext(entry.context), "clRetainContext");
        }
        ++entry.references;
        return reinterpret_cast<std::uintptr_t>(entry.context);
    }

    int release_context(int ordinal) noexcept override {
        std::lock_guard lock(mutex_);
        const auto it = contexts_.find(ordinal);
        if (it == contexts_.end() || !it->second.context) return 0;
        const auto rc = static_cast<int>(clReleaseContext(it->second.context));
        if (rc == 0 && --it->second.references == 0) contexts_.erase(it);
        return rc;
    }

    MemoryInfo memory_info(std::uintptr_t /*context*/, int ordinal) override {
        std::lock_guard lock(mutex_);
        if (ordinal < 0 || ordinal >= static_cast<int>(devices_.size()))
            throw Error(ErrorCode::driver, "Invalid ordinal for memory query");
        const auto id = devices_[static_cast<std::size_t>(ordinal)].device_id;
        const auto total = device_ulong(id, CL_DEVICE_GLOBAL_MEM_SIZE);
#ifdef CL_DEVICE_GLOBAL_FREE_MEMORY_AMD
        std::size_t free_kb[2] = {0, 0};
        if (clGetDeviceInfo(id, CL_DEVICE_GLOBAL_FREE_MEMORY_AMD, sizeof(free_kb), free_kb, nullptr) == CL_SUCCESS)
            return {std::min(static_cast<std::uint64_t>(free_kb[0])*1024, total), total};
#endif
        // Rusticl exposes stable PCI identity, but not AMD's free-memory extension.
        struct Pci { cl_uint domain, bus, device, function; } pci{};
        if (clGetDeviceInfo(id, 0x410F, sizeof(pci), &pci, nullptr) == CL_SUCCESS) {
            char bdf[32];std::snprintf(bdf,sizeof(bdf),"%04x:%02x:%02x.%x",pci.domain,pci.bus,pci.device,pci.function);
            const std::string root=std::string("/sys/bus/pci/devices/")+bdf+"/";
            std::uint64_t physical=0,used=0;
            std::ifstream available(root+"mem_info_vram_total"), occupied(root+"mem_info_vram_used");
            if ((available>>physical) && (occupied>>used) && used<=physical)
                return {std::min(physical-used,total),total};
        }
        throw Error(ErrorCode::memory_limit,"No reliable free VRAM query available");
    }

    Address allocate(std::uintptr_t context, std::uint64_t bytes) override {
        if (!bytes) throw Error(ErrorCode::invalid_request, "Zero-byte allocation");
        const auto ctx = reinterpret_cast<cl_context>(context);
        cl_int err = CL_SUCCESS;
        const auto mem = clCreateBuffer(ctx, CL_MEM_READ_WRITE,
                                        static_cast<std::size_t>(bytes), nullptr, &err);
        if (err != CL_SUCCESS) {
            const ErrorCode code = (err == CL_MEM_OBJECT_ALLOCATION_FAILURE ||
                                    err == CL_OUT_OF_RESOURCES)
                                   ? ErrorCode::memory_limit : ErrorCode::driver;
            throw Error(code, "clCreateBuffer failed", err);
        }
        return reinterpret_cast<Address>(mem);
    }

    int free(Address address) noexcept override {
        if (!address) return 0;
        return static_cast<int>(clReleaseMemObject(reinterpret_cast<cl_mem>(address)));
    }

private:
    std::mutex mutex_;
    std::vector<DeviceEntry> devices_;
    struct Context { cl_context context = nullptr; unsigned references = 0; };
    std::unordered_map<int, Context> contexts_;
};

} // namespace

bool native_built() noexcept { return true; }
std::shared_ptr<Driver> native_driver() { return std::make_shared<NativeDriver>(); }

} // namespace tst::opencl

#else  // !TST_HAS_OPENCL

namespace tst::opencl {
bool native_built() noexcept { return false; }
std::shared_ptr<Driver> native_driver() {
    throw Error(ErrorCode::not_built,
                "OpenCL support not built; configure with -DTST_ENABLE_OPENCL=ON and an OpenCL SDK");
}
} // namespace tst::opencl

#endif
