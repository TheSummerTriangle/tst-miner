# AMD OpenCL Research for Cuckaroo29s Solver

## Overview
This document details the AMD OpenCL implementation approach for the TST Miner Cuckaroo29s solver, targeting AMD Vega Frontier Edition (GCN5) hardware. The focus is on adapting the mean trimming algorithm from NicolasFlamel1/Cuckatoo-Reference-Miner to OpenCL 2.0 for AMD GPUs.

## GCN5 Hardware Profile
- 64 Compute Units, 4096 stream processors
- Wavefront size: 64 threads (vs CUDA warp: 32)
- LDS (Local Data Store): 64 KB per CU
- HBM2 memory, 484 GB/s peak bandwidth
- OpenCL 2.0 support with AMD extensions (cl_amd_device_attribute_query)

Comparison to newer architectures:
- Polaris (GCN4), RDNA1/2/3 as well
- Key tuning knobs: local_work_size, LDS allocation, barrier usage

## OpenCL vs CUDA Differences
- Wavefront 64 vs warp 32: affects bucket sizes and LDS staging width
- No push/pop context stack: OpenCL contexts are explicit
- `atomic_inc` vs `atomicAdd`: syntax and semantics
- `__local` vs `__shared__`: shared memory model
- `barrier(CLK_LOCAL_MEM_FENCE)` vs `__syncthreads()`
- No `__ballot`, `__shfl_sync`: cross-lane ops use different extension or LDS workarounds
- OpenCL 2.0 fine-grained SVM: potentially useful for host-device shared buffers

## Mean Trimming Algorithm for Cuckaroo29s
- Bucket structure for EDGE_BITS=29 with 64 KB LDS
- Memory layout: bufferA (uint), bufferB (uint4), bitmap
- Approximate memory footprint formulas
- 6-step pipeline description adapted for 32-edge cycle
- Key difference from Cuckatoo (42-cycle): shorter path finding

## Upstream References and Licensing
- NicolasFlamel1/Cuckatoo-Reference-Miner: algorithm source, license, what can be adapted
- tromp/cuckoo mean.cu: CUDA reference, what concepts apply to OpenCL
- grin-miner PR #110 (hashmap/photon): historical OpenCL Cuckaroo29; 42-cycle, not directly usable
- Notes on what CANNOT be used (closed miners, incompatible licenses)

## Architecture Decisions for TST Phase 3a
- Backend structure follows CUDA pattern (Driver/Session/Buffer/OpenClSolver)
- Device detection: prefer AMD GPU devices, report wavefront_size, local_mem_bytes
- Initial phase: device capability reporting + stub solver (no kernels yet)
- Kernel work is phase 3b (future); this phase establishes the infrastructure
- Key tuning parameters to expose: trim_rounds, survivor_capacity, work_group_size

## Recommended Work Group Sizes
- Step 1 (generation): 512 work items/group (8 wavefronts of 64)
- Step 5 (filter loop): 256 work items/group (4 wavefronts)
- Rationale: balance LDS usage vs occupancy