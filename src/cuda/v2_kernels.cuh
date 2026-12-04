// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Bucket-local two-plane classification and alternating endpoint rebucketing
// adapted from mean.cu, (c) 2018-2020 Jiri Vadura (photon) and John Tromp.
// GPL-2.0-or-later alternative selected; see third_party/README.md.
#define V2_MAG_DEPTH 14  // edges per shared-memory magazine slot
#define V2_DOMAIN_W  64  // output buckets per magazine sweep
// Unlike upstream's clamped writes, any capacity failure invalidates the graph.
__device__ unsigned long long v2_key(Edge e) {
    return static_cast<unsigned long long>(e.u) | (static_cast<unsigned long long>(e.v)<<32);
}
__device__ unsigned v2_hash(unsigned long long x, unsigned mask) {
    x^=x>>33; x*=0xff51afd7ed558ccdULL; x^=x>>33;
    return static_cast<unsigned>(x)&mask;
}
__device__ void v2_append(Edge e, Edge* dst, unsigned* counts, unsigned cap,
    unsigned bits, unsigned side, unsigned* error) {
    unsigned b=endpoint(e,side)>>bits;
    unsigned slot=atomicAdd(counts+b,1u);
    if(slot<cap) dst[static_cast<unsigned long long>(b)*cap+slot]=e;
    else atomicExch(error,1u);
}
extern "C" {
__global__ void tst_v2_generate(unsigned long long k0,unsigned long long k1,
    unsigned long long k2,unsigned long long k3,unsigned mask,unsigned begin,unsigned count,
    Edge* dst,unsigned* counts,unsigned cap,unsigned bits,unsigned* error) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=count/64) return;
    unsigned first=begin+64*i;
    // Two-pass streaming: advance the SipHash chain twice rather than storing
    // a 64-entry register/local-memory array.  Pass 1 collects the final XOR
    // correction value; pass 2 computes each edge on the fly and appends it.
    // Halves register pressure (~128 regs freed), raising occupancy from one
    // block per SM (register-limited) to the warp-slot ceiling.
    unsigned last_u,last_v;
    {
        Keys st={{k0,k1,k2,k3}};unsigned long long raw=0;
        for(unsigned j=0;j<64;++j) raw=advance(st,static_cast<unsigned long long>(first)+j);
        last_u=static_cast<unsigned>(raw);last_v=static_cast<unsigned>(raw>>32);
    }
    {
        Keys st={{k0,k1,k2,k3}};
        for(unsigned j=0;j<64;++j) {
            unsigned long long raw=advance(st,static_cast<unsigned long long>(first)+j);
            unsigned u=static_cast<unsigned>(raw),v=static_cast<unsigned>(raw>>32);
            if(j<63){u^=last_u;v^=last_v;}
            v2_append({u&mask,v&mask},dst,counts,cap,bits,0,error);
        }
    }
}
__global__ void tst_v2_trim(const Edge* src,Edge* dst,const unsigned* src_counts,
    unsigned* dst_counts,unsigned in_cap,unsigned out_cap,unsigned bits,unsigned side,
    unsigned first,unsigned* error,unsigned* removed) {
    // Up to 16384 exact node classifications: seen and degree>=2 bit planes.
    __shared__ unsigned state[1024];
    __shared__ unsigned reduction[8];
    unsigned b=first+blockIdx.x,t=threadIdx.x,n=src_counts[b];
    if(n>in_cap) { if(!t) atomicExch(error,1u); return; }
    if(!n) return; // uniform before barriers
    unsigned words=(1u<<bits)/32,mask=(1u<<bits)-1;
    for(unsigned j=t;j<2*words;j+=256) state[j]=0;
    __syncthreads();
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
        if(atomicOr(state+word,bit)&bit) atomicOr(state+words+word,bit);
    }
    __syncthreads();
    unsigned dead=0;
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask;
        if((state[words+(node>>5)]>>(node&31))&1)
            v2_append(e,dst,dst_counts,out_cap,bits,side^1,error);
        else ++dead;
    }
    for(unsigned d=16;d;d/=2) dead+=__shfl_down_sync(0xffffffffu,dead,d);
    if(!(t&31)) reduction[t/32]=dead;
    __syncthreads();
    if(!t) {unsigned sum=0;for(unsigned j=0;j<8;++j) sum+=reduction[j];atomicAdd(removed,sum);}
}
// Domain-partitioned trim: same classification as tst_v2_trim, but only appends
// edges whose destination bucket falls in [d_low, d_low+d_width).  Run once per
// domain slice to bound output scatter to d_width buckets, enabling future
// shared-memory magazines.  Dead-edge counting is performed only when
// accumulate_dead==1 (first domain slice) to avoid inflating the removed counter.
__global__ void tst_v2_trim_domain(const Edge* src,Edge* dst,
    const unsigned* src_counts,unsigned* dst_counts,
    unsigned in_cap,unsigned out_cap,unsigned bits,unsigned side,
    unsigned first,unsigned d_low,unsigned d_width,unsigned accumulate_dead,
    unsigned* error,unsigned* removed) {
    __shared__ unsigned state[1024];
    __shared__ unsigned reduction[8];
    unsigned b=first+blockIdx.x,t=threadIdx.x,n=src_counts[b];
    if(n>in_cap) { if(!t) atomicExch(error,1u); return; }
    if(!n) return;
    unsigned words=(1u<<bits)/32,mask=(1u<<bits)-1;
    for(unsigned j=t;j<2*words;j+=256) state[j]=0;
    __syncthreads();
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
        if(atomicOr(state+word,bit)&bit) atomicOr(state+words+word,bit);
    }
    __syncthreads();
    unsigned dead=0;
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask;
        if(!((state[words+(node>>5)]>>(node&31))&1)) {
            if(accumulate_dead) ++dead;
            continue;
        }
        unsigned dst_b=endpoint(e,side^1)>>bits;
        if(dst_b<d_low || dst_b>=d_low+d_width) continue;
        v2_append(e,dst,dst_counts,out_cap,bits,side^1,error);
    }
    if(accumulate_dead) {
        for(unsigned d=16;d;d/=2) dead+=__shfl_down_sync(0xffffffffu,dead,d);
        if(!(t&31)) reduction[t/32]=dead;
        __syncthreads();
        if(!t) {unsigned sum=0;for(unsigned j=0;j<8;++j) sum+=reduction[j];atomicAdd(removed,sum);}
    }
}
// Single-pass magazine trim: classify once, cache destination buckets in shared
// memory (uint16), then sweep all destination domains over that cache without
// re-reading source from global memory.  Avoids the 512× global-memory source
// rescan of the domain-pass prototype.  Dynamic shared memory layout (bytes):
//   [0, 2*words*4)                 state — seen and degree-2 planes
//   [2*words*4, +align2(in_cap*2)) dest_cache — alive→dest bucket, dead→0xFFFF
//   [+V2_DOMAIN_W*4)               mag_count[V2_DOMAIN_W]
//   [+V2_DOMAIN_W*V2_MAG_DEPTH*8)  magazine[V2_DOMAIN_W][V2_MAG_DEPTH]
//   [+8*4)                         reduction[8]
// Caller must supply sharedMemBytes = 2*words*4 + align2(in_cap*2)
//   + V2_DOMAIN_W*(4 + V2_MAG_DEPTH*8) + 32.
__global__ void tst_v2_trim_magazine(const Edge* src,Edge* dst,
    const unsigned* src_counts,unsigned* dst_counts,
    unsigned in_cap,unsigned out_cap,unsigned bits,unsigned side,
    unsigned first,unsigned buckets,unsigned* error,unsigned* removed) {
    extern __shared__ unsigned char smem[];
    const unsigned words=(1u<<bits)/32u;
    unsigned*  state      =reinterpret_cast<unsigned*>(smem);
    uint16_t*  dest_cache =reinterpret_cast<uint16_t*>(state+2u*words);
    const unsigned cache_stride=(in_cap*2u+3u)&~3u;
    unsigned*  mag_count  =reinterpret_cast<unsigned*>(
                               reinterpret_cast<unsigned char*>(dest_cache)+cache_stride);
    Edge*      magazine   =reinterpret_cast<Edge*>(mag_count+V2_DOMAIN_W);
    unsigned*  reduction  =reinterpret_cast<unsigned*>(magazine+V2_DOMAIN_W*V2_MAG_DEPTH);
    unsigned b=first+blockIdx.x,t=threadIdx.x,n=src_counts[b];
    if(n>in_cap) { if(!t) atomicExch(error,1u); return; }
    if(!n) return;
    const unsigned mask=(1u<<bits)-1u;
    // Pass 1: classification
    for(unsigned j=t;j<2u*words;j+=256) state[j]=0;
    __syncthreads();
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask,bit=1u<<(node&31),word=node>>5;
        if(atomicOr(state+word,bit)&bit) atomicOr(state+words+word,bit);
    }
    __syncthreads();
    // Pass 2: fill dest_cache; count dead
    unsigned dead=0;
    for(unsigned j=t;j<n;j+=256) {
        Edge e=src[static_cast<unsigned long long>(b)*in_cap+j];
        unsigned node=endpoint(e,side)&mask;
        if((state[words+(node>>5)]>>(node&31))&1u)
            dest_cache[j]=static_cast<uint16_t>(endpoint(e,side^1u)>>bits);
        else { dest_cache[j]=0xFFFFu; ++dead; }
    }
    for(unsigned d=16;d;d/=2) dead+=__shfl_down_sync(0xffffffffu,dead,d);
    if(!(t&31u)) reduction[t/32u]=dead;
    __syncthreads();
    if(!t) { unsigned sum=0;for(unsigned j=0;j<8u;++j) sum+=reduction[j];atomicAdd(removed,sum); }
    __syncthreads();
    // Domain sweep: scan dest_cache (shared memory) + magazine flush per domain
    for(unsigned d_low=0;d_low<buckets;d_low+=V2_DOMAIN_W) {
        if(t<V2_DOMAIN_W) mag_count[t]=0;
        __syncthreads();
        for(unsigned j=t;j<n;j+=256) {
            unsigned dc=dest_cache[j];
            if(dc==0xFFFFu||dc<d_low||dc>=d_low+V2_DOMAIN_W) continue;
            unsigned d_local=dc-d_low;
            unsigned slot=atomicAdd(mag_count+d_local,1u);
            if(slot<V2_MAG_DEPTH)
                magazine[d_local*V2_MAG_DEPTH+slot]=
                    src[static_cast<unsigned long long>(b)*in_cap+j];
            else atomicExch(error,1u);
        }
        __syncthreads();
        if(t<V2_DOMAIN_W) {
            unsigned count=mag_count[t];
            if(count) {
                // Overflow (count > V2_MAG_DEPTH) was flagged in the fill phase;
                // cap to avoid an out-of-bounds magazine read on small graphs.
                unsigned actual=count<V2_MAG_DEPTH ? count : V2_MAG_DEPTH;
                if(count>V2_MAG_DEPTH) atomicExch(error,1u);
                else {
                    unsigned d_full=d_low+t;
                    unsigned base=atomicAdd(dst_counts+d_full,actual);
                    if(base+actual>out_cap) { atomicExch(error,1u); }
                    else {
                        unsigned long long dst_base=static_cast<unsigned long long>(d_full)*out_cap+base;
                        for(unsigned k=0;k<actual;++k) dst[dst_base+k]=magazine[t*V2_MAG_DEPTH+k];
                    }
                }
            }
        }
        __syncthreads();
    }
}
__global__ void tst_v2_hash(const Edge* src,const unsigned* counts,unsigned cap,
    unsigned first,unsigned long long* table,unsigned slots,unsigned* error) {
    unsigned b=first+blockIdx.x,n=counts[b];
    if(n>cap) {if(!threadIdx.x) atomicExch(error,1u);return;}
    for(unsigned j=threadIdx.x;j<n;j+=256) {
        unsigned long long key=v2_key(src[static_cast<unsigned long long>(b)*cap+j]);
        unsigned h=v2_hash(key,slots-1),probe=0;
        for(;probe<slots;++probe,h=(h+1)&(slots-1)) {
            auto old=atomicCAS(table+h,~0ULL,key);
            if(old==~0ULL || old==key) break; // duplicate endpoint pairs share one key
        }
        if(probe==slots) atomicExch(error,1u);
    }
}
__global__ void tst_v2_recover(unsigned long long k0,unsigned long long k1,
    unsigned long long k2,unsigned long long k3,unsigned mask,unsigned begin,unsigned count,
    const unsigned long long* table,unsigned slots,Survivor* dst,unsigned capacity,
    unsigned* counter,unsigned* error) {
    unsigned i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=count/64) return;
    unsigned base=begin+64*i;
    // Two-pass streaming: same register-pressure reduction as tst_v2_generate.
    unsigned last_u,last_v;
    {
        Keys st={{k0,k1,k2,k3}};unsigned long long raw=0;
        for(unsigned j=0;j<64;++j) raw=advance(st,static_cast<unsigned long long>(base)+j);
        last_u=static_cast<unsigned>(raw);last_v=static_cast<unsigned>(raw>>32);
    }
    {
        Keys st={{k0,k1,k2,k3}};
        for(unsigned j=0;j<64;++j) {
        unsigned long long raw=advance(st,static_cast<unsigned long long>(base)+j);
        unsigned u=static_cast<unsigned>(raw),v=static_cast<unsigned>(raw>>32);
        if(j<63){u^=last_u;v^=last_v;}
        auto e=Edge{u&mask,v&mask};auto key=v2_key(e);unsigned h=v2_hash(key,slots-1),probe=0;
        for(;probe<slots;++probe,h=(h+1)&(slots-1)) {
            auto old=table[h];
            if(old==~0ULL) break;
            if(old==key) {
                unsigned index=atomicAdd(counter,1u);
                if(index<capacity) dst[index]={e.u,e.v,base+j};
                else atomicExch(error,1u);
                break;
            }
        }
        if(probe==slots) atomicExch(error,1u);
        }
    }
}
}
