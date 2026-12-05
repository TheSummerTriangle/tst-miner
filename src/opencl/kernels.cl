// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Chained SipHash, bucket-local two-plane leaf peeling and endpoint recovery
// adapted from Tromp mean.cu: (c) 2018-2020 Jiri Vadura (photon) and John Tromp;
// (c) 2013-2020 John Tromp. GPL-2.0-or-later alternative selected.
// Per-file admission and full notices: third_party/README.md.
typedef struct { ulong a,b,c,d; } Keys;
typedef struct { uint u,v,id; } Survivor;
inline ulong rot(ulong x, uint b) { return rotate(x,(ulong)b); }
inline void sipround(__private Keys* s) {
    s->a+=s->b; s->c+=s->d;
    s->b=rot(s->b,13); s->d=rot(s->d,16);
    s->b^=s->a; s->d^=s->c; s->a=rot(s->a,32);
    s->c+=s->b; s->a+=s->d;
    s->b=rot(s->b,17); s->d=rot(s->d,21); // Swap uses 21, not Cuckarood's 25
    s->b^=s->c; s->d^=s->a; s->c=rot(s->c,32);
}
inline ulong advance(__private Keys* s, ulong nonce) {
    s->d^=nonce; sipround(s); sipround(s);
    s->a^=nonce; s->c^=255;
    sipround(s); sipround(s); sipround(s); sipround(s);
    return s->a^s->b^s->c^s->d;
}
inline void block(Keys s, uint first, __private ulong* hashes) {
    for(uint j=0;j<64;++j) hashes[j]=advance(&s,(ulong)first+j);
    // The last output is retained unchanged, never XORed with itself.
    for(uint j=0;j<63;++j) hashes[j]^=hashes[63];
}
inline uint endpoint(uint2 e,uint side) { return side ? e.y : e.x; }
// Four planes keep every allocation below Rusticl's 2 GiB object limit.
// Buckets are contiguous within a shard; selection is uniform during trimming.
#define PLANES(prefix) __global uint2* prefix##0,__global uint2* prefix##1,__global uint2* prefix##2,__global uint2* prefix##3
#define CONST_PLANES(prefix) __global const uint2* prefix##0,__global const uint2* prefix##1,__global const uint2* prefix##2,__global const uint2* prefix##3
#define PASS(prefix) prefix##0,prefix##1,prefix##2,prefix##3
// The host plan guarantees nonzero power-of-two shard sizes for bits 6..29.
// Strength reduction avoids runtime division in every endpoint load/append.
inline uint shard_offset(uint b,uint shard_buckets) {
#ifdef TST_SHARD_INDEXING
    return b&(shard_buckets-1);
#else
    return b%shard_buckets;
#endif
}
inline uint shard_number(uint b,uint shard_buckets) {
#ifdef TST_SHARD_INDEXING
    return b>>(31-clz(shard_buckets));
#else
    return b/shard_buckets;
#endif
}
inline uint2 load_edge(CONST_PLANES(src),uint shard_buckets,uint b,uint cap,uint slot) {
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:return src0[index];case 1:return src1[index];
    case 2:return src2[index];default:return src3[index];
    }
}
inline void append(uint2 e,PLANES(dst),__global uint* counts,
                   uint cap,uint bits,uint side,uint shard_buckets,__global uint* status) {
    uint b=endpoint(e,side)>>bits, slot=atomic_inc(counts+b);
    if(slot>=cap) {atomic_or(status,1u);return;}
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:dst0[index]=e;break;case 1:dst1[index]=e;break;
    case 2:dst2[index]=e;break;default:dst3[index]=e;break;
    }
}
__kernel void generate(ulong k0,ulong k1,ulong k2,ulong k3,uint mask,
    uint begin,uint count,PLANES(dst),__global uint* counts,
    uint cap,uint bits,uint shard_buckets,__global uint* status) {
    uint i=get_global_id(0);
    if(i>=count/64) return;
    ulong h[64]; block((Keys){k0,k1,k2,k3},begin+64*i,h);
    for(uint j=0;j<64;++j)
        append((uint2)((uint)h[j]&mask,(uint)(h[j]>>32)&mask),PASS(dst),counts,cap,bits,0,shard_buckets,status);
}
__attribute__((reqd_work_group_size(256,1,1)))
__kernel void trim(CONST_PLANES(src),PLANES(dst),
    __global const uint* src_counts,__global uint* dst_counts,uint in_cap,
    uint out_cap,uint bits,uint side,uint first,uint shard_buckets,__global uint* status) {
    // 4 KiB maximum degree state, plus 1 KiB reduction; no subgroup-width assumptions.
    __local uint state[1024];
    __local uint dead[256];
    uint b=first+get_group_id(0),t=get_local_id(0),n=src_counts[b];
    if(n>in_cap) {if(!t) atomic_or(status,1u);return;}
    if(!n) return; // uniform, before any barrier
    uint words=max(1u,(1u<<bits)/32),mask=(1u<<bits)-1;
    for(uint j=t;j<2*words;j+=256) state[j]=0;
    barrier(CLK_LOCAL_MEM_FENCE);
    for(uint j=t;j<n;j+=256) {
        uint2 e=load_edge(PASS(src),shard_buckets,b,in_cap,j);
        uint node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
        if(atomic_or(state+word,bit)&bit) atomic_or(state+words+word,bit);
    }
    barrier(CLK_LOCAL_MEM_FENCE);
    uint removed=0;
    for(uint j=t;j<n;j+=256) {
        uint2 e=load_edge(PASS(src),shard_buckets,b,in_cap,j);
        uint node=endpoint(e,side)&mask;
        if((state[words+(node>>5)]>>(node&31))&1)
            append(e,PASS(dst),dst_counts,out_cap,bits,side^1,shard_buckets,status);
        else ++removed;
    }
    dead[t]=removed;barrier(CLK_LOCAL_MEM_FENCE);
    // Wavefront 64 portable LDS reduction (four waves per group).
    for(uint stride=128;stride;stride>>=1) {
        if(t<stride) dead[t]+=dead[t+stride];
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    if(!t) atomic_add(status+1,dead[0]);
}
// Diagnostic split of the existing trim kernel. Scratch reuses the otherwise
// idle recovery hash allocation. Timings include materialization; not additive
// attribution of the fused kernel. At most 512 groups fit the default scratch.
__attribute__((reqd_work_group_size(256,1,1)))
__kernel void trim_classify(CONST_PLANES(src),__global const uint* counts,
    uint cap,uint bits,uint first,uint shard_buckets,uint side,
    __global uint* scratch,__global uint* status) {
    __local uint state[1024];
    uint t=get_local_id(0),g=get_group_id(0),b=first+g,n=counts[b];
    if(n>cap) {if(!t) atomic_or(status,1u);return;}
    if(!n) return;
    uint words=max(1u,(1u<<bits)/32),mask=(1u<<bits)-1;
    for(uint j=t;j<2*words;j+=256) state[j]=0;
    barrier(CLK_LOCAL_MEM_FENCE);
    for(uint j=t;j<n;j+=256) {
        uint2 e=load_edge(PASS(src),shard_buckets,b,cap,j);
        uint node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
        if(atomic_or(state+word,bit)&bit) atomic_or(state+words+word,bit);
    }
    barrier(CLK_LOCAL_MEM_FENCE);
    for(uint j=t;j<2*words;j+=256) scratch[(size_t)g*1024+j]=state[j];
}
__attribute__((reqd_work_group_size(256,1,1)))
__kernel void trim_filter(CONST_PLANES(src),PLANES(dst),
    __global const uint* src_counts,__global uint* dst_counts,uint in_cap,
    uint out_cap,uint bits,uint side,uint first,uint shard_buckets,
    __global const uint* scratch,__global uint* status) {
    __local uint state[1024];__local uint dead[256];
    uint b=first+get_group_id(0),t=get_local_id(0),n=src_counts[b];
    if(n>in_cap) {if(!t) atomic_or(status,1u);return;}
    if(!n) return;
    uint words=max(1u,(1u<<bits)/32),mask=(1u<<bits)-1;
    for(uint j=t;j<2*words;j+=256) state[j]=scratch[get_group_id(0)*1024+j];
    barrier(CLK_LOCAL_MEM_FENCE);
    uint removed=0;
    for(uint j=t;j<n;j+=256) {
        uint2 e=load_edge(PASS(src),shard_buckets,b,in_cap,j);
        uint node=endpoint(e,side)&mask;
        if((state[words+(node>>5)]>>(node&31))&1)
            append(e,PASS(dst),dst_counts,out_cap,bits,side^1,shard_buckets,status);
        else ++removed;
    }
    dead[t]=removed;barrier(CLK_LOCAL_MEM_FENCE);
    for(uint stride=128;stride;stride>>=1) {
        if(t<stride) dead[t]+=dead[t+stride];barrier(CLK_LOCAL_MEM_FENCE);
    }
    if(!t) atomic_add(status+1,dead[0]);
}
__kernel void gather(CONST_PLANES(src),__global const uint* counts,
    uint cap,uint first,__global uint2* tail,uint capacity,uint shard_buckets,__global uint* status) {
    uint b=first+get_group_id(0),n=counts[b];
    if(n>cap) {if(!get_local_id(0)) atomic_or(status,1u);return;}
    for(uint j=get_local_id(0);j<n;j+=get_local_size(0)) {
        uint slot=atomic_inc(status+1);
        if(slot<capacity) tail[slot]=load_edge(PASS(src),shard_buckets,b,cap,j);
        else atomic_or(status,2u);
    }
}
// Phase 3E.3 split-plane 48-bit bucket records. The bucket index supplies the
// high bits of the current-side endpoint; only its bucket-local low bits and the
// full opposite endpoint are stored. The two planes are naturally aligned.
#define CLOCAL(prefix) __global ushort* prefix##l0,__global ushort* prefix##l1,__global ushort* prefix##l2,__global ushort* prefix##l3
#define CLOCALC(prefix) __global const ushort* prefix##l0,__global const ushort* prefix##l1,__global const ushort* prefix##l2,__global const ushort* prefix##l3
#define CLOTHER(prefix) __global uint* prefix##o0,__global uint* prefix##o1,__global uint* prefix##o2,__global uint* prefix##o3
#define CLOTHERC(prefix) __global const uint* prefix##o0,__global const uint* prefix##o1,__global const uint* prefix##o2,__global const uint* prefix##o3
#define CPASS(prefix) prefix##l0,prefix##l1,prefix##l2,prefix##l3,prefix##o0,prefix##o1,prefix##o2,prefix##o3
#define CLPASS(prefix) prefix##l0,prefix##l1,prefix##l2,prefix##l3
#define COPASS(prefix) prefix##o0,prefix##o1,prefix##o2,prefix##o3
inline uint compact_local(CLOCALC(src),uint shard_buckets,uint b,uint cap,uint slot) {
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:return srcl0[index];case 1:return srcl1[index];
    case 2:return srcl2[index];default:return srcl3[index];
    }
}
inline uint compact_other(CLOTHERC(src),uint shard_buckets,uint b,uint cap,uint slot) {
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:return srco0[index];case 1:return srco1[index];
    case 2:return srco2[index];default:return srco3[index];
    }
}
inline void compact_append(uint bucketed,uint opposite,CLOCAL(dst),CLOTHER(dst),
    __global uint* counts,uint cap,uint bits,uint shard_buckets,__global uint* status) {
    uint b=bucketed>>bits,slot=atomic_inc(counts+b);
    if(slot>=cap) {atomic_or(status,1u);return;}
    ushort low=(ushort)(bucketed&((1u<<bits)-1));
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:dstl0[index]=low;dsto0[index]=opposite;break;
    case 1:dstl1[index]=low;dsto1[index]=opposite;break;
    case 2:dstl2[index]=low;dsto2[index]=opposite;break;
    default:dstl3[index]=low;dsto3[index]=opposite;break;
    }
}
__kernel void compact_generate(ulong k0,ulong k1,ulong k2,ulong k3,uint mask,
    uint begin,uint count,CLOCAL(dst),CLOTHER(dst),__global uint* counts,
    uint cap,uint bits,uint shard_buckets,__global uint* status) {
    uint i=get_global_id(0);
    if(i>=count/64) return;
    ulong h[64]; block((Keys){k0,k1,k2,k3},begin+64*i,h);
    for(uint j=0;j<64;++j) {
        uint u=(uint)h[j]&mask,v=(uint)(h[j]>>32)&mask;
        compact_append(u,v,CPASS(dst),counts,cap,bits,shard_buckets,status);
    }
}
__attribute__((reqd_work_group_size(256,1,1)))
__kernel void compact_trim(CLOCALC(src),CLOTHERC(src),CLOCAL(dst),CLOTHER(dst),
    __global const uint* src_counts,__global uint* dst_counts,uint in_cap,
    uint out_cap,uint bits,uint side,uint first,uint shard_buckets,__global uint* status) {
    // Classification reads only the 16-bit local plane; the 32-bit opposite
    // plane is loaded only for edges that survive filtering.
    __local uint state[1024];
    __local uint dead[256];
    uint b=first+get_group_id(0),t=get_local_id(0),n=src_counts[b];
    if(n>in_cap) {if(!t) atomic_or(status,1u);return;}
    if(!n) return;
    uint words=max(1u,(1u<<bits)/32),mask=(1u<<bits)-1;
    for(uint j=t;j<2*words;j+=256) state[j]=0;
    barrier(CLK_LOCAL_MEM_FENCE);
    for(uint j=t;j<n;j+=256) {
        uint low=compact_local(CLPASS(src),shard_buckets,b,in_cap,j);
        uint node=low&mask,bit=1u<<(node&31),word=node>>5;
        if(atomic_or(state+word,bit)&bit) atomic_or(state+words+word,bit);
    }
    barrier(CLK_LOCAL_MEM_FENCE);
    uint removed=0;
    for(uint j=t;j<n;j+=256) {
        uint low=compact_local(CLPASS(src),shard_buckets,b,in_cap,j);
        uint node=low&mask;
        if((state[words+(node>>5)]>>(node&31))&1) {
            uint opposite=compact_other(COPASS(src),shard_buckets,b,in_cap,j);
            compact_append(opposite,(b<<bits)|low,CPASS(dst),dst_counts,out_cap,bits,shard_buckets,status);
        } else ++removed;
    }
    dead[t]=removed;barrier(CLK_LOCAL_MEM_FENCE);
    for(uint stride=128;stride;stride>>=1) {
        if(t<stride) dead[t]+=dead[t+stride];
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    if(!t) atomic_add(status+1,dead[0]);
}
__kernel void compact_gather(CLOCALC(src),CLOTHERC(src),__global const uint* counts,
    uint cap,uint first,__global uint2* tail,uint capacity,uint bits,uint side,
    uint shard_buckets,__global uint* status) {
    uint b=first+get_group_id(0),n=counts[b];
    if(n>cap) {if(!get_local_id(0)) atomic_or(status,1u);return;}
    for(uint j=get_local_id(0);j<n;j+=get_local_size(0)) {
        uint low=compact_local(CLPASS(src),shard_buckets,b,cap,j);
        uint opposite=compact_other(COPASS(src),shard_buckets,b,cap,j);
        uint bucketed=(b<<bits)|low;
        uint slot=atomic_inc(status+1);
        if(slot<capacity) tail[slot]=side ? (uint2)(opposite,bucketed) : (uint2)(bucketed,opposite);
        else atomic_or(status,2u);
    }
}
inline uint hash_edge(uint2 e,uint mask) {
    ulong x=(ulong)e.x|((ulong)e.y<<32);
    x^=x>>33;x*=0xff51afd7ed558ccdUL;x^=x>>33;
    return (uint)x&mask;
}
__kernel void build_hash(__global const uint2* tail,uint count,
    __global uint* table,uint slots,__global uint* status) {
    uint i=get_global_id(0);if(i>=count) return;
    uint2 e=tail[i];uint h=hash_edge(e,slots-1);
    for(uint probe=0;probe<slots;++probe,h=(h+1)&(slots-1)) {
        uint old=atomic_cmpxchg(table+h,0xffffffffu,i);
        if(old==0xffffffffu || all(tail[old]==e)) return;
    }
    atomic_or(status,4u);
}
__kernel void recover(ulong k0,ulong k1,ulong k2,ulong k3,uint mask,
    uint begin,uint count,__global const uint2* tail,__global const uint* table,
    uint slots,__global Survivor* dst,uint capacity,__global uint* status) {
    uint i=get_global_id(0);if(i>=count/64) return;
    ulong hashes[64];uint base=begin+64*i;
    block((Keys){k0,k1,k2,k3},base,hashes);
    for(uint j=0;j<64;++j) {
        uint2 e=(uint2)((uint)hashes[j]&mask,(uint)(hashes[j]>>32)&mask);
        uint h=hash_edge(e,slots-1),probe=0;
        for(;probe<slots;++probe,h=(h+1)&(slots-1)) {
            uint old=table[h];if(old==0xffffffffu) break;
            if(all(tail[old]==e)) {
                uint index=atomic_inc(status+1);
                if(index<capacity) dst[index]=(Survivor){e.x,e.y,base+j};
                else atomic_or(status,2u);
                break;
            }
        }
        if(probe==slots) atomic_or(status,4u);
    }
}
#if __OPENCL_C_VERSION__ >= 200
// Phase 3F.2 GPU-resident active-tail reduction. One persistent launch runs
// every remaining pass; a device-wide barrier between passes replaces the
// per-pass host fills, dispatches and checkpoints. Each pass visits only the
// buckets that received an edge in the previous pass and clears only the counts
// it consumed. Pass order, degree predicate, bucket partition, checked
// capacities and the stability stop are those of the per-pass control.
// Cross-work-group ordering needs the OpenCL 2.0 memory model, so the host
// builds this kernel in a separate program and never the control program.
#define TAIL_FLAGS 0u
#define TAIL_DONE 1u
#define TAIL_REMOVED 2u
#define TAIL_ACTIVE 128u
#define TAIL_BARRIER 256u
#define TAIL_OVERFLOW 1u
#define TAIL_TIMEOUT 2u
#define TAIL_MISMATCH 4u
#define TAIL_ENTRY_TIMEOUT 8u
// Every work group must be resident together. Each barrier is a one-shot pair
// (state,count) that is zeroed by the host once per launch. The bounded spin
// fails closed and all-or-nothing: the last arrival releases a met barrier,
// a spent spin aborts it, and no group can pass a barrier the others abandoned.
// This keeps a launch that cannot co-schedule its groups from outliving the
// spin limit and from splitting the groups across a barrier.
inline uint tail_load(__global uint* word) {
    return atomic_fetch_or_explicit((volatile __global atomic_uint*)word,0u,
                                    memory_order_relaxed,memory_scope_device);
}
inline void tail_store(__global uint* word,uint value) {
    atomic_exchange_explicit((volatile __global atomic_uint*)word,value,
                             memory_order_relaxed,memory_scope_device);
}
inline uint tail_add(__global uint* word,uint value) {
    return atomic_fetch_add_explicit((volatile __global atomic_uint*)word,value,
                                     memory_order_relaxed,memory_scope_device);
}
inline bool tail_sync(__global uint* st,uint groups,uint spin_limit,__local uint* arrived) {
    atomic_work_item_fence(CLK_GLOBAL_MEM_FENCE,memory_order_release,memory_scope_device);
    barrier(CLK_LOCAL_MEM_FENCE);
    if(!get_local_id(0)) {
        volatile __global atomic_uint* gate=(volatile __global atomic_uint*)st;
        // The arrival RMWs carry every group's writes to the last arriver.
        uint before=atomic_fetch_add_explicit(gate+1,1u,memory_order_acq_rel,memory_scope_device);
        uint state=0;
        if(before==groups-1u) {
            atomic_compare_exchange_strong_explicit(gate,&state,1u,memory_order_acq_rel,
                                                    memory_order_acquire,memory_scope_device);
        } else {
            for(uint i=0;i<spin_limit;++i) {
                state=atomic_load_explicit(gate,memory_order_acquire,memory_scope_device);
                if(state) break;
            }
            if(!state)
                atomic_compare_exchange_strong_explicit(gate,&state,2u,memory_order_acq_rel,
                                                        memory_order_acquire,memory_scope_device);
        }
        arrived[0]=atomic_load_explicit(gate,memory_order_acquire,memory_scope_device);
    }
    barrier(CLK_LOCAL_MEM_FENCE);
    atomic_work_item_fence(CLK_GLOBAL_MEM_FENCE,memory_order_acquire,memory_scope_device);
    return arrived[0]==1u;
}
// The first edge appended to a bucket records that bucket for the next pass.
inline void tail_append(uint2 e,PLANES(dst),__global uint* counts,uint cap,uint bits,uint side,
                        uint shard_buckets,__global uint* list,__global uint* list_length,
                        __global uint* flags) {
    uint b=endpoint(e,side)>>bits,slot=tail_add(counts+b,1u);
    if(slot>=cap) {atomic_fetch_or_explicit((volatile __global atomic_uint*)flags,TAIL_OVERFLOW,memory_order_relaxed,memory_scope_device);return;}
    if(!slot) tail_store(list+tail_add(list_length,1u),b);
    size_t index=(size_t)shard_offset(b,shard_buckets)*cap+slot;
    switch(shard_number(b,shard_buckets)) {
    case 0:dst0[index]=e;break;case 1:dst1[index]=e;break;
    case 2:dst2[index]=e;break;default:dst3[index]=e;break;
    }
}
inline uint tail_pass(uint length,uint whole,CONST_PLANES(src),PLANES(dst),
    __global uint* src_counts,__global uint* dst_counts,uint in_cap,uint out_cap,
    uint bits,uint side,uint shard_buckets,__global uint* list,
    __global uint* next_list,__global uint* next_length,__global uint* flags,__local uint* state,__local uint* bucket_info) {
    uint t=get_local_id(0),removed=0;
    uint words=max(1u,(1u<<bits)/32),mask=(1u<<bits)-1;
    for(uint i=get_group_id(0);i<length;i+=get_num_groups(0)) {
        // b and n are uniform across the work group, so every barrier is met by all.
        if(!t) {
            uint b=whole ? i : tail_load(list+i);
            bucket_info[0]=b;
            bucket_info[1]=tail_load(src_counts+b);
        }
        barrier(CLK_LOCAL_MEM_FENCE);
        uint b=bucket_info[0],n=bucket_info[1];
        barrier(CLK_LOCAL_MEM_FENCE);
        if(n>in_cap) {if(!t) atomic_fetch_or_explicit((volatile __global atomic_uint*)flags,TAIL_OVERFLOW,memory_order_relaxed,memory_scope_device);continue;}
        if(!n) continue;
        for(uint j=t;j<2*words;j+=256) state[j]=0;
        barrier(CLK_LOCAL_MEM_FENCE);
        for(uint j=t;j<n;j+=256) {
            uint2 e=load_edge(PASS(src),shard_buckets,b,in_cap,j);
            uint node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
            if(atomic_or(state+word,bit)&bit) atomic_or(state+words+word,bit);
        }
        barrier(CLK_LOCAL_MEM_FENCE);
        for(uint j=t;j<n;j+=256) {
            uint2 e=load_edge(PASS(src),shard_buckets,b,in_cap,j);
            uint node=endpoint(e,side)&mask;
            if((state[words+(node>>5)]>>(node&31))&1)
                tail_append(e,PASS(dst),dst_counts,out_cap,bits,side^1,shard_buckets,
                            next_list,next_length,flags);
            else ++removed;
        }
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    return removed;
}
__attribute__((reqd_work_group_size(256,1,1)))
__kernel void tail_reduce(PLANES(a),PLANES(b),__global uint* counts_a,__global uint* counts_b,
    __global uint* scratch,__global uint* lists,uint cap_a,uint cap_b,uint late_cap,uint bits,
    uint first_pass,uint pass_limit,uint shard_buckets,uint buckets,uint live_in,uint stable_in) {
    __local uint state[1024];
    __local uint dead[256];
    __local uint arrived[1],bucket_info[2],result[2];
    uint t=get_local_id(0),g=get_group_id(0),groups=get_num_groups(0);
    if(!tail_sync(scratch+TAIL_BARRIER,groups,1u<<20,arrived)) {
        if(!g && !t) scratch[TAIL_FLAGS]=TAIL_ENTRY_TIMEOUT;
        return;
    }
    uint live=live_in,stable=stable_in,in_cap=cap_a;
    uint out_cap=late_cap ? min(cap_b,late_cap) : cap_b,length=buckets,whole=1;
    for(uint p=0;first_pass+p<pass_limit;++p) {
        const uint pass=first_pass+p,side=pass&1u;
        __global uint* src_counts=side ? counts_b : counts_a;
        __global uint* dst_counts=side ? counts_a : counts_b;
        __global uint* next_list=lists+(size_t)(p&1u)*buckets;
        __global uint* next_length=scratch+TAIL_ACTIVE+p;
        __global uint* list=lists+(size_t)((p+1u)&1u)*buckets;
        uint removed;
        if(side) removed=tail_pass(length,whole,PASS(b),PASS(a),src_counts,dst_counts,in_cap,out_cap,
                                   bits,side,shard_buckets,list,next_list,next_length,scratch,state,bucket_info);
        else removed=tail_pass(length,whole,PASS(a),PASS(b),src_counts,dst_counts,in_cap,out_cap,
                               bits,side,shard_buckets,list,next_list,next_length,scratch,state,bucket_info);
        dead[t]=removed;barrier(CLK_LOCAL_MEM_FENCE);
        for(uint stride=128;stride;stride>>=1) {
            if(t<stride) dead[t]+=dead[t+stride];
            barrier(CLK_LOCAL_MEM_FENCE);
        }
        if(!t && dead[0]) tail_add(scratch+TAIL_REMOVED+p,dead[0]);
        if(!tail_sync(scratch+TAIL_BARRIER+2u+4u*p,groups,1u<<18,arrived)) {
            if(!g && !t) atomic_fetch_or_explicit((volatile __global atomic_uint*)scratch,TAIL_TIMEOUT,memory_order_relaxed,memory_scope_device);
            return;
        }
        // Every group checks the same error after all writers have arrived.
        if(!t) result[0]=tail_load(scratch+TAIL_FLAGS);
        barrier(CLK_LOCAL_MEM_FENCE);
        if(result[0]) return;
        // The counts just consumed become the next destination; nothing else
        // was written since that array was last cleared.
        for(uint i=g*256u+t;i<length;i+=groups*256u)
            tail_store(src_counts+(whole ? i : tail_load(list+i)),0u);
        if(!tail_sync(scratch+TAIL_BARRIER+4u+4u*p,groups,1u<<18,arrived)) {
            if(!g && !t) atomic_fetch_or_explicit((volatile __global atomic_uint*)scratch,TAIL_TIMEOUT,memory_order_relaxed,memory_scope_device);
            return;
        }
        if(!t) {
            result[0]=tail_load(scratch+TAIL_REMOVED+p);
            result[1]=tail_load(next_length);
        }
        barrier(CLK_LOCAL_MEM_FENCE);
        const uint taken=result[0];
        const uint next_active=result[1];
        // taken, live and stable are uniform: every work group stops alike.
        if(taken>live) {if(!g && !t) scratch[TAIL_FLAGS]=TAIL_MISMATCH;break;}
        live-=taken;stable=taken ? 0 : stable+1;
        if(!g && !t) scratch[TAIL_DONE]=p+1;
        if(stable>=2 || !live) break;
        uint swap=in_cap;in_cap=out_cap;out_cap=swap;
        length=next_active;whole=0;
    }
}
#endif
