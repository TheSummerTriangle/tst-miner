# Phase 2B.5 — bounded bucketed CUDA trimming

Based on 3638ca7; branch phase2b/cuda-bucketed. One prototype, no second tuning
pass. **Rejected as default: slower in all three alternating steady-state pairs.**
Persistent exact-degree/active-compaction control remains default; two-bit degree
classification remains disabled. `--bucketed` or `SolverOptions::bucketed_trimming`
selects the explicit SM 8.6 prototype. Other devices reject that option; ordinary
control behavior is retained. No mining/network path is added.

## Implementation and bounds

Tromp's admitted `mean.cu::Round` groups endpoints by high node bits and counts
low bits in shared memory before filtering. This prototype adapts that structure
with exact 32-bit shared counters for 4096 nodes per bucket. It does not reuse the
upstream padded buckets, clamped writes or zero-edge sentinel. Per-file GPL
admission/attribution is retained in third_party/README.md and docs/UPSTREAM.md.

Before active compaction, each partition uses:

1. A live-edge histogram in a small bucket-count array (512 KiB at 29 bits).
2. A two-level exclusive prefix scan and original-ID scatter. Each bucket owns
   exactly `[offset[b], offset[b+1])`, bounded by N total ID slots. Reservations
   outside that range set an overflow flag and never write a truncated record.
3. One 256-thread block per bucket: clear a 16 KiB shared degree table, count all
   bucket edges with shared atomics, synchronize, and remove degree-one edges.
   One global removal-counter atomic per nonempty-removal block replaces the
   scattered degree atomics and per-edge removal atomics.

The existing 4N-byte degree allocation becomes ID scratch until active compaction.
Endpoints stay in their original array; edge zero and node zero remain valid.
Each pass rebuilds the bucket layout; after compaction the accepted active-ID path
is unchanged. The ID-only layout avoids another large endpoint buffer, but requires
random endpoint gathers during bucket counting/filtering.

Only counts, N-bounded offsets, scan-group prefixes and total/overflow status add
storage: **1,050,636 bytes at 29 bits**, inside the existing degree allocation's
expanded bound. Five allocations remain; persistent reuse/reset, memory preflight,
512 MiB device reserve, work limits, submission bounds and stop checks remain.
Device payload: control 6,982,467,588; bucket 6,983,518,224 bytes. Kernel writes are
bounded, scatter overflow is checked before filtering, bucket population/range
mismatch is checked during filtering, and errors discard the graph/cache. No
silent edge clipping or spill allocation. An adversarial single bucket can hold
at most N IDs; capacity is exact rather than probabilistically padded.

The existing logical clear/count/filter work accounting still charges three N
steps per partition; it is not a hardware instruction/memory-transaction count.
The clear phase now builds the histogram, count phase scans/scatters, and filter
phase performs combined shared counting/filtering. Phase profiling reflects those
new meanings; legacy per-chunk profiling does not instrument bucket operations.

## Correctness and focused checks

Native Release build on the existing CUDA 13.5.37 / MSVC toolchain:

- 1272 host/emulation assertions and five focused CTest checks pass, including a
  new always-offline synthetic-positive regression. Historical fixture test is
  unchanged and remains open; the full CTest suite is not claimed to pass.
- 394 control / 398 bucket native assertions pass. Exact IDs/endpoints and removed
  populations match independent CPU peeling after every partition on seed 0/1,
  10/12/14-bit graphs. CPU proof sets match; admitted reduced official oracles
  cover 10/12-bit proofs. 14-bit checks use the CPU reference and topology validator.
- Reuse/resize, queued cancellation/fresh recovery and resource cleanup pass.
  An intentionally repeated scatter tail exceeds exact bucket capacity, returns
  a driver error and cleans up. A 21-bit two-pass test crosses a populated prefix
  scan-group boundary and compares removal counts with independent CPU peeling;
  its explicit survivor cap stops recovery before DFS.
- Memcheck (256-edge chunks), racecheck/initcheck/synccheck (wide diagnostic
  chunks) pass 398 assertions each. Zero errors/hazards/warnings, zero memcheck
  leaks, no suppression. All include the 21-bit group-boundary and overflow test;
  no full-size sanitizer claim.
- `tst-cuda-solver-tests --native-full --run` runs seed 0, nonce 41 on both paths
  with the 8 GiB / 300 billion logical-step bounds under the external watchdog.
  **132,054 exact final survivors agree**, and both recover exactly the retained
  32-edge proof in benchmarks/phase2b4-synthetic-positive.txt. Official Swap code
  accepts the recovered proof. Nine full-size assertions pass. No proof search.

Native tests require an idle GPU and the existing supervised harness; they are
explicit opt-in commands, not automatic CTest GPU workloads.

## Three alternating steady-state pairs

Same RTX 3080 12 GB / SM 8.6, Windows, driver 621.01, stock dynamic clocks and
unchanged 350 W power limit. Each pair runs a fresh control process followed by a
fresh bucket process, three consecutive graphs (seed 0, nonces 0/1/2) per process:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0 --graphs 3
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Candidate adds `--bucketed`. Persistence/compaction enabled; two-bit, legacy,
early-compaction and profiler flags unset. Steady metrics exclude each process's
cold graph and final release: two completed graphs divided by their summed solve
wall time. Idle check before every process; 75-second process-tree watchdog,
80 C stop, 512 MiB reserve and 200 ms sampling plus query cost. Physical sampled
peaks are lower bounds. No extra warmup, sweep or live mining.

| Pair | Control graph (s) | Bucket graph (s) | Control trim (s) | Bucket trim (s) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 1.235939 | 1.279307 | 1.038583 | 1.076329 |
| 2 | 1.244947 | 1.267821 | 1.042161 | 1.074205 |
| 3 | 1.215531 | 1.265968 | 1.019400 | 1.066141 |

| Median | Control | Bucket |
| --- | ---: | ---: |
| Steady graphs/s | 0.809102 | 0.788755 |
| Steady graph (s) | 1.235939 | 1.267821 |
| Steady trimming (s) | 1.038583 | 1.074205 |
| Peak sampled VRAM (MiB), every process | 6856 | 6858 |

Throughput regresses **2.51%**, trimming rises **3.43%**. All nine matched graph
summaries agree on work, survivors, 128 passes and zero candidates. No benchmark
limit hit. Baseline/after VRAM is 0 MiB; maximum sampled benchmark temperature
43.91 C. Exact survivor equality is established by the dedicated differentials,
not inferred from matching benchmark counts. Short pairs include stock boost/order
noise and do not establish sustained performance. Historical 0.8108 graphs/s is
consistent with the contemporaneous control, not substituted for it.

A separate instrumented bucket graph reports eight early partition phase sums:
histogram **55.042 ms**, prefix/scatter **247.661 ms**, shared count/filter
**479.032 ms**. Later active clear/count/filter sums are 100.401/102.474/62.528 ms.
These stream event spans include host submission gaps and added waits; they are
not uninstrumented throughput timings or stall/cache-miss counters. The largest
measured prototype phase is now bucket-local count/filter, which includes random
original-endpoint gathers plus shared atomics. Their individual costs are not
isolated. The default control's measured early degree-count bottleneck remains;
this ID-only bucket organization does not improve the complete trim pipeline.

[Machine-readable receipt](../benchmarks/phase2b5-bucketed.json) retains pair,
correctness and diagnostic summaries; raw private logs stay outside Git. Mainnet
fixture, consensus acceptance, stability and release gates remain open. No Atlas
operations, live mining, merge, daemon restart, system/settings changes or Vega
modifications. Commit/push and stop; no further optimization authorized.
