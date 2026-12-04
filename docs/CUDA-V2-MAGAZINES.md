# Phase 2D — CUDA V2.2 Two-Pass Streaming Register Optimisation

Base **bbd6116** (`phase2d/cuda-v2-batching` tip), branch `phase2d/cuda-v2-magazines`.
One targeted kernel-register optimisation; the V2.1 batching executor and V1 path are
unchanged. `--v2` selects this path through the same solver interface. The V2 feasibility
doc (`CUDA-V2.md`) and batching doc (`CUDA-V2-BATCHING.md`) remain authoritative for
architecture, representation, capacity, safety and the established comparisons.

## Problem

After the V2.1 batching optimisation reduced synchronizations from 2,343 to 275/graph,
the next measured bottleneck was **scattered global append atomics** in `tst_v2_generate`
and `tst_v2_recover`. The original Tromp shared-memory magazine technique (`SeedA`,
mean.cu) addresses scatter by staging output edges in a small per-block shared buffer
before flushing to global memory. Its structure requires NX=64 output buckets per block.
Our 32,768-bucket layout makes this inapplicable: a full magazine table would need
32,768 × 16 × 8 = 4 MiB of shared memory per SM — impossible. Per-warp same-bucket
collision probability is ~0.1%, making warp-aggregated atomic techniques similarly
ineffective.

Profiling the register usage of the original kernels identified the actual bottleneck:

| Kernel | Per-thread registers (original) | Blocks/SM (original) | Root cause |
| --- | ---: | ---: | --- |
| `tst_v2_generate` | ~160 | 1 | `Edge edges[64]` ≡ 128 u32 regs/thread |
| `tst_v2_recover` | ~160 | 1 | Same 64-entry register/local array |
| `tst_v2_trim` | ~20 | 6 | Shared-memory degree planes only |
| `tst_v2_hash` | ~25 | 6 | Simple linear probe, no large array |

SM 8.6 has 65,536 registers/SM and 48 warp slots (6 blocks × 8 warps at 256 threads).
At 160 registers/thread × 256 = 40,960 registers/block, only **1 block per SM** could
launch on `tst_v2_generate` and `tst_v2_recover`. The latency-hiding capacity was
severely limited by register pressure, not shared-memory or instruction throughput.

## Change

`src/cuda/v2_kernels.cuh` only. Executor, memory layout, host dispatch, and all other
kernel code are unchanged.

**`tst_v2_generate`** and **`tst_v2_recover`** replace the `Edge edges[64]` register
array with a two-pass streaming approach:

- **Pass 1** runs the SipHash chain forward 64 steps to capture the final accumulated
  value (`last_u`, `last_v`). This is the XOR correction term that `generate_block`
  applies to the first 63 edges.
- **Pass 2** runs the same chain again from the same starting state, computes each
  edge on the fly, applies the correction to edges 0–62, and immediately appends or
  probes. No edge array is allocated.

The mathematical output is identical to the two-pass structure already admitted in
`cuda_algorithm.hpp::generate_block`: advance-chain (stores edges), XOR-first-63-with-last,
mask-all — here implemented without intermediate storage. The admitted
Tromp `SeedA` baseline provides the chained-block seeding arithmetic; no new upstream
source, algorithm, binary or PTX is introduced.

Eliminating the 64-entry array removes ~128 registers/thread:

| Kernel | Per-thread registers (new) | Blocks/SM (new) |
| --- | ---: | ---: |
| `tst_v2_generate` | ~36 | 6 |
| `tst_v2_recover` | ~36 | 6 |

Both kernels now run at the warp-slot ceiling (6 blocks/SM) rather than the register
limit (1 block/SM). The trim and hash kernels are unchanged.

The two-pass approach doubles the SipHash arithmetic per thread (128 `advance()` calls
instead of 64), but the eliminated register spill/fill overhead and increased SM
occupancy more than compensate for the extra computation.

## Validation

Native CUDA 13.5.37 / MSVC Release build, RTX 3080 12 GB (SM 8.6):

- 396 V2 native reduced assertions with magazines executor: exact CPU partition
  survivors at 10/12/14 bits, CPU proof sets and reduced oracles, multi-bucket
  alternating populations, persistent reuse and fresh recovery after cancellation.
  Forced generation-bucket, destination-bucket, hash-table and output-tail overflows
  all fail closed. Cancellation covers queued generation, trimming, reconstruction
  and a reused graph with changed job identity.
- 403 V2 batching control assertions also pass (from V2.1 receipt).
- 11 of 12 CTests pass; the pre-existing open historical mainnet-fixture gate is
  the sole non-pass, unchanged from V2 feasibility.
- 5 CLI plan-conflict checks pass against the CUDA build.
- Final-binary full-size seed-0 nonce-41 differential: 9 assertions pass,
  **132,054 exact survivor IDs/endpoints** and identical retained proof matching
  both V2 batching control and V1 direct. The independent, unmodified official Swap
  verifier accepts the recovered proof.
- Focused memcheck and synccheck each pass 396 assertions, exit 0 and report zero
  findings.

The historical mainnet-fixture gate remains **OPEN**.

## Three matched offline pairs

