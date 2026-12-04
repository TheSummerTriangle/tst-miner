// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 TST Miner contributors
// Bucket-local two-plane classification and alternating endpoint rebucketing
// adapted from mean.cu, (c) 2018-2020 Jiri Vadura (photon) and John Tromp.
// GPL-2.0-or-later alternative selected; see third_party/README.md.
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
