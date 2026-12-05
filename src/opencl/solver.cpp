// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Leaf peeling + incremental adjacency/DFS adapted from Tromp mean.cu/graph.hpp;
// (c) 2013-2020 John Tromp, (c) 2018-2020 Jiri Vadura (photon) and John Tromp.
// GPL-2.0-or-later alternative selected; see third_party/README.md.
#include "tst/opencl.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>
#ifdef TST_HAS_OPENCL
#include <CL/cl.h>
#include "tst_opencl_source.hpp"
#endif
namespace tst::opencl {
namespace {
using Clock = std::chrono::steady_clock;
struct Timer {
    double& seconds;
    Clock::time_point start = Clock::now();
    ~Timer() { seconds += std::chrono::duration<double>(Clock::now()-start).count(); }
};
struct Halt { solver::Status status; };
class Control {
public:
    Control(const solver::Limits& limits, std::stop_token stop, solver::Result& result)
        : limits_(limits), stop_(stop), result_(result) {}
    void check() const { if (stop_.stop_requested()) throw Halt{solver::Status::cancelled}; }
    template<class F> void perform(std::uint64_t steps, F operation) {
        check();
        if (steps > limits_.work_steps - result_.statistics.work_steps) throw Halt{solver::Status::work_limit};
        operation(); result_.statistics.work_steps += steps; check();
    }
    std::uint64_t remaining() const { return limits_.work_steps-result_.statistics.work_steps; }
    void step() { perform(1, [] {}); }
private:
    const solver::Limits& limits_;
    std::stop_token stop_;
    solver::Result& result_;
};

// Device-side tail scratch, mirrored from kernels.cl.
constexpr unsigned kTailRemoved=2u,kTailMaxPasses=120u;
constexpr unsigned kTailWords=256u+2u*(1u+2u*kTailMaxPasses);
constexpr unsigned kTailOverflow=1u,kTailTimeout=2u,kTailEntryTimeout=8u;
struct Plan {
    unsigned edges, bits, buckets, shards, shard_buckets, capacity_a, capacity_b, capacity, slots;
    unsigned target_capacity, record_bytes;
    bool compact;
    std::uint64_t a_bytes, b_bytes, target_bytes, max_buffer_bytes, device_bytes, host_bytes;
};
Plan plan(solver::Graph graph,const solver::Limits& limits,const SolverOptions& options) {
    if(graph.edge_bits<6 || graph.edge_bits>29 || !limits.work_steps ||
       !limits.max_solutions || limits.max_solutions>64)
        throw std::invalid_argument("graph bits 6..29, positive work and 1..64 solution slots required");
    if(options.early_trim && (!options.batched || options.trim_split_diagnostic))
        throw std::invalid_argument("early trimming requires batched execution without split diagnostic");
    if(options.shard_indexing && !options.pipeline)
        throw std::invalid_argument("shard indexing requires all accepted execution optimizations");
    if(options.deferred_recovery && !options.shard_indexing)
        throw std::invalid_argument("deferred recovery requires all accepted execution optimizations");
    if(options.compact_edges && (!options.shard_indexing || options.trim_split_diagnostic))
        throw std::invalid_argument("compact split-plane records require all accepted execution optimizations without the split diagnostic");
    if(options.active_tail && (!options.batched || options.trim_rounds>64 ||
       options.compact_edges || options.trim_split_diagnostic || options.prototype_passes))
        throw std::invalid_argument("active tail requires batched execution, at most 64 rounds and no compact, split or prototype modes");
    if(options.prototype_passes && (!options.batched || options.trim_split_diagnostic ||
       options.prototype_passes>8))
        throw std::invalid_argument("bounded prototype requires batched execution, at most eight passes and no split diagnostic");
    if(options.pipeline && !options.kernel_efficiency)
        throw std::invalid_argument("pipeline requires all accepted execution optimizations");
    if(options.diagnostic_late_bucket_capacity && (!options.pipeline || options.diagnostic_late_bucket_capacity>17408))
        throw std::invalid_argument("late bucket fault injection requires pipeline and bounded capacity");
    if(options.kernel_efficiency && (!options.batched || !options.early_trim || !options.hash_batch))
        throw std::invalid_argument("kernel efficiency requires batched early trimming and hash batching");
    if(options.hash_batch && (!options.batched || !options.early_trim))
        throw std::invalid_argument("hash batching requires batched early trimming");
    if(options.trim_split_diagnostic && (!options.batched || !options.profiling))
        throw std::invalid_argument("split diagnostic requires batched execution and profiling");
    if(options.diagnostic_bucket_capacity>17408)
        throw std::invalid_argument("diagnostic bucket capacity out of range");
    if(options.ordinal<0 || !options.trim_rounds || options.trim_rounds>256 ||
       !options.survivor_capacity || options.survivor_capacity>(1u<<20) ||
       options.chunk_edges<64 || options.chunk_edges>(1u<<20) || options.chunk_edges%64)
        throw std::invalid_argument("invalid OpenCL device, trim, capacity or aligned chunk option");
    Plan p{};
    p.edges=1u<<graph.edge_bits;p.bits=std::min(graph.edge_bits,14u);
    unsigned nodes=1u<<p.bits;
    p.buckets=p.edges>>p.bits;p.shards=std::min(4u,p.buckets);p.shard_buckets=p.buckets/p.shards;
    p.capacity_a=nodes+nodes/16; // bounded 6.25% initial bucket headroom
    p.capacity_b=3*nodes/4; // first peel retains ~63.2%; runtime overflow is fatal
    // Odd uint2 strides reduce address aliasing in GCN5 scattered writes.
    // Shrink one slot per bucket instead of allocating padding. Checked capacities
    // remain explicit, and a single-bucket graph has no inter-bucket aliasing.
    if(options.early_trim && p.buckets>1) {--p.capacity_a;--p.capacity_b;}
    if(options.diagnostic_bucket_capacity) {
        p.capacity_a=std::min(p.capacity_a,options.diagnostic_bucket_capacity);
        p.capacity_b=std::min(p.capacity_b,options.diagnostic_bucket_capacity);
    }
    p.capacity=std::min(p.edges,options.survivor_capacity);
    p.slots=1;while(p.slots<2*p.capacity) p.slots*=2;
    if(options.trim_split_diagnostic && p.slots<1024)
        throw std::invalid_argument("diagnostic scratch too small");
    p.target_capacity=options.deferred_recovery ? solver::Graph::cycle_size*limits.max_solutions : 0;
    p.compact=options.compact_edges;
    p.record_bytes=p.compact ? 6u : 8u;
    p.a_bytes=std::uint64_t{p.record_bytes}*p.buckets*p.capacity_a;
    p.b_bytes=std::uint64_t{p.record_bytes}*p.buckets*p.capacity_b;
    p.target_bytes=8ULL*p.target_capacity;
    // Endpoint ping-pong, counts, status, tail, index hash, ID-recovered records,
    // and the small deferred-recovery target-pair list.
    p.device_bytes=p.a_bytes+p.b_bytes+8ULL*p.buckets+8+20ULL*p.capacity+4ULL*p.slots+p.target_bytes;
    // One persistent tail launch keeps its barrier scratch and two bucket lists.
    if(options.active_tail) p.device_bytes+=sizeof(std::uint32_t)*kTailWords+8ULL*p.buckets;
    // Largest single shard allocation, checked against CL_DEVICE_MAX_MEM_ALLOC_SIZE.
    const auto compact_max=4ULL*p.shard_buckets*std::max(p.capacity_a,p.capacity_b);
    p.max_buffer_bytes=std::max<std::uint64_t>({p.compact ? compact_max : p.a_bytes/p.shards,
                                 p.compact ? compact_max : p.b_bytes/p.shards,
                                 8ULL*p.capacity,4ULL*p.slots,12ULL*p.capacity,
                                 8ULL*p.buckets,p.target_bytes});
    // Recovery records 12C + labels 8C + heads 8C + links 16C + visited 2C.
    p.host_bytes=46ULL*p.capacity+limits.max_solutions*sizeof(solver::Candidate);
    if(options.pipeline) p.host_bytes+=16; // two 8-byte host status snapshots
    return p;
}
constexpr auto nil = std::numeric_limits<std::uint32_t>::max();
struct Link { std::uint32_t next, to; };
// Sorted original IDs make discovery independent of GPU compaction scheduling.
// Exact endpoint compression (no hashing collisions) bounds host storage by survivors.
class Recovery {
public:
    Recovery(Survivor* records, std::uint32_t count, const solver::Job& job,
             const solver::Limits& limits, solver::Result& result, Control& control)
        : records_(records), count_(count), job_(job), limits_(limits), result_(result), control_(control),
          labels_(std::make_unique<std::uint32_t[]>(2ULL*count)),
          heads_(std::make_unique<std::uint32_t[]>(2ULL*count)),
          links_(std::make_unique<Link[]>(2ULL*count)),
          visited_(std::make_unique<std::uint8_t[]>(2ULL*count)) {}
    void run() {
        control_.check();
        std::sort(records_, records_ + count_, [](auto a, auto b) { return a.id < b.id; });
        const auto n = std::uint32_t{1} << job_.graph.edge_bits;
        for (std::uint32_t i = 0; i < count_; ++i) {
            control_.step();
            const auto& edge = records_[i];
            if (edge.id >= n || edge.u >= n || edge.v >= n || (i && edge.id == records_[i-1].id))
                throw Error(ErrorCode::driver, "GPU returned invalid/duplicate survivor IDs or endpoints");
            labels_[2ULL*i] = edge.u; labels_[2ULL*i+1] = edge.v + n;
        }
        std::sort(labels_.get(), labels_.get() + 2ULL*count_);
        const auto end = std::unique(labels_.get(), labels_.get() + 2ULL*count_);
        const auto nodes = static_cast<std::uint32_t>(end - labels_.get());
        std::fill_n(heads_.get(), 2ULL*count_, nil);
        for (std::uint32_t i = 0; i < count_; ++i) {
            control_.step();
            const auto& edge = records_[i];
            const auto u = static_cast<std::uint32_t>(std::lower_bound(labels_.get(), end, edge.u) - labels_.get());
            const auto v = static_cast<std::uint32_t>(std::lower_bound(labels_.get(), end, edge.v+n) - labels_.get());
            if (u >= nodes || v >= nodes) throw Error(ErrorCode::driver, "Endpoint compression failed");
            if (heads_[u] != nil && heads_[v] != nil) {
                path_[0] = edge.id;
                search(1, u, v);
            }
            links_[2ULL*i] = {heads_[u], v}; heads_[u] = 2*i;
            links_[2ULL*i+1] = {heads_[v], u}; heads_[v] = 2*i+1;
        }
    }
private:
    void search(unsigned length, std::uint32_t u, std::uint32_t destination) {
        control_.step();
        if (visited_[u]) return;
        if (u == destination) {
            if (length == solver::Graph::cycle_size) {
                solver::Candidate candidate{job_.identity, job_.nonce, path_};
                std::sort(candidate.edges.begin(), candidate.edges.end());
                if (solver::validate_candidate(job_, candidate) != c29s::Error::ok ||
                    (job_.graph.mainnet_parameters() && !c29s::verify(job_.pre_pow, job_.nonce, candidate.edges)))
                    throw Error(ErrorCode::driver, "Recovered GPU proof failed independent CPU verification");
                result_.candidates.push_back(candidate);
                if (result_.candidates.size() == limits_.max_solutions) throw Halt{solver::Status::solution_limit};
            }
            return;
        }
        if (length == solver::Graph::cycle_size) return;
        visited_[u] = 1;
        for (auto link = heads_[u]; link != nil; link = links_[link].next) {
            path_[length] = records_[link/2].id;
            search(length+1, links_[link].to, destination);
        }
        visited_[u] = 0;
    }
    Survivor* records_;
    std::uint32_t count_;
    const solver::Job& job_;
    const solver::Limits& limits_;
    solver::Result& result_;
    Control& control_;
    std::unique_ptr<std::uint32_t[]> labels_, heads_;
    std::unique_ptr<Link[]> links_;
    std::unique_ptr<std::uint8_t[]> visited_;
    c29s::Proof path_{};
};
#ifdef TST_HAS_OPENCL
struct HostEdge {
    std::uint32_t u,v;
    bool operator==(const HostEdge&) const = default;
};
static_assert(sizeof(HostEdge)==8);
constexpr std::uint64_t packed_pair(std::uint32_t u,std::uint32_t v) {
    return (static_cast<std::uint64_t>(u)<<32)|v;
}
struct PairCycle {
    std::array<std::uint64_t,solver::Graph::cycle_size> edges{};
};
// Phase 3E.2: exact endpoint-multigraph search. Records are canonicalized by
// endpoint pair, so discovery order is independent of GPU append order. The
// caller falls back to the eager ID path when more than max_solutions cycles
// survive, because that path owns the bounded candidate selection.
class EndpointCycles {
public:
    EndpointCycles(std::vector<HostEdge> pairs,const solver::Job& job,Control& control,unsigned limit)
        : records_(std::move(pairs)),job_(job),control_(control),limit_(limit) {
        labels_=std::make_unique<std::uint32_t[]>(2ULL*records_.size());
        heads_=std::make_unique<std::uint32_t[]>(2ULL*records_.size());
        links_=std::make_unique<Link[]>(2ULL*records_.size());
        visited_=std::make_unique<std::uint8_t[]>(2ULL*records_.size());
    }
    void run() {
        control_.check();
        const auto n=std::uint32_t{1}<<job_.graph.edge_bits;
        for(const auto& edge:records_)
            if(edge.u>=n || edge.v>=n)
                throw Error(ErrorCode::driver,"GPU returned an out-of-range survivor endpoint");
        std::sort(records_.begin(),records_.end(),[](const auto& a,const auto& b) {
            return a.u!=b.u ? a.u<b.u : a.v<b.v;
        });
        auto* labels=labels_.get();
        for(std::size_t i=0;i<records_.size();++i) {
            labels[2*i]=records_[i].u;
            labels[2*i+1]=records_[i].v+n;
        }
        std::sort(labels,labels+2*records_.size());
        auto* end=std::unique(labels,labels+2*records_.size());
        nodes_=static_cast<std::uint32_t>(end-labels);
        std::fill_n(heads_.get(),nodes_,nil);
        for(std::size_t i=0;i<records_.size();++i) {
            control_.step();
            const auto& edge=records_[i];
            const auto u=static_cast<std::uint32_t>(
                std::lower_bound(labels,end,edge.u)-labels);
            const auto v=static_cast<std::uint32_t>(
                std::lower_bound(labels,end,edge.v+n)-labels);
            if(u>=nodes_ || v>=nodes_ || u==v)
                throw Error(ErrorCode::driver,"Endpoint compression failed");
            if(heads_[u]!=nil && heads_[v]!=nil) {
                path_[0]=packed_pair(edge.u,edge.v);
                search(1,u,v);
                if(too_many_) return;
            }
            links_[2*i]=Link{heads_[u],v};heads_[u]=static_cast<std::uint32_t>(2*i);
            links_[2*i+1]=Link{heads_[v],u};heads_[v]=static_cast<std::uint32_t>(2*i+1);
        }
    }
    const std::vector<PairCycle>& cycles() const noexcept {return cycles_;}
    bool too_many() const noexcept {return too_many_;}
private:
    void search(unsigned length,std::uint32_t u,std::uint32_t destination) {
        control_.step();
        if(too_many_ || visited_[u]) return;
        if(u==destination) {
            if(length==solver::Graph::cycle_size) {
                if(cycles_.size()>=limit_) {too_many_=true;return;}
                cycles_.push_back(PairCycle{path_});
            }
            return;
        }
        if(length==solver::Graph::cycle_size) return;
        visited_[u]=1;
        for(auto link=heads_[u];link!=nil;link=links_[link].next) {
            path_[length]=packed_pair(records_[link/2].u,records_[link/2].v);
            search(length+1,links_[link].to,destination);
            if(too_many_) break;
        }
        visited_[u]=0;
    }
    std::vector<HostEdge> records_;
    const solver::Job& job_;
    Control& control_;
    unsigned limit_;
    std::unique_ptr<std::uint32_t[]> labels_,heads_;
    std::unique_ptr<Link[]> links_;
    std::unique_ptr<std::uint8_t[]> visited_;
    std::uint32_t nodes_=0;
    std::vector<PairCycle> cycles_;
    std::array<std::uint64_t,solver::Graph::cycle_size> path_{};
    bool too_many_=false;
};
void checked(cl_int rc,const char* op) {
    if(rc==CL_SUCCESS) return;
    throw Error(rc==CL_MEM_OBJECT_ALLOCATION_FAILURE || rc==CL_OUT_OF_RESOURCES || rc==CL_OUT_OF_HOST_MEMORY
                ? ErrorCode::memory_limit : ErrorCode::driver,op,rc);
}
struct Resources {
    Plan p;
    std::shared_ptr<CleanupStatus> cleanup=std::make_shared<CleanupStatus>();
    std::unique_ptr<Session> session;
    std::array<Buffer,4> a,b;
    std::array<Buffer,4> a_local,a_other,b_local,b_other;
    Buffer ca,cb,status,tail,table,records,targets;
    Buffer tail_scratch,tail_lists;
    cl_command_queue queue=nullptr;
    cl_program program=nullptr,tail_program=nullptr;
    cl_kernel generate=nullptr,trim=nullptr,gather=nullptr,hash=nullptr,recover=nullptr;
    cl_kernel compact_generate=nullptr,compact_trim=nullptr,compact_gather=nullptr;
    cl_kernel classify=nullptr,filter=nullptr,tail_reduce_kernel=nullptr;
    unsigned compute_units=0,pending=0,pending_bucket_groups=0,cached_count=0;
    bool queue_dirty=false;
    solver::Statistics* stats=nullptr;
    bool optimized=false,profiling=false;
    ExecutionProfile profile;
    struct Event {cl_event handle=nullptr;CommandKind kind=CommandKind::fill;std::uint64_t bytes=0;};
    std::array<Event,32> events{};unsigned event_count=0;
    cl_ulong first_start=0,last_end=0;
    // Snapshots live in idle device storage until one blocking paired read.
    std::array<std::array<unsigned,2>,2> snapshots{};
    const Buffer* snapshot_staging=nullptr;
    unsigned snapshot_count=0;
    void reset_snapshots() noexcept {snapshot_count=0;snapshot_staging=nullptr;}
    void track(cl_event event,CommandKind kind,std::uint64_t bytes=0) {
        if(!event) return;
        if(event_count==events.size()) {record(clReleaseEvent(event));throw Error(ErrorCode::driver,"profiling event bound exceeded");}
        events[event_count++]={event,kind,bytes};
    }
    void collect_events() {
        for(unsigned i=0;i<event_count;++i) {
            const auto& e=events[i];cl_ulong queued=0,submit=0,start=0,end=0;
            checked(clGetEventProfilingInfo(e.handle,CL_PROFILING_COMMAND_QUEUED,sizeof(queued),&queued,nullptr),"event queued");
            checked(clGetEventProfilingInfo(e.handle,CL_PROFILING_COMMAND_SUBMIT,sizeof(submit),&submit,nullptr),"event submit");
            checked(clGetEventProfilingInfo(e.handle,CL_PROFILING_COMMAND_START,sizeof(start),&start,nullptr),"event start");
            checked(clGetEventProfilingInfo(e.handle,CL_PROFILING_COMMAND_END,sizeof(end),&end,nullptr),"event end");
            if(queued>submit || submit>start || start>end || (last_end && start<last_end))
                throw Error(ErrorCode::driver,"nonmonotonic in-order OpenCL event timestamps");
            auto& c=profile.commands[static_cast<unsigned>(e.kind)];
            const double duration=static_cast<double>(end-start)*1e-9;
            ++c.commands;c.bytes+=e.bytes;c.idle_before_seconds+=last_end ? static_cast<double>(start-last_end)*1e-9 : 0;
            c.execution_seconds+=duration;c.maximum_seconds=std::max(c.maximum_seconds,duration);
            c.queued_to_submit_seconds+=static_cast<double>(submit-queued)*1e-9;
            c.submit_to_start_seconds+=static_cast<double>(start-submit)*1e-9;
            profile.device_execution_seconds+=duration;
            if(!first_start) first_start=start;
            last_end=end;
            record(clReleaseEvent(e.handle));events[i].handle=nullptr;
        }
        event_count=0;
        profile.device_span_seconds=static_cast<double>(last_end-first_start)*1e-9;
        profile.device_idle_gap_seconds=profile.device_span_seconds-profile.device_execution_seconds;
    }
    void record(cl_int rc) noexcept {
        if(rc!=CL_SUCCESS) {cleanup->failures.fetch_add(1);cleanup->last_native_error.store(rc);}
    }
    ~Resources() {close();}
    void close() noexcept {
        if(queue) record(clFinish(queue));
        reset_snapshots();
        for(unsigned i=0;i<event_count;++i) if(events[i].handle) record(clReleaseEvent(events[i].handle));
        event_count=0;
        if(tail_reduce_kernel) record(clReleaseKernel(tail_reduce_kernel));
        tail_reduce_kernel=nullptr;
        for(auto k:{generate,trim,gather,hash,recover,compact_generate,compact_trim,compact_gather,classify,filter})
            if(k) record(clReleaseKernel(k));
        generate=trim=gather=hash=recover=compact_generate=compact_trim=compact_gather=classify=filter=nullptr;
        if(tail_program) record(clReleaseProgram(tail_program));
        tail_program=nullptr;
        if(program) record(clReleaseProgram(program));
        program=nullptr;
        if(queue) record(clReleaseCommandQueue(queue));
        queue=nullptr;
        // Release buffers before context. Failures remain observable by caller.
        a={};b={};a_local={};a_other={};b_local={};b_other={};
        ca={};cb={};status={};tail={};table={};records={};targets={};tail_scratch={};tail_lists={};session.reset();
    }
    static cl_mem mem(const Buffer& b) {return reinterpret_cast<cl_mem>(b.address());}
    cl_mem plane(const std::array<Buffer,4>& buffers,unsigned i) {
        return mem(buffers[i<p.shards ? i : 0]);
    }
    const Buffer& snapshot_buffer() const noexcept {return p.compact ? b_other[0] : b[0];}
    void init(const Plan& next,const SolverOptions& opts,solver::Statistics& s,Control& control) {
        p=next;stats=&s;optimized=opts.batched;profiling=opts.profiling;
        auto driver=native_driver();
        std::vector<DeviceInfo> devices;
        {Timer t{s.context_seconds};devices=detect(*driver);}
        control.check();
        if(opts.pci_bus_id.empty()) throw Error(ErrorCode::invalid_device,"native execution requires --pci-bus identity");
        auto found=std::find_if(devices.begin(),devices.end(),[&](const auto& d) {return d.pci_bus_id==opts.pci_bus_id;});
        if(found==devices.end()) throw Error(ErrorCode::invalid_device,"PCI identity absent from AMD OpenCL devices");
        compute_units=static_cast<unsigned>(std::max(0,found->compute_units));
        if(found->name.find("Frontier")!=std::string::npos)
            throw Error(ErrorCode::invalid_device,"Frontier Edition execution is prohibited");
        if(found->max_work_group_size<256 || found->local_mem_bytes<5120)
            throw Error(ErrorCode::invalid_device,"solver requires workgroups of 256 and 5 KiB LDS");
        if(found->max_allocation_bytes && p.max_buffer_bytes>found->max_allocation_bytes)
            throw Error(ErrorCode::memory_limit,"endpoint plane exceeds CL_DEVICE_MAX_MEM_ALLOC_SIZE");
        {Timer t{s.context_seconds};
            session=std::make_unique<Session>(driver,found->ordinal,
                    AllocationPolicy{p.device_bytes,opts.reserve_bytes},std::stop_token{},cleanup);
        }
        control.check();
        auto context=reinterpret_cast<cl_context>(session->context());
        cl_device_id device{};
        checked(clGetContextInfo(context,CL_CONTEXT_DEVICES,sizeof(device),&device,nullptr),"OpenCL context identity");
        cl_int rc=0;
        {Timer t{s.initialization_seconds};
            const cl_queue_properties properties[]={CL_QUEUE_PROPERTIES,profiling ? static_cast<cl_queue_properties>(CL_QUEUE_PROFILING_ENABLE) : cl_queue_properties{0},0};
            queue=clCreateCommandQueueWithProperties(context,device,properties,&rc);checked(rc,"OpenCL queue");
            const char* source=tst_opencl_source;
            program=clCreateProgramWithSource(context,1,&source,nullptr,&rc);checked(rc,"OpenCL program");
            std::string build_options="-cl-std=CL1.2";
#ifdef TST_OPENCL_COMPILER_INCLUDE_DIR
            build_options+=" -I\"" TST_OPENCL_COMPILER_INCLUDE_DIR "\"";
#endif
            if(opts.shard_indexing) build_options+=" -DTST_SHARD_INDEXING=1";
            rc=clBuildProgram(program,1,&device,build_options.c_str(),nullptr,nullptr);
            if(rc!=CL_SUCCESS) {
                std::size_t bytes=0;clGetProgramBuildInfo(program,device,CL_PROGRAM_BUILD_LOG,0,nullptr,&bytes);
                std::string log(bytes,'\0');clGetProgramBuildInfo(program,device,CL_PROGRAM_BUILD_LOG,bytes,log.data(),nullptr);
                throw Error(ErrorCode::driver,"OpenCL kernel build: "+log,rc);
            }
            const char* names[]={"generate","trim","gather","build_hash","recover",
                                 "compact_generate","compact_trim","compact_gather",
                                 "trim_classify","trim_filter"};
            cl_kernel* kernels[]={&generate,&trim,&gather,&hash,&recover,
                                  &compact_generate,&compact_trim,&compact_gather,
                                  &classify,&filter};
            for(unsigned i=0;i<10;++i) {*kernels[i]=clCreateKernel(program,names[i],&rc);checked(rc,"OpenCL kernel");}
            if(opts.active_tail) {
                const char* tail_source=tst_opencl_source;
                tail_program=clCreateProgramWithSource(context,1,&tail_source,nullptr,&rc);checked(rc,"OpenCL tail program");
                std::string tail_options="-cl-std=CL2.0";
#ifdef TST_OPENCL_COMPILER_INCLUDE_DIR
                tail_options+=" -I\"" TST_OPENCL_COMPILER_INCLUDE_DIR "\"";
#endif
                if(opts.shard_indexing) tail_options+=" -DTST_SHARD_INDEXING=1";
                rc=clBuildProgram(tail_program,1,&device,tail_options.c_str(),nullptr,nullptr);
                if(rc!=CL_SUCCESS) {
                    std::size_t bytes=0;clGetProgramBuildInfo(tail_program,device,CL_PROGRAM_BUILD_LOG,0,nullptr,&bytes);
                    std::string log(bytes,'\0');clGetProgramBuildInfo(tail_program,device,CL_PROGRAM_BUILD_LOG,bytes,log.data(),nullptr);
                    throw Error(ErrorCode::driver,"OpenCL 2.0 tail kernel build: "+log,rc);
                }
                tail_reduce_kernel=clCreateKernel(tail_program,"tail_reduce",&rc);checked(rc,"OpenCL tail kernel");
            }
        }
        control.check();
        {Timer t{s.allocation_seconds};
            for(unsigned i=0;i<p.shards;++i) {
                if(p.compact) {
                    a_local[i]=session->allocate(2ULL*p.shard_buckets*p.capacity_a);
                    a_other[i]=session->allocate(4ULL*p.shard_buckets*p.capacity_a);
                    b_local[i]=session->allocate(2ULL*p.shard_buckets*p.capacity_b);
                    b_other[i]=session->allocate(4ULL*p.shard_buckets*p.capacity_b);
                } else {
                    a[i]=session->allocate(p.a_bytes/p.shards);
                    b[i]=session->allocate(p.b_bytes/p.shards);
                }
            }
            ca=session->allocate(4ULL*p.buckets);cb=session->allocate(4ULL*p.buckets);
            status=session->allocate(8);tail=session->allocate(8ULL*p.capacity);
            table=session->allocate(4ULL*p.slots);records=session->allocate(12ULL*p.capacity);
            if(p.target_bytes) targets=session->allocate(p.target_bytes);
            if(opts.active_tail) {
                tail_scratch=session->allocate(sizeof(cl_uint)*kTailWords);
                tail_lists=session->allocate(8ULL*p.buckets);
            }
        }
        control.check();
    }
    template<class... Args> void args(cl_kernel k,const Args&... values) {
        Timer timer{profile.host_argument_seconds};
        cl_uint index=0; (checked(clSetKernelArg(k,index++,sizeof(values),&values),"OpenCL kernel argument"),...);
    }
    void fill(const Buffer& b,unsigned value,std::uint64_t bytes=0,std::size_t offset=0) {
        Timer timer{profile.host_enqueue_seconds};cl_event event=nullptr;
        checked(clEnqueueFillBuffer(queue,mem(b),&value,4,offset,bytes ? static_cast<std::size_t>(bytes):
                    static_cast<std::size_t>(b.size()),0,nullptr,profiling ? &event : nullptr),"OpenCL fill");
        ++profile.fill_commands;queue_dirty=true;track(event,CommandKind::fill,bytes ? bytes : b.size());
    }
    void sync() {
        if(optimized && !queue_dirty) return;
        auto start=Clock::now();
        checked(clFinish(queue),"OpenCL finish");++stats->synchronizations;++profile.finish_calls;pending=pending_bucket_groups=0;queue_dirty=false;
        const auto duration=std::chrono::duration<double>(Clock::now()-start).count();
        stats->synchronization_seconds+=duration;profile.host_wait_seconds+=duration;
        profile.maximum_batch_wait_seconds=std::max(profile.maximum_batch_wait_seconds,duration);
        collect_events();reset_snapshots();
    }
    void read(const Buffer& buffer,void* dst,std::size_t bytes,bool status_transfer=false) {
        auto start=Clock::now();cl_event event=nullptr;
        checked(clEnqueueReadBuffer(queue,mem(buffer),CL_TRUE,0,bytes,dst,0,nullptr,profiling ? &event : nullptr),"OpenCL read");
        const auto duration=std::chrono::duration<double>(Clock::now()-start).count();
        stats->transfer_seconds+=duration;++stats->transfers;++profile.blocking_reads;profile.read_bytes+=bytes;
        if(status_transfer || mem(buffer)==mem(status)) {++profile.status_reads;profile.status_read_bytes+=bytes;profile.status_read_host_seconds+=duration;}
        else profile.survivor_read_host_seconds+=duration;
        profile.host_wait_seconds+=duration;
        profile.maximum_batch_wait_seconds=std::max(profile.maximum_batch_wait_seconds,duration);
        queue_dirty=false;
        if(optimized) {pending=pending_bucket_groups=0;++stats->synchronizations;}
        track(event,CommandKind::read,bytes);collect_events();
    }
    void write(const Buffer& buffer,const void* src,std::size_t bytes) {
        auto start=Clock::now();cl_event event=nullptr;
        checked(clEnqueueWriteBuffer(queue,mem(buffer),CL_TRUE,0,bytes,src,0,nullptr,profiling ? &event : nullptr),"OpenCL write");
        const auto duration=std::chrono::duration<double>(Clock::now()-start).count();
        stats->transfer_seconds+=duration;++stats->transfers;++profile.write_calls;profile.write_bytes+=bytes;
        profile.host_wait_seconds+=duration;
        profile.maximum_batch_wait_seconds=std::max(profile.maximum_batch_wait_seconds,duration);
        queue_dirty=false;
        if(optimized) {pending=pending_bucket_groups=0;++stats->synchronizations;}
        track(event,CommandKind::write,bytes);collect_events();
    }
    void snapshot_status(const Buffer& staging) {
        if(snapshot_count==snapshots.size() || staging.size()<16 ||
           (snapshot_staging && snapshot_staging!=&staging))
            throw Error(ErrorCode::driver,"status staging bound/identity exceeded");
        Timer timer{profile.host_enqueue_seconds};cl_event event=nullptr;
        // The in-order copy captures status before a following pass resets its
        // removed count. No host storage is borrowed by an asynchronous command.
        checked(clEnqueueCopyBuffer(queue,mem(status),mem(staging),0,8*snapshot_count,8,
                    0,nullptr,profiling ? &event : nullptr),"OpenCL status snapshot copy");
        snapshot_staging=&staging;++snapshot_count;++profile.status_copies;
        queue_dirty=true;track(event,CommandKind::status_copy,8);
    }
    unsigned complete_snapshots() {
        if(!snapshot_count) throw Error(ErrorCode::driver,"no pending status snapshot");
        const auto count=snapshot_count;
        read(*snapshot_staging,snapshots.data(),8*count,true);++profile.pipeline_waits;
        reset_snapshots();
        for(unsigned i=0;i<count;++i) if(snapshots[i][0])
            throw Error(ErrorCode::overflow,"OpenCL pipelined bucket, survivor or hash overflow; graph discarded");
        cached_count=snapshots[count-1][1];return count;
    }
    unsigned check() {
        // A blocking in-order read already completes every earlier command. The
        // control deliberately retains its original finish/read pair.
        if(optimized && !queue_dirty) return cached_count;
        if(!optimized) sync();
        unsigned values[2]{};read(status,values,sizeof(values));
        cached_count=values[1];
        if(values[0]) throw Error(ErrorCode::overflow,"OpenCL bucket, survivor or hash overflow; graph discarded");
        return values[1];
    }
    void launch(cl_kernel k,std::size_t items,CommandKind kind) {
        Timer timer{profile.host_enqueue_seconds};cl_event event=nullptr;
        std::size_t local=256,global=((items+local-1)/local)*local;
        checked(clEnqueueNDRangeKernel(queue,k,1,nullptr,&global,&local,0,nullptr,profiling ? &event : nullptr),"OpenCL dispatch");
        ++pending;++profile.kernel_dispatches;queue_dirty=true;
        if(kind==CommandKind::trimming || kind==CommandKind::gather || kind==CommandKind::trim_filter)
            pending_bucket_groups+=static_cast<unsigned>(items/256);
        track(event,kind);
    }
    void batch(Control& control) {
        // Eight original 1024-bucket dispatches become one 8192-bucket dispatch.
        // Generation/recovery keep their existing eight-chunk bound.
        if(pending>=8 || (optimized && pending_bucket_groups>=8192)) {check();control.check();}
    }
    void generated(cl_kernel kernel,const c29s::Keys& keys,unsigned begin,unsigned count,bool recovery) {
        unsigned mask=p.edges-1;
        if(recovery) args(kernel,keys[0],keys[1],keys[2],keys[3],mask,begin,count,
                         mem(tail),mem(table),p.slots,mem(records),p.capacity,mem(status));
        else if(p.compact) args(compact_generate,keys[0],keys[1],keys[2],keys[3],mask,begin,count,
                  plane(a_local,0),plane(a_local,1),plane(a_local,2),plane(a_local,3),
                  plane(a_other,0),plane(a_other,1),plane(a_other,2),plane(a_other,3),
                  mem(ca),p.capacity_a,p.bits,p.shard_buckets,mem(status));
        else args(kernel,keys[0],keys[1],keys[2],keys[3],mask,begin,count,
                  plane(a,0),plane(a,1),plane(a,2),plane(a,3),mem(ca),p.capacity_a,p.bits,p.shard_buckets,mem(status));
        launch(p.compact && !recovery ? compact_generate : kernel,count/64,
               recovery ? CommandKind::recovery : CommandKind::generation);
    }
    // Scan every generated edge once and retain only exact matches for the
    // small candidate endpoint-pair set. Returns all matches, including
    // multiplicity; the caller decides whether that is unambiguous.
    std::vector<Survivor> targeted_recovery(const c29s::Keys& keys,
                const std::vector<std::uint64_t>& target_keys,unsigned hash_chunk,Control& control) {
        std::vector<HostEdge> pairs;
        pairs.reserve(target_keys.size());
        for(const auto key:target_keys)
            pairs.push_back(HostEdge{static_cast<std::uint32_t>(key>>32),static_cast<std::uint32_t>(key)});
        write(targets,pairs.data(),pairs.size()*sizeof(HostEdge));
        fill(table,0xffffffffu);fill(status,0,4,4);
        args(hash,mem(targets),static_cast<unsigned>(pairs.size()),mem(table),p.slots,mem(status));
        launch(hash,pairs.size(),CommandKind::hash);
        check();control.check();
        fill(status,0,4,4);
        const unsigned mask=p.edges-1;
        for(unsigned first=0;first<p.edges;first+=hash_chunk) {
            const unsigned count=std::min(hash_chunk,p.edges-first);
            control.perform(count,[&]{
                args(recover,keys[0],keys[1],keys[2],keys[3],mask,first,count,
                     mem(targets),mem(table),p.slots,mem(records),p.capacity,mem(status));
                launch(recover,count/64,CommandKind::recovery);
                batch(control);
            });
        }
        const unsigned recovered=check();control.check();
        // More matches than targets proves ambiguity/incompleteness without
        // needing to materialize a potentially large host array.
        if(recovered>target_keys.size()) return {};
        std::vector<Survivor> out(recovered);
        if(recovered) read(records,out.data(),12ULL*recovered);
        return out;
    }
    struct Execution {
        std::unique_ptr<Survivor[]> records;
        bool finalized=false;
    };
    Execution execute(const solver::Job& job,const SolverOptions& opts,unsigned max_solutions,
                Control& control,solver::Result& result) {
        auto& s=result.statistics;stats=&s;
        profile={};profile.event_profiling=profiling;first_start=last_end=0;
        s.device_payload_bytes=p.device_bytes;s.host_payload_bytes=p.host_bytes;
        s.workspace_peak_bytes=p.device_bytes+p.host_bytes;
        const auto keys=c29s::derive_keys(job.pre_pow,job.nonce);
        unsigned live=p.edges;
        // Each hash dispatch covers the accepted eight-chunk window. Pipeline
        // execution may queue two guarded dispatches before its host checkpoint.
        const unsigned hash_chunk=opts.chunk_edges*(opts.hash_batch ? 8u : 1u);
        const unsigned bucket_chunk=optimized ? 8192u : 1024u;
        fill(ca,0);fill(cb,0);fill(status,0);
        {Timer t{s.generation_seconds};
            for(unsigned first=0;first<p.edges;first+=hash_chunk) {
                unsigned count=std::min(hash_chunk,p.edges-first);
                control.perform(count,[&] {
                    generated(generate,keys,first,count,false);
                    if(opts.pipeline) {
                        snapshot_status(snapshot_buffer());
                        if(snapshot_count==2 || first+count==p.edges) complete_snapshots();
                    } else if(opts.hash_batch) {check();control.check();} else batch(control);
                });
                s.edges_generated+=count;
            }
            check();control.check();
        }
        auto* src=&a;auto* dst=&b;
        auto* src_local=&a_local;auto* src_other=&a_other;
        auto* dst_local=&b_local;auto* dst_other=&b_other;
        auto* counts=&ca;auto* out_counts=&cb;
        unsigned in_cap=p.capacity_a,out_cap=p.capacity_b,side=0,stable=0;
        const unsigned pass_limit=opts.prototype_passes ? opts.prototype_passes : 2*opts.trim_rounds;
        {Timer t{s.trimming_seconds};
            Clock::time_point pair_start;double pair_kernel_start=0;
            for(unsigned pass=0;pass<pass_limit;++pass) {
                const auto pass_start=Clock::now();
                const auto kernel_start=profile.commands[static_cast<unsigned>(CommandKind::trimming)].execution_seconds;
                if(opts.active_tail && pass==8) {
                    // One persistent OpenCL 2.0 launch runs every remaining pass.
                    // Passes 0..7 are the accepted control; device-wide barriers
                    // replace the per-pass fills, dispatches and checkpoints.
                    const unsigned late=opts.diagnostic_late_bucket_capacity;
                    unsigned groups=p.buckets<32 ? 1u : std::min({448u,std::max(1u,8u*compute_units),p.buckets});
                    const unsigned max_passes=static_cast<unsigned>(
                        std::min<std::uint64_t>(pass_limit-pass,control.remaining()/p.buckets));
                    unsigned words[kTailWords]{};unsigned flags=0,done=0;
                    control.perform(p.buckets,[&]{
                        fill(*out_counts,0);
                        for(unsigned attempt=0;attempt<3;++attempt) {
                            control.check();fill(tail_scratch,0);
                            args(tail_reduce_kernel,
                                 plane(*src,0),plane(*src,1),plane(*src,2),plane(*src,3),
                                 plane(*dst,0),plane(*dst,1),plane(*dst,2),plane(*dst,3),
                                 mem(*counts),mem(*out_counts),mem(tail_scratch),mem(tail_lists),
                                 p.capacity_a,p.capacity_b,late,p.bits,pass,pass+max_passes,
                                 p.shard_buckets,p.buckets,live,stable);
                            launch(tail_reduce_kernel,256ULL*groups,CommandKind::trimming);
                            if(opts.trim_dispatch_observer) opts.trim_dispatch_observer(pass);
                            read(tail_scratch,words,(kTailRemoved+max_passes)*sizeof(words[0]),true);
                            flags=words[0];done=words[1];
                            if(flags!=kTailEntryTimeout || attempt==2 || groups==1) break;
                            groups=std::max(1u,groups/2u);
                        }
                    });
                    control.check();
                    if(flags) {
                        if(flags&kTailOverflow) throw Error(ErrorCode::overflow,"OpenCL bucket, survivor or hash overflow; graph discarded");
                        if(flags&(kTailTimeout|kTailEntryTimeout)) throw Error(ErrorCode::driver,"OpenCL active tail device barrier timed out");
                        throw Error(ErrorCode::driver,"OpenCL active tail population mismatch");
                    }
                    if(!done || done>max_passes) throw Error(ErrorCode::driver,"OpenCL invalid active tail pass count");
                    for(unsigned i=0;i<done;++i) {
                        const unsigned removed=words[kTailRemoved+i];
                        if(removed>live) throw Error(ErrorCode::driver,"OpenCL active tail removed population mismatch");
                        live-=removed;stable=removed ? 0 : stable+1;++s.trim_passes;
                    }
                    if(done>1) control.perform(std::uint64_t{done-1u}*p.buckets,[]{});
                    if(live && stable<2 && pass+done<pass_limit) {
                        if(done==max_passes) throw Halt{solver::Status::work_limit};
                        throw Error(ErrorCode::driver,"OpenCL active tail stopped early");
                    }
                    if(profiling) profile.trim_passes.push_back({pass+done-1,live,
                        std::chrono::duration<double>(Clock::now()-pass_start).count(),
                        profile.commands[static_cast<unsigned>(CommandKind::trimming)].execution_seconds-kernel_start,done});
                    if(late) out_cap=std::min(out_cap,late);
                    if(done&1u) {
                        std::swap(src,dst);std::swap(counts,out_counts);std::swap(in_cap,out_cap);side^=1u;
                    }
                    break;
                }
                const bool deferred=!opts.prototype_passes && opts.pipeline && pass>=8 && tail.size()>=16;
                if(deferred && !snapshot_count) {pair_start=pass_start;pair_kernel_start=kernel_start;}
                if(pass==8 && opts.diagnostic_late_bucket_capacity)
                    out_cap=std::min(out_cap,opts.diagnostic_late_bucket_capacity);
                control.check();fill(*out_counts,0);fill(status,0,4,4);
                const bool split=opts.trim_split_diagnostic && pass<8;
                // A full pass contains at most 32768 buckets. Pipeline keeps
                // the first eight passes single and pairs later checked passes.
                const unsigned trim_chunk=opts.kernel_efficiency ? p.buckets :
                    split ? std::min(512u,p.slots/1024) : bucket_chunk;
                if(!trim_chunk) throw Error(ErrorCode::invalid_request,"diagnostic scratch too small");
                for(unsigned first=0;first<p.buckets;first+=trim_chunk) {
                    unsigned groups=std::min(trim_chunk,p.buckets-first);
                    control.perform(groups,[&]{
                        if(split) {
                            args(classify,plane(*src,0),plane(*src,1),plane(*src,2),plane(*src,3),
                                mem(*counts),in_cap,p.bits,first,p.shard_buckets,side,mem(table),mem(status));
                            launch(classify,256ULL*groups,CommandKind::trim_classify);
                            args(filter,plane(*src,0),plane(*src,1),plane(*src,2),plane(*src,3),
                                plane(*dst,0),plane(*dst,1),plane(*dst,2),plane(*dst,3),
                                mem(*counts),mem(*out_counts),in_cap,out_cap,p.bits,side,first,p.shard_buckets,mem(table),mem(status));
                            launch(filter,256ULL*groups,CommandKind::trim_filter);batch(control);
                        } else if(p.compact) {
                            args(compact_trim,
                                 plane(*src_local,0),plane(*src_local,1),plane(*src_local,2),plane(*src_local,3),
                                 plane(*src_other,0),plane(*src_other,1),plane(*src_other,2),plane(*src_other,3),
                                 plane(*dst_local,0),plane(*dst_local,1),plane(*dst_local,2),plane(*dst_local,3),
                                 plane(*dst_other,0),plane(*dst_other,1),plane(*dst_other,2),plane(*dst_other,3),
                                 mem(*counts),mem(*out_counts),in_cap,out_cap,p.bits,side,first,p.shard_buckets,mem(status));
                            launch(compact_trim,256ULL*groups,CommandKind::trimming);
                            if(deferred) snapshot_status(tail);
                            if(first==0 && opts.trim_dispatch_observer) opts.trim_dispatch_observer(pass);
                            if(!deferred) batch(control);
                        } else {
                            args(trim,plane(*src,0),plane(*src,1),plane(*src,2),plane(*src,3),
                                 plane(*dst,0),plane(*dst,1),plane(*dst,2),plane(*dst,3),
                                 mem(*counts),mem(*out_counts),in_cap,out_cap,p.bits,side,first,p.shard_buckets,mem(status));
                            launch(trim,256ULL*groups,CommandKind::trimming);
                            if(deferred) snapshot_status(tail);
                            if(first==0 && opts.trim_dispatch_observer) opts.trim_dispatch_observer(pass);
                            if(!deferred) batch(control);
                        }
                    });
                }
                if(deferred) {
                    // The next pass depends only on these in-order GPU buffers,
                    // not on CPU population/stability bookkeeping.
                    std::swap(src,dst);std::swap(counts,out_counts);std::swap(in_cap,out_cap);side^=1;
                    std::swap(src_local,dst_local);std::swap(src_other,dst_other);
                    if(snapshot_count<2 && pass+1<pass_limit) continue;
                    const auto completed=complete_snapshots();control.check();
                    // Consume every executed pass in order, even if an earlier
                    // snapshot reaches zero/stability. The queued pass is safe
                    // and must be reflected in the selected buffers/population.
                    for(unsigned i=0;i<completed;++i) {
                        const auto removed=snapshots[i][1];
                        if(removed>live) throw Error(ErrorCode::driver,"OpenCL async removed population mismatch");
                        live-=removed;stable=removed ? 0 : stable+1;++s.trim_passes;
                    }
                    if(profiling) profile.trim_passes.push_back({pass,live,
                        std::chrono::duration<double>(Clock::now()-pair_start).count(),
                        profile.commands[static_cast<unsigned>(CommandKind::trimming)].execution_seconds-pair_kernel_start,completed});
                } else {
                    unsigned removed=check();control.check();
                    if(removed>live) throw Error(ErrorCode::driver,"OpenCL removed population mismatch");
                    live-=removed;stable=removed ? 0 : stable+1;
                    std::swap(src,dst);std::swap(counts,out_counts);std::swap(in_cap,out_cap);side^=1;
                    std::swap(src_local,dst_local);std::swap(src_other,dst_other);++s.trim_passes;
                    if(profiling) profile.trim_passes.push_back({pass,live,
                        std::chrono::duration<double>(Clock::now()-pass_start).count(),
                        profile.commands[static_cast<unsigned>(CommandKind::trimming)].execution_seconds-kernel_start});
                }
                if((!opts.prototype_passes && stable>=2) || !live) break;
            }
        }
        s.survivors=live;
        Execution execution;
        if(opts.prototype_passes && !opts.survivor_observer) {
            // Timing-only prototype: do not materialize a tail that is larger
            // than the survivor capacity by design.
            execution.finalized=true;
            return execution;
        }
        if(live>p.capacity) throw Error(ErrorCode::overflow,"OpenCL survivor capacity exceeded; graph discarded");
        bool attempted_deferred=false;
        bool run_eager=true;
        fill(status,0,4,4);
        if(live) {
            {Timer t{s.recovery_seconds};
                for(unsigned first=0;first<p.buckets;first+=bucket_chunk) {
                    control.perform(std::min(bucket_chunk,p.buckets-first),[&]{
                        if(p.compact) {
                            args(compact_gather,
                                 plane(*src_local,0),plane(*src_local,1),plane(*src_local,2),plane(*src_local,3),
                                 plane(*src_other,0),plane(*src_other,1),plane(*src_other,2),plane(*src_other,3),
                                 mem(*counts),in_cap,first,mem(tail),p.capacity,p.bits,side,p.shard_buckets,mem(status));
                            launch(compact_gather,256ULL*std::min(bucket_chunk,p.buckets-first),CommandKind::gather);
                        } else {
                            args(gather,plane(*src,0),plane(*src,1),plane(*src,2),plane(*src,3),
                                 mem(*counts),in_cap,first,mem(tail),p.capacity,p.shard_buckets,mem(status));
                            launch(gather,256ULL*std::min(bucket_chunk,p.buckets-first),CommandKind::gather);
                        }
                        batch(control);
                    });
                }
                if(check()!=live) throw Error(ErrorCode::driver,"OpenCL tail population mismatch");
                control.check();
            }
            if(opts.prototype_passes) {
                // Bounded prototype: stop after the requested trim passes and
                // expose the exact gathered endpoint multiset when requested.
                if(opts.survivor_observer) {
                    std::vector<HostEdge> pairs(live);
                    {Timer t{s.recovery_seconds};read(tail,pairs.data(),8ULL*live);}
                    execution.records=std::make_unique<Survivor[]>(live);
                    for(std::size_t i=0;i<pairs.size();++i)
                        execution.records[i]={pairs[i].u,pairs[i].v,static_cast<std::uint32_t>(i)};
                }
                execution.finalized=true;
                return execution;
            }
            if(opts.deferred_recovery) {
                attempted_deferred=true;
                s.deferred_search_graphs=1;
                std::vector<HostEdge> survivor_pairs(live);
                {Timer t{s.recovery_seconds};read(tail,survivor_pairs.data(),8ULL*live);}
                std::unique_ptr<EndpointCycles> search;
                {Timer cpu{s.cpu_recovery_seconds};
                    search=std::make_unique<EndpointCycles>(std::move(survivor_pairs),job,control,max_solutions);
                    search->run();
                }
                if(search->too_many()) {
                    s.endpoint_cycles_found=max_solutions+1;
                    ++s.targeted_recovery_fallbacks;
                } else if(search->cycles().empty()) {
                    s.endpoint_cycles_found=0;
                    execution.finalized=true;run_eager=false;
                } else {
                    s.endpoint_cycles_found=search->cycles().size();
                    std::vector<std::uint64_t> target_keys;
                    std::unordered_map<std::uint64_t,std::size_t> target_index;
                    bool ambiguous=false;
                    {Timer cpu{s.cpu_recovery_seconds};
                        for(const auto& cycle:search->cycles()) {
                            auto ordered=cycle.edges;
                            std::sort(ordered.begin(),ordered.end());
                            if(std::adjacent_find(ordered.begin(),ordered.end())!=ordered.end())
                                ambiguous=true;
                            for(const auto key:cycle.edges) {
                                if(target_index.emplace(key,target_keys.size()).second)
                                    target_keys.push_back(key);
                            }
                        }
                    }
                    if(opts.diagnostic_deferred_duplicate_target && !target_keys.empty() &&
                       target_keys.size()<p.target_capacity)
                        target_keys.push_back(target_keys.front());
                    if(ambiguous || target_keys.size()>p.target_capacity) {
                        ++s.targeted_recovery_fallbacks;
                    } else {
                        std::vector<Survivor> recovered;
                        {Timer t{s.recovery_seconds};
                            recovered=targeted_recovery(keys,target_keys,hash_chunk,control);
                        }
                        ++s.targeted_recovery_graphs;
                        std::vector<unsigned> counts(target_keys.size(),0);
                        std::unordered_map<std::uint64_t,std::uint32_t> ids;
                        std::vector<solver::Candidate> built;
                        bool mapped=true;
                        {Timer cpu{s.cpu_recovery_seconds};
                            for(const auto& record:recovered) {
                                const auto key=packed_pair(record.u,record.v);
                                const auto found=target_index.find(key);
                                if(found==target_index.end() || ++counts[found->second]!=1 || ids.contains(key)) {
                                    mapped=false;break;
                                }
                                ids.emplace(key,record.id);
                            }
                            if(mapped)
                                for(const auto count:counts) if(count!=1) {mapped=false;break;}
                            if(mapped) {
                                for(const auto& cycle:search->cycles()) {
                                    solver::Candidate candidate{job.identity,job.nonce,{}};
                                    for(unsigned j=0;j<solver::Graph::cycle_size;++j)
                                        candidate.edges[j]=ids.at(cycle.edges[j]);
                                    std::sort(candidate.edges.begin(),candidate.edges.end());
                                    if(std::adjacent_find(candidate.edges.begin(),candidate.edges.end())!=candidate.edges.end() ||
                                       solver::validate_candidate(job,candidate)!=c29s::Error::ok ||
                                       (job.graph.mainnet_parameters() &&
                                        !c29s::verify(job.pre_pow,job.nonce,candidate.edges))) {
                                        mapped=false;break;
                                    }
                                    built.push_back(candidate);
                                }
                            }
                        }
                        if(mapped) {
                            for(auto& candidate:built) result.candidates.push_back(std::move(candidate));
                            execution.finalized=true;run_eager=false;
                            if(result.candidates.size()>=max_solutions)
                                throw Halt{solver::Status::solution_limit};
                        } else ++s.targeted_recovery_fallbacks;
                    }
                }
                control.check();
            }
            if(run_eager) {
                execution.records=std::make_unique<Survivor[]>(live);
                if(attempted_deferred) fill(status,0);
                {Timer t{s.recovery_seconds};
                    fill(table,0xffffffffu);
                    args(hash,mem(tail),live,mem(table),p.slots,mem(status));launch(hash,live,CommandKind::hash);
                    check();control.check();fill(status,0,4,4);
                    for(unsigned first=0;first<p.edges;first+=hash_chunk) {
                        unsigned count=std::min(hash_chunk,p.edges-first);
                        control.perform(count,[&] {
                            generated(recover,keys,first,count,true);
                            if(opts.pipeline) {
                                snapshot_status(snapshot_buffer());
                                if(snapshot_count==2 || first+count==p.edges) complete_snapshots();
                            } else if(opts.hash_batch) {check();control.check();} else batch(control);
                        });
                    }
                    if(check()!=live) throw Error(ErrorCode::driver,"OpenCL recovered population mismatch");
                    control.check();read(records,execution.records.get(),12ULL*live);
                }
            }
        } else {
            {Timer t{s.recovery_seconds};check();control.check();}
            if(opts.deferred_recovery || opts.prototype_passes) execution.finalized=true;
        }
        return execution;
    }
};
#else
struct Resources {};
#endif
} // namespace
struct OpenClSolver::Configuration {
    SolverOptions options;
    mutable std::mutex mutex;
    mutable std::unique_ptr<Resources> resources;
};
bool kernels_built() noexcept {
#ifdef TST_HAS_OPENCL
    return true;
#else
    return false;
#endif
}
OpenClSolver::OpenClSolver():OpenClSolver(SolverOptions{}) {}
OpenClSolver::OpenClSolver(const SolverOptions& options) {
    plan({}, {}, options); // options validated without loading/initializing a driver
    auto config=std::make_shared<Configuration>();config->options=options;
    configuration_=std::move(config);
}
OpenClSolver::~OpenClSolver()=default;
double OpenClSolver::release_resources() const {
    auto start=Clock::now();std::lock_guard lock(configuration_->mutex);
#ifdef TST_HAS_OPENCL
    if(auto& r=configuration_->resources;r) {
        auto cleanup=r->cleanup;r.reset();
        if(cleanup->failures.load()) throw Error(ErrorCode::driver,"OpenCL cleanup failed",cleanup->last_native_error.load());
    }
#endif
    return std::chrono::duration<double>(Clock::now()-start).count();
}
std::uint64_t OpenClSolver::memory_required(solver::Graph graph,const solver::Limits& limits) const {
    auto p=plan(graph,limits,configuration_->options);return p.device_bytes+p.host_bytes;
}
std::uint64_t OpenClSolver::device_memory_required(solver::Graph graph,const solver::Limits& limits) const {
    auto p=plan(graph,limits,configuration_->options);return p.device_bytes;
}
solver::Result OpenClSolver::solve(const solver::Job& job,const solver::Limits& limits,std::stop_token stop) const {
    const auto p=plan(job.graph,limits,configuration_->options);
    if(job.pre_pow.size()>c29s::max_pre_pow_bytes) throw std::invalid_argument("pre_pow exceeds verifier bound");
    solver::Result result;Timer elapsed{result.statistics.elapsed_seconds};
    if(stop.stop_requested()) {result.status=solver::Status::cancelled;return result;}
    if(p.device_bytes+p.host_bytes>limits.memory_bytes) {result.status=solver::Status::memory_limit;return result;}
#ifndef TST_HAS_OPENCL
    throw Error(ErrorCode::not_built,"OpenCL kernels not built; configure TST_ENABLE_OPENCL=ON");
#else
    std::unique_lock lock(configuration_->mutex,std::try_to_lock);
    if(!lock) throw Error(ErrorCode::invalid_request,"one solve at a time per OpenCL solver");
    Control control(limits,stop,result);
    auto& r=configuration_->resources;
    try {
        control.check();
        if(r && (r->p.edges!=p.edges || r->p.capacity!=p.capacity ||
                 r->p.target_capacity!=p.target_capacity || r->p.compact!=p.compact)) {
            auto cleanup=r->cleanup;r.reset();
            if(cleanup->failures.load()) throw Error(ErrorCode::driver,"OpenCL previous cleanup failed");
        }
        if(!r) {
            auto next=std::make_unique<Resources>();
            next->init(p,configuration_->options,result.statistics,control);
            r=std::move(next);
        } else {r->p=p;result.statistics.resources_reused=true;}
        result.candidates.reserve(limits.max_solutions);
        result.statistics.graphs_started=1;
        auto execution=r->execute(job,configuration_->options,limits.max_solutions,control,result);
        if(!execution.finalized) {
            {Timer t{result.statistics.cpu_recovery_seconds};
                Recovery recovery(execution.records.get(),static_cast<unsigned>(result.statistics.survivors),job,limits,result,control);
                // Records are independently range-checked and proofs rehashed on CPU.
                recovery.run();
            }
            if(configuration_->options.survivor_observer) {
                control.check();configuration_->options.survivor_observer({execution.records.get(),static_cast<std::size_t>(result.statistics.survivors)});
            }
        } else if(execution.records && configuration_->options.prototype_passes &&
                  configuration_->options.survivor_observer) {
            control.check();configuration_->options.survivor_observer(
                {execution.records.get(),static_cast<std::size_t>(result.statistics.survivors)});
        }
        control.check();result.statistics.graphs_completed=1;
    } catch(const Halt& halt) {result.status=halt.status;}
      catch(const std::bad_alloc&) {result.status=solver::Status::memory_limit;}
      catch(...) {
        // Drain before destroying any kernel/buffer, including failed enqueue paths.
        auto cleanup=r ? r->cleanup : nullptr;r.reset();
        if(cleanup && cleanup->failures.load()) throw Error(ErrorCode::driver,"OpenCL cleanup failed after solver error",cleanup->last_native_error.load());
        throw;
    }
    // A partial/cancelled graph never leaves deferred work for the next graph.
    if(r) {
        r->sync();
        if(configuration_->options.profile_observer) configuration_->options.profile_observer(r->profile);
        r->stats=nullptr;
        if(!configuration_->options.reuse_resources) {
            Timer t{result.statistics.teardown_seconds};auto cleanup=r->cleanup;r.reset();
            if(cleanup->failures.load()) throw Error(ErrorCode::driver,"OpenCL cleanup failed",cleanup->last_native_error.load());
        }
    }
    return result;
#endif
}
} // namespace tst::opencl
