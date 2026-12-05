// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// V3 staged-seeding feasibility executor. The trim, hash, recover and read
// methods are verbatim copies of the accepted V2 executor over the same
// kernels; only generation is replaced by the two-level staged path
// (v3_seed.cuh). The coarse stage is a transient allocation that replaces the
// (deferred) trim buffer during seeding; any magazine, coarse-group or fine
// destination overflow sets a sticky error and fails closed.
#include "tst/cuda_execution.hpp"
#include <cuda.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>
#include "tst_cuda_ptx.hpp"
namespace tst::cuda {
namespace {
void checked(CUresult r,const char* op) {
    if(r==CUDA_SUCCESS) return;
    const char* name=nullptr; cuGetErrorName(r,&name);
    throw Error(r==CUDA_ERROR_OUT_OF_MEMORY ? ErrorCode::memory_limit : ErrorCode::driver,
                std::string(op)+": "+(name ? name : "CUDA error"),static_cast<int>(r));
}
using Clock = std::chrono::steady_clock;
class V3Executor final : public Executor {
public:
    V3Executor(const Workspace& w,const MemoryPlan& p,std::shared_ptr<CleanupStatus> c)
        : w_(w),p_(p),cleanup_(std::move(c)) {
        CUdevice dev{};int major=0,minor=0;
        checked(cuCtxGetDevice(&dev),"V3 device");
        checked(cuDeviceGetAttribute(&major,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,dev),"V3 major");
        checked(cuDeviceGetAttribute(&minor,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,dev),"V3 minor");
        if(major!=8 || minor!=6 || major*10+minor<TST_CUDA_PTX_ARCH)
            throw Error(ErrorCode::invalid_device,"V3 staged prototype requires SM 8.6");
        checked(cuCtxGetCurrent(&context_),"V3 get context");
        if(!context_) throw Error(ErrorCode::driver,"V3 no current context at construction");
        try {
            checked(cuModuleLoadData(&module_,tst_cuda_ptx),"V3 module");
            checked(cuModuleGetFunction(&generate_,module_,"tst_v2_generate"),"V3 direct generate");
            checked(cuModuleGetFunction(&seed_a_,module_,"tst_v3_seed_a"),"V3 seed a");
            checked(cuModuleGetFunction(&seed_b_,module_,"tst_v3_seed_b"),"V3 seed b");
            checked(cuModuleGetFunction(&trim_,module_,"tst_v2_trim"),"V3 trim");
            checked(cuModuleGetFunction(&trim_warp_,module_,"tst_v2_trim_warp"),"V3 trim warp");
            checked(cuModuleGetFunction(&hash_,module_,"tst_v2_hash"),"V3 hash");
            checked(cuModuleGetFunction(&recover_,module_,"tst_v2_recover"),"V3 recover");
            checked(cuModuleGetFunction(&xhash_,module_,"tst_v2_xor_hash"),"V3 xor hash");
            checked(cuStreamCreate(&stream_,CU_STREAM_NON_BLOCKING),"V3 stream");
            checked(cuMemAlloc(reinterpret_cast<CUdeviceptr*>(&coarse_counts_),4ULL*p_.coarse_groups+8),"V3 coarse counts");
        } catch(...) { close();throw; }
        hash_table_=w_.degrees;
        counts_a_=hash_table_+8ULL*p_.hash_slots;
        counts_b_=counts_a_+4ULL*p_.buckets;
        error_=counts_b_+4ULL*p_.buckets;
        coarse_row_shift_=std::countr_zero(p_.edges)-std::countr_zero(p_.coarse_rows);
    }
    ~V3Executor() override {close();}
    ExecutionTimings timings() const override {return timings_;}
    void begin_graph() override {
        sync();timings_={};
        src_=w_.edges;dst_=b_;in_counts_=counts_a_;out_counts_=counts_b_;
        in_cap_=p_.capacity_a;out_cap_=p_.capacity_b;side_=0;live_=p_.edges;
        filtering_=recovering_=short_recovery_=deferred_trim_=false;
        generation_done_=false;
        checked(cuMemsetD32Async(counts_a_,0,2ULL*p_.buckets+1,stream_),"V3 reset counts/status");
        checked(cuMemsetD32Async(coarse_counts_,0,p_.coarse_groups,stream_),"V3 reset coarse counts");
    }
    // Two-level staged generation: chunks keep the solver's bounded launch and
    // stop-check structure; every chunk hashes only its own chain range. The
    // final chunk refines coarse groups into the V2 fine buckets, drains the
    // stream, releases the transient coarse region and allocates the deferred
    // trim buffer. All of this stays inside the solver's generation window.
    void generate(const c29s::Keys& keys,unsigned begin,unsigned count) override {
        range(begin,count); keys_=keys;unsigned mask=p_.edges-1;
        // The transient coarse stage is released after the one generation this
        // pipeline allows per graph; a repeated final chunk would re-seed onto
        // freed-and-reallocated storage. Fail closed deterministically.
        if(generation_done_) {
            checked(cuMemsetD32Async(error_,0,1,stream_),"V3 repeated generation clear");
            unsigned one=1;
            checked(cuMemcpyHtoDAsync(error_,&one,1,stream_),"V3 repeated generation mark");
            return;
        }
        const bool stage_times=std::getenv("TST_V3_STAGE_TIMES")!=nullptr;
        const auto t_alloc0=Clock::now();
        if(!coarse_) checked(cuMemAlloc(reinterpret_cast<CUdeviceptr*>(&coarse_),p_.coarse_bytes),"V3 coarse alloc");
        void* args[]={&keys_[0],&keys_[1],&keys_[2],&keys_[3],&mask,&begin,&count,
                      &coarse_,&coarse_counts_,&p_.coarse_capacity,&coarse_row_shift_,&p_.coarse_rows,
                      &p_.coarse_cols,&error_};
        launch(seed_a_,(count/64+255)/256,args);
        if(stage_times) { sync(); const double chunk_total=std::chrono::duration<double>(Clock::now()-t_alloc0).count(); stage_a_+=chunk_total; stage_last_=chunk_total; }
        if(begin+count==p_.edges) {
            // A sticky error means the coarse stage already failed closed; the
            // refine must not read never-written coarse slots of a dead graph.
            unsigned sticky=0; copy(&sticky,error_,4);
            if(!sticky) {
                void* rargs[]={&coarse_,&coarse_counts_,&p_.coarse_capacity,&src_,&in_counts_,
                               &p_.capacity_a,&p_.local_bits,&coarse_row_shift_,&p_.coarse_rows,
                               &p_.coarse_cols,&seed_splits_,&error_};
                launch(seed_b_,p_.coarse_groups*seed_splits_,rargs);
            }
            sync(); // drain before releasing the coarse region
            if(stage_times) {
                const double total=std::chrono::duration<double>(Clock::now()-t_alloc0).count();
                std::fprintf(stderr,"v3 stages: seed_a %.6f s, seed_b %.6f s (graph done)\n",
                             stage_a_-stage_last_,total-stage_last_);
                stage_a_=stage_b_=0;
            }
            checked(cuMemFree(static_cast<CUdeviceptr>(coarse_)),"V3 coarse free");coarse_=0;
            if(!b_) checked(cuMemAlloc(reinterpret_cast<CUdeviceptr*>(&b_),p_.alive_bytes),"V3 trim buffer alloc");
            dst_=b_; // begin_graph captured b_ before it existed on the first graph
            generation_done_=true;
        }
    }
    // The following methods are byte-identical copies of the accepted V2
    // executor: bucket-resident records need no dense arrays or histograms.
    void clear_degrees(unsigned b,unsigned n) override {range(b,n);}
    void count_degrees(unsigned s,unsigned b,unsigned n) override {range(b,n);partition(s);}
    void filter(unsigned s,unsigned begin,unsigned count) override {
        range(begin,count);partition(s);
        if(!begin) {
            checked(cuMemsetD32Async(out_counts_,0,p_.buckets,stream_),"V3 clear destination counts");
            filtering_=true;deferred_trim_=false;
        }
        unsigned width=1u<<p_.local_bits;
        unsigned first=(begin+width-1)/width,end=(begin+count+width-1)/width;
        if(first==end) return;
        deferred_trim_=true;
    }
    void reset_counter() override {
        check_status();filtering_=recovering_=short_recovery_=deferred_trim_=false;
        checked(cuMemsetD32Async(w_.counter,0,1,stream_),"V3 reset counter");
    }
    unsigned counter() override {
        if(filtering_ && deferred_trim_) {
            if(static_cast<unsigned long long>(live_)<=256ULL*p_.buckets) {
                void* args[]={&src_,&dst_,&in_counts_,&out_counts_,&in_cap_,&out_cap_,
                              &p_.local_bits,&side_,&p_.buckets,&error_,&w_.counter};
                launch(trim_warp_,(p_.buckets+7)/8,args);
            } else {
                unsigned zero=0;
                void* args[]={&src_,&dst_,&in_counts_,&out_counts_,&in_cap_,&out_cap_,
                              &p_.local_bits,&side_,&zero,&error_,&w_.counter};
                launch(trim_,p_.buckets,args);
            }
            deferred_trim_=false;
        }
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
            if(count>live_) throw Error(ErrorCode::driver,"V3 trim population mismatch");
            live_-=count;std::swap(src_,dst_);std::swap(in_counts_,out_counts_);std::swap(in_cap_,out_cap_);
            side_^=1;filtering_=false;
        } else if(do_recover && count!=live_)
            throw Error(ErrorCode::driver,"V3 deferred recovery population mismatch");
        return count;
    }
    void compact(unsigned begin,unsigned count) override {
        range(begin,count);
        if(!begin) {
            recovering_=true;short_recovery_=live_>p_.survivor_capacity;
            if(short_recovery_) {
                checked(cuMemcpyHtoDAsync(w_.counter,&live_,4,stream_),"V3 oversized tail count");sync();return;
            }
            checked(cuMemsetD8Async(hash_table_,255,8ULL*p_.hash_slots,stream_),"V3 clear endpoint hash");
        }
    }
    void read(std::span<algorithm::Survivor> records) override {
        if(records.size()>p_.survivor_capacity) throw Error(ErrorCode::invalid_request,"V3 survivor copy bound");
        check_status();copy(records.data(),w_.survivors,records.size_bytes());
    }
    // Runs staged and direct V2 generation on the same keys; compares per-bucket
    // populations, an order-independent XOR fingerprint, and on bounded sizes the
    // exact sorted edge multisets. Overwrites buffer A only after the graph has
    // completed and its survivors were extracted.
    StagedResult validate_staged(const c29s::Keys& keys) override {
        CUcontext current_ctx=nullptr; cuCtxGetCurrent(&current_ctx);
        const bool need_push=(current_ctx!=context_);
        if(need_push) checked(cuCtxPushCurrent(context_),"V3 push context");
        struct CtxGuard { bool push; ~CtxGuard() noexcept { if(push){CUcontext c;cuCtxPopCurrent(&c);} } } ctx_guard{need_push};
        StagedResult r; r.supported=true;
        r.buckets=p_.buckets;r.coarse_groups=p_.coarse_groups;
        r.coarse_capacity=p_.coarse_capacity;r.coarse_bytes=p_.coarse_bytes;
        const bool exact=p_.edges<=(1u<<20)&&p_.buckets<=512u;
        r.exact_multiset=exact;
        c29s::Keys k=keys;
        unsigned mask=p_.edges-1;
        Address accum=coarse_counts_+4ULL*p_.coarse_groups;
        // The completed graph no longer reads buffer A/B or the endpoint hash;
        // releasing the trim buffer lets the transient coarse stage fit at full
        // size. The next graph's generation re-allocates it lazily.
        if (b_) { sync(); checked(cuMemFree(static_cast<CUdeviceptr>(b_)),"V3 validate trim buffer release"); b_=0; }
        std::vector<std::uint64_t> pairs_a,pairs_b;
        std::vector<unsigned> counts_a(p_.buckets),counts_b(p_.buckets);
        // Pass 1: staged two-level generation into buffer A.
        checked(cuMemsetD32Async(coarse_counts_,0,p_.coarse_groups+2,stream_),"V3 clear coarse counts+accum");
        checked(cuMemsetD32Async(counts_a_,0,p_.buckets,stream_),"V3 clear fine counts");
        checked(cuMemsetD32Async(error_,0,1,stream_),"V3 clear error");
        sync();
        auto t0=Clock::now();
        if(!coarse_) checked(cuMemAlloc(reinterpret_cast<CUdeviceptr*>(&coarse_),p_.coarse_bytes),"V3 coarse alloc");
        {unsigned begin=0,count=p_.edges;
         void* args[]={&k[0],&k[1],&k[2],&k[3],&mask,&begin,&count,
                       &coarse_,&coarse_counts_,&p_.coarse_capacity,&coarse_row_shift_,&p_.coarse_rows,
                       &p_.coarse_cols,&error_};
         launch(seed_a_,(count/64+255)/256,args);}
        {void* rargs[]={&coarse_,&coarse_counts_,&p_.coarse_capacity,&w_.edges,&counts_a_,
                        &p_.capacity_a,&p_.local_bits,&coarse_row_shift_,&p_.coarse_rows,
                        &p_.coarse_cols,&seed_splits_,&error_};
         launch(seed_b_,p_.coarse_groups*seed_splits_,rargs);}
        {void* hargs[]={&w_.edges,&counts_a_,&p_.capacity_a,&accum};
         launch(xhash_,p_.buckets,hargs);}
        sync();
        checked(cuMemFree(static_cast<CUdeviceptr>(coarse_)),"V3 coarse free");coarse_=0;
        r.staged_seconds=std::chrono::duration<double>(Clock::now()-t0).count();
        {unsigned error=0;copy(&error,error_,4);
         if(error) throw Error(ErrorCode::driver,"V3 staged generation overflow; graph discarded");}
        copy(counts_a.data(),counts_a_,4ULL*p_.buckets);
        for(auto c:counts_a) r.staged_total_edges+=c;
        copy(&r.staged_xor_hash,accum,8);
        if(exact) pairs_a=read_records(counts_a);
        // Pass 2: direct V2 generation on the same keys.
        checked(cuMemsetD32Async(counts_a_,0,p_.buckets,stream_),"V3 clear fine counts v2");
        checked(cuMemsetD32Async(accum,0,2,stream_),"V3 clear accum v2");
        checked(cuMemsetD32Async(error_,0,1,stream_),"V3 clear error v2");
        sync();
        t0=Clock::now();
        {unsigned begin=0,count=p_.edges;
         void* args[]={&k[0],&k[1],&k[2],&k[3],&mask,&begin,&count,
                       &w_.edges,&counts_a_,&p_.capacity_a,&p_.local_bits,&error_};
         launch(generate_,(count/64+255)/256,args);}
        {void* hargs[]={&w_.edges,&counts_a_,&p_.capacity_a,&accum};
         launch(xhash_,p_.buckets,hargs);}
        sync();
        r.v2_gen_seconds=std::chrono::duration<double>(Clock::now()-t0).count();
        {unsigned error=0;copy(&error,error_,4);
         if(error) throw Error(ErrorCode::driver,"V3 direct generation overflow; graph discarded");}
        copy(counts_b.data(),counts_a_,4ULL*p_.buckets);
        for(auto c:counts_b) r.v2_total_edges+=c;
        copy(&r.v2_xor_hash,accum,8);
        if(exact) pairs_b=read_records(counts_b);
        r.counts_match=counts_a==counts_b&&r.staged_total_edges==r.v2_total_edges;
        r.xor_match=r.staged_xor_hash==r.v2_xor_hash;
        if(exact) {
            auto key=[](std::uint64_t p){return p;};
            std::sort(pairs_a.begin(),pairs_a.end(),[&](auto x,auto y){return key(x)<key(y);});
            std::sort(pairs_b.begin(),pairs_b.end(),[&](auto x,auto y){return key(x)<key(y);});
            r.multiset_match=pairs_a==pairs_b;
        }
        return r;
    }
private:
    std::vector<std::uint64_t> read_records(const std::vector<unsigned>& counts) {
        std::vector<std::uint64_t> pairs;
        pairs.reserve(static_cast<std::size_t>(p_.edges));
        for(unsigned b=0;b<p_.buckets;++b) {
            if(!counts[b]) continue;
            std::vector<algorithm::Edge> records(counts[b]);
            copy(records.data(),w_.edges+8ULL*b*p_.capacity_a,8ULL*counts[b]);
            for(const auto& e:records) pairs.push_back(v2_key(e));
        }
        return pairs;
    }
    static std::uint64_t v2_key(const algorithm::Edge& e) {
        return static_cast<std::uint64_t>(e.u)|(static_cast<std::uint64_t>(e.v)<<32);
    }
    void range(unsigned b,unsigned n) const {
        if(!n || b>p_.edges || n>p_.edges-b || b%64 || n%64)
            throw Error(ErrorCode::invalid_request,"V3 aligned range required");
    }
    void partition(unsigned s) const {
        if(s!=side_) throw Error(ErrorCode::invalid_request,"V3 endpoint orientation mismatch");
    }
    void sync() {
        auto start=Clock::now();
        checked(cuStreamSynchronize(stream_),"V3 synchronize");pending_=0;++timings_.synchronizations;
        timings_.synchronization_seconds+=std::chrono::duration<double>(Clock::now()-start).count();
    }
    void copy(void* dst,Address src,std::size_t size) {
        auto start=Clock::now();
        checked(cuMemcpyDtoH(dst,src,size),"V3 host copy");++timings_.transfers;
        timings_.transfer_seconds+=std::chrono::duration<double>(Clock::now()-start).count();
    }
    void check_status() {
        sync();unsigned error=0;copy(&error,error_,4);
        if(error) throw Error(ErrorCode::driver,"V3 bucket/hash overflow; graph discarded");
    }
    void launch(CUfunction fn,unsigned blocks,void** args) {
        checked(cuLaunchKernel(fn,blocks,1,1,256,1,1,0,stream_,args,nullptr),"V3 launch");
        if(++pending_==32) sync();
    }
    void record(CUresult r) noexcept {
        if(r!=CUDA_SUCCESS) {cleanup_->last_native_error.store(static_cast<int>(r));cleanup_->failures.fetch_add(1);}
    }
    void close() noexcept {
        if(stream_) {record(cuStreamSynchronize(stream_));record(cuStreamDestroy(stream_));stream_=nullptr;}
        if(coarse_) {record(cuMemFree(static_cast<CUdeviceptr>(coarse_)));coarse_=0;}
        if(coarse_counts_) {record(cuMemFree(static_cast<CUdeviceptr>(coarse_counts_)));coarse_counts_=0;}
        if(b_) {record(cuMemFree(static_cast<CUdeviceptr>(b_)));b_=0;}
        if(module_) {record(cuModuleUnload(module_));module_=nullptr;}
    }
    Workspace w_;MemoryPlan p_;std::shared_ptr<CleanupStatus> cleanup_;
    CUcontext context_=nullptr;
    CUmodule module_=nullptr;CUstream stream_=nullptr;
    CUfunction generate_{},seed_a_{},seed_b_{},trim_{},trim_warp_{},hash_{},recover_{},xhash_{};
    Address src_=0,dst_=0,in_counts_=0,out_counts_=0,counts_a_=0,counts_b_=0,error_=0,hash_table_=0;
    Address coarse_=0,coarse_counts_=0,b_=0;
    unsigned coarse_row_shift_=0;
    unsigned seed_splits_=32; // seed_b blocks per coarse group
    double stage_a_=0,stage_b_=0,stage_last_=0;
    unsigned in_cap_=0,out_cap_=0,side_=0,live_=0,pending_=0;
    bool filtering_=false,recovering_=false,short_recovery_=false,deferred_trim_=false,generation_done_=false;
    c29s::Keys keys_{};ExecutionTimings timings_{};
};
}
std::unique_ptr<Executor> v3_executor(const Workspace& w,const MemoryPlan& p,std::shared_ptr<CleanupStatus> c) {
    return std::make_unique<V3Executor>(w,p,std::move(c));
}
}
