// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
#include "tst/cuda_execution.hpp"
#include <cuda.h>
#include <algorithm>
#include <chrono>
#include <utility>
#include "tst_cuda_ptx.hpp"
namespace tst::cuda {
namespace {
void checked(CUresult r,const char* op) {
    if(r==CUDA_SUCCESS) return;
    const char* name=nullptr; cuGetErrorName(r,&name);
    throw Error(r==CUDA_ERROR_OUT_OF_MEMORY ? ErrorCode::memory_limit : ErrorCode::driver,
                std::string(op)+": "+(name ? name : "CUDA error"),static_cast<int>(r));
}
class V2Executor final : public Executor {
public:
    V2Executor(const Workspace& w,const MemoryPlan& p,std::shared_ptr<CleanupStatus> c)
        : w_(w),p_(p),cleanup_(std::move(c)) {
        CUdevice dev{};int major=0,minor=0;
        checked(cuCtxGetDevice(&dev),"V2 device");
        checked(cuDeviceGetAttribute(&major,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,dev),"V2 major");
        checked(cuDeviceGetAttribute(&minor,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,dev),"V2 minor");
        if(major!=8 || minor!=6 || major*10+minor<TST_CUDA_PTX_ARCH)
            throw Error(ErrorCode::invalid_device,"V2 feasibility prototype requires SM 8.6");
        try {
            checked(cuModuleLoadData(&module_,tst_cuda_ptx),"V2 module");
            checked(cuModuleGetFunction(&generate_,module_,"tst_v2_generate"),"V2 generate");
            checked(cuModuleGetFunction(&trim_,module_,"tst_v2_trim"),"V2 trim");
            checked(cuModuleGetFunction(&trim_domain_,module_,"tst_v2_trim_domain"),"V2 trim_domain");
            checked(cuModuleGetFunction(&trim_magazine_,module_,"tst_v2_trim_magazine"),"V2 trim_magazine");
            checked(cuModuleGetFunction(&hash_,module_,"tst_v2_hash"),"V2 hash");
            checked(cuModuleGetFunction(&recover_,module_,"tst_v2_recover"),"V2 recover");
            checked(cuStreamCreate(&stream_,CU_STREAM_NON_BLOCKING),"V2 stream");
        } catch(...) { close();throw; }
        hash_table_=w_.degrees;
        counts_a_=hash_table_+8ULL*p_.hash_slots;
        counts_b_=counts_a_+4ULL*p_.buckets;
        error_=counts_b_+4ULL*p_.buckets;
    }
    ~V2Executor() override {close();}
    ExecutionTimings timings() const override {return timings_;}
    void begin_graph() override {
        sync();timings_={};
        src_=w_.edges;dst_=w_.alive;in_counts_=counts_a_;out_counts_=counts_b_;
        in_cap_=p_.capacity_a;out_cap_=p_.capacity_b;side_=0;live_=p_.edges;
        filtering_=recovering_=short_recovery_=deferred_trim_=false;
        checked(cuMemsetD32Async(counts_a_,0,2ULL*p_.buckets+1,stream_),"V2 reset counts/status");
    }
    void generate(const c29s::Keys& keys,unsigned begin,unsigned count) override {
        range(begin,count); keys_=keys;unsigned mask=p_.edges-1;
        void* args[]={&keys_[0],&keys_[1],&keys_[2],&keys_[3],&mask,&begin,&count,
                      &src_,&in_counts_,&in_cap_,&p_.local_bits,&error_};
        launch(generate_,(count/64+255)/256,args);
    }
    // Endpoint records already reside in the correct buckets. No dense array,
    // separate histogram, prefix scan, original-ID gather or alive map is needed.
    void clear_degrees(unsigned b,unsigned n) override {range(b,n);}
    void count_degrees(unsigned s,unsigned b,unsigned n) override {range(b,n);partition(s);}
    // Accumulate the full trim range across all chunks; issue one batched launch in counter().
    // The out_counts_ clear is issued eagerly so it precedes the deferred trim on the stream.
    void filter(unsigned s,unsigned begin,unsigned count) override {
        range(begin,count);partition(s);
        if(!begin) {
            checked(cuMemsetD32Async(out_counts_,0,p_.buckets,stream_),"V2 clear destination counts");
            filtering_=true;deferred_trim_=false;
        }
        unsigned width=1u<<p_.local_bits;
        unsigned first=(begin+width-1)/width,end=(begin+count+width-1)/width;
        if(first==end) return;
        deferred_trim_=true; // at least one non-empty range accumulated
    }
    void reset_counter() override {
        check_status();filtering_=recovering_=short_recovery_=deferred_trim_=false;
        checked(cuMemsetD32Async(w_.counter,0,1,stream_),"V2 reset counter");
    }
    unsigned counter() override {
        // Issue deferred trim: all buckets in one launch, avoiding empty late-bucket overhead.
        if(filtering_ && deferred_trim_) {
            unsigned zero=0;
            // Magazine trim requires enough buckets so each destination slot
            // receives < V2_MAG_DEPTH edges per domain sweep.  Fall back to
            // standard trim for small graphs where this condition fails.
            if(p_.magazine_trim && p_.buckets > p_.capacity_a / 3u) {
                // Single-pass: classify once, cache dests in SMEM, sweep domains.
                // smem = state(2*words*4) + dest_cache(align4(cap*2))
                //      + mag_count(64*4) + magazine(64*MAG_DEPTH*8) + reduction(8*4)
                constexpr unsigned MAG_DEPTH=14; // must match V2_MAG_DEPTH in v2_kernels.cuh
                const unsigned words=(1u<<p_.local_bits)/32u;
                const unsigned smem_state=2u*words*4u;
                const unsigned smem_cache=(p_.capacity_a*2u+3u)&~3u;
                const unsigned smem_rest=64u*4u+64u*MAG_DEPTH*8u+8u*4u; // counts+mag+reduction
                const unsigned smem=smem_state+smem_cache+smem_rest;
                void* args[]={&src_,&dst_,&in_counts_,&out_counts_,&in_cap_,&out_cap_,
                              &p_.local_bits,&side_,&zero,&p_.buckets,&error_,&w_.counter};
                launch_smem(trim_magazine_,p_.buckets,args,smem);
            } else if(p_.domain_trim) {
                unsigned d_width=1u<<p_.domain_bits;
                for(unsigned d_low=0;d_low<p_.buckets;d_low+=d_width) {
                    unsigned accum=(d_low==0)?1u:0u;
                    void* args[]={&src_,&dst_,&in_counts_,&out_counts_,&in_cap_,&out_cap_,
                                  &p_.local_bits,&side_,&zero,&d_low,&d_width,&accum,
                                  &error_,&w_.counter};
                    launch(trim_domain_,p_.buckets,args);
                }
            } else {
                void* args[]={&src_,&dst_,&in_counts_,&out_counts_,&in_cap_,&out_cap_,
                              &p_.local_bits,&side_,&zero,&error_,&w_.counter};
                launch(trim_,p_.buckets,args);
            }
            deferred_trim_=false;
        }
        // Issue deferred hash build + full-range recover in two ordered stream launches.
        // Clear recovering_ before sync so a redundant counter() call cannot re-fire.
        bool do_recover=recovering_ && !short_recovery_;
        if(do_recover) {
            unsigned zero=0;
            void* hargs[]={&src_,&in_counts_,&in_cap_,&zero,&hash_table_,&p_.hash_slots,&error_};
            launch(hash_,p_.buckets,hargs);
            unsigned mask=p_.edges-1,all=p_.edges;
            void* rargs[]={&keys_[0],&keys_[1],&keys_[2],&keys_[3],&mask,&zero,&all,
                           &hash_table_,&p_.hash_slots,&w_.survivors,&p_.survivor_capacity,
                           &w_.counter,&error_};
            launch(recover_,(p_.edges/64+255)/256,rargs);
            recovering_=false;
        }
        check_status();unsigned count=0;copy(&count,w_.counter,4);
        if(filtering_) {
            if(count>live_) throw Error(ErrorCode::driver,"V2 trim population mismatch");
            live_-=count;std::swap(src_,dst_);std::swap(in_counts_,out_counts_);std::swap(in_cap_,out_cap_);
            side_^=1;filtering_=false;
        } else if(do_recover && count!=live_)
            throw Error(ErrorCode::driver,"V2 deferred recovery population mismatch");
        return count;
    }
    // On begin=0: set up recovery state and clear the hash table asynchronously.
    // Hash build and full-range recover are deferred to counter() as ordered stream launches.
    void compact(unsigned begin,unsigned count) override {
        range(begin,count);
        if(!begin) {
            recovering_=true;short_recovery_=live_>p_.survivor_capacity;
            if(short_recovery_) {
                checked(cuMemcpyHtoDAsync(w_.counter,&live_,4,stream_),"V2 oversized tail count");sync();return;
            }
            checked(cuMemsetD8Async(hash_table_,255,8ULL*p_.hash_slots,stream_),"V2 clear endpoint hash");
        }
        // All subsequent compact() chunks are no-ops; counter() issues hash+recover.
    }
    void read(std::span<algorithm::Survivor> records) override {
        if(records.size()>p_.survivor_capacity) throw Error(ErrorCode::invalid_request,"V2 survivor copy bound");
        check_status();copy(records.data(),w_.survivors,records.size_bytes());
    }
private:
    void range(unsigned b,unsigned n) const {
        if(!n || b>p_.edges || n>p_.edges-b || b%64 || n%64)
            throw Error(ErrorCode::invalid_request,"V2 aligned range required");
    }
    void partition(unsigned s) const {
        if(s!=side_) throw Error(ErrorCode::invalid_request,"V2 endpoint orientation mismatch");
    }
    void sync() {
        auto start=std::chrono::steady_clock::now();
        checked(cuStreamSynchronize(stream_),"V2 synchronize");pending_=0;++timings_.synchronizations;
        timings_.synchronization_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    }
    void copy(void* dst,Address src,std::size_t size) {
        auto start=std::chrono::steady_clock::now();
        checked(cuMemcpyDtoH(dst,src,size),"V2 host copy");++timings_.transfers;
        timings_.transfer_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    }
    void check_status() {
        sync();unsigned error=0;copy(&error,error_,4);
        if(error) throw Error(ErrorCode::driver,"V2 bucket/hash overflow; graph discarded");
    }
    void launch(CUfunction fn,unsigned blocks,void** args) {
        checked(cuLaunchKernel(fn,blocks,1,1,256,1,1,0,stream_,args,nullptr),"V2 launch");
        if(++pending_==32) sync();
    }
    void launch_smem(CUfunction fn,unsigned blocks,void** args,unsigned smem) {
        checked(cuLaunchKernel(fn,blocks,1,1,256,1,1,smem,stream_,args,nullptr),"V2 launch_smem");
        if(++pending_==32) sync();
    }
    void record(CUresult r) noexcept {
        if(r!=CUDA_SUCCESS) {cleanup_->last_native_error.store(static_cast<int>(r));cleanup_->failures.fetch_add(1);}
    }
    void close() noexcept {
        if(stream_) {record(cuStreamSynchronize(stream_));record(cuStreamDestroy(stream_));stream_=nullptr;}
        if(module_) {record(cuModuleUnload(module_));module_=nullptr;}
    }
    Workspace w_;MemoryPlan p_;std::shared_ptr<CleanupStatus> cleanup_;
    CUmodule module_=nullptr;CUstream stream_=nullptr;
    CUfunction generate_{},trim_{},trim_domain_{},trim_magazine_{},hash_{},recover_{};
    Address src_=0,dst_=0,in_counts_=0,out_counts_=0,counts_a_=0,counts_b_=0,error_=0,hash_table_=0;
    unsigned in_cap_=0,out_cap_=0,side_=0,live_=0,pending_=0;
    bool filtering_=false,recovering_=false,short_recovery_=false,deferred_trim_=false;
    c29s::Keys keys_{};ExecutionTimings timings_{};
};
}
std::unique_ptr<Executor> v2_executor(const Workspace& w,const MemoryPlan& p,std::shared_ptr<CleanupStatus> c) {
    return std::make_unique<V2Executor>(w,p,std::move(c));
}
}