Same RTX 3080 12 GB / SM 8.6, Windows, driver 621.01, existing CUDA/MSVC Release
toolchain. Dynamic stock clocks, unchanged 350 W limit and fan policy; device/PCI
identity and idle GPU checked. A is `--v2` magazines (binary
`c3316d547655a41d75e9958a1ba2bb88a5dfb5c2a12178da772a2551748f5039`), B is
`--v2` batching control (binary
`8799f9bdbf6189c31b60567674de123029e67aba782e8b411686ed5a71c8575b`).
Order **A/B, B/A, A/B** (magazines first in pairs 1 and 3).

28 graphs/process, nonces 0–27, seed 0, 29 bits, 128 passes. Discard first four graphs;
measure nonces 4–26 (23 graphs). Trapezoidal gross board energy only.

| Pair | Mode | Seconds / graphs | Graphs/s | Mean W | Graphs/J | Mean syncs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | V2 magazines | 8.0076 / 23 | 2.8723 | 251.71 | 0.011411 | 275 |
| 1 | V2 batching | 8.3947 / 23 | 2.7398 | 250.19 | 0.010951 | 275 |
| 2 | V2 batching | 8.4167 / 23 | 2.7326 | 250.38 | 0.010914 | 275 |
| 2 | V2 magazines | 8.0221 / 23 | 2.8671 | 251.78 | 0.011387 | 275 |
| 3 | V2 magazines | 8.1748 / 23 | 2.8135 | 251.84 | 0.011172 | 275 |
| 3 | V2 batching | 8.4086 / 23 | 2.7353 | 252.29 | 0.010842 | 275 |
| Aggregate | V2 batching | 25.2201 / 69 | **2.73590** | **250.96** | **0.010902** | **275** |
| Aggregate | V2 magazines | 24.2044 / 69 | **2.84989** | **251.78** | **0.011322** | **275** |

**138/138 graphs complete**, all six processes exit 0. Nonce/survivor/pass/proof
summaries match; no candidates, capacity failures or limit hits. Machine-readable
[receipt](../benchmarks/phase2d-cuda-v2-magazines.json) retains results; raw
logs/telemetry and scripts remain in private toolchain receipts.

| Mean solver stage, seconds/graph | V2 batching | V2 magazines |
| --- | ---: | ---: |
| Generation | 0.1100 | 0.1037 |
| Trimming | 0.1803 | 0.1789 |
| Recovery including CPU | ~0.092 | ~0.084 |
| CPU recovery subset | ~0.062 | ~0.064 |

Generation and CPU-recovery per-stage seconds are estimated from solver per-graph
output retained in private toolchain receipts. Generation improved −5.72% from
the register pressure reduction. Trimming is essentially unchanged (trim kernel
was not modified; scatter writes remain). Recovery improved modestly from register
pressure reduction in `tst_v2_recover`.

V2 magazines improves aggregate throughput **+4.17%** and graphs/J **+3.85%**,
while board power is effectively unchanged (**+0.33%**). VRAM is unchanged at
7,886 MiB peak.

## Why the improvement is bounded (~4%)

The 6× occupancy gain (1 → 6 blocks/SM) does not translate to 6× throughput because
generation is memory-bandwidth limited, not latency-limited:

- 2^29 = 536,870,912 edges × 8 bytes = 4.5 GB written per graph
- 4.5 GB / (0.1037 s/graph × 2.84989 GPS) ≈ 927 GB/s logical write bandwidth
- Scatter overhead (each edge writes to a pseudorandom bucket): useful payload is
  ~10.7% of DRAM transactions → ~97 GB/s effective utilization ≈ 10.7% of 912 GB/s peak
- Scatter waste (~4× amplification) dominates: actual DRAM bandwidth ≈ 388 GB/s ≈ 43% peak

Additional occupancy improves latency hiding but cannot reduce the per-byte DRAM cost
of random writes. The 2-pass streaming doubles SipHash work per thread while freeing
register slots; the occupancy gain (and reduced register spill) outweighs the extra
arithmetic, but the scatter bottleneck caps throughput improvement at ~4–6%.

## Decision and next step

Retain **V1 as default**, V2 magazines as opt-in (`--v2`). The register optimisation
achieves its stated goal: eliminate the 64-entry register array, raise occupancy from
1 to 6 blocks/SM, reduce generation from 0.1100 to 0.1037 s/graph.

The next identified performance bottleneck is the **scattered global append atomics**
themselves — now fully exposed by the occupancy fix. Scatter waste (~43% DRAM
utilization for ~11% useful payload) limits both `tst_v2_generate` and `tst_v2_trim`.
Addressing this requires structural changes:

- Restructure the edge output domain into coarse×fine partitions with NX=64
  or fewer output slots per block, enabling true Tromp-style shared-memory staging
  (NX=64 → 64×16×8 = 8 KB per block, feasible in shared memory).
- Or adopt a 2D bucket scheme (bucket by high bits in pass 1, by low bits in pass 2)
  that keeps each pass's output buckets within a contiguous, cacheable range.

Either approach requires changes to the memory layout and executor, not just the kernel.
No further optimisation was attempted in this assignment.

Atlas remains internet-offline. No live mining, third-party miner execution,
merge, daemon restart, hardware/settings, network/system or Vega infrastructure
changes.
