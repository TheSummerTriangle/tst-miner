# Phase 2B.3 — early-round degree locality

Based on accepted a05bd02; branch phase2b/cuda-locality. One candidate evaluated.
**Rejected as a default: two-bit degree classification regresses all three pairs.**
Existing exact-degree counting, batching and active-ID compaction remain default.

## Diagnosis and selection

`TST_CUDA_LOCALITY_PROFILE=1` records events around whole clear/count/filter
partition phases, including host submission gaps; it preserves submission batching
but adds a wait after each phase. It is separate from the old per-chunk profiler
and is disabled when that profiler is selected. These instrumented stream spans
are diagnostic, not uninstrumented benchmark timings or hardware stall counters.

| Phase, summed over eight early dense partition passes | Exact control (ms) | Two-bit candidate (ms) |
| --- | ---: | ---: |
| Clear | 42.426 | 45.829 |
| Count | 472.725 | 509.536 |
| Filter | 221.556 | 214.916 |

Dense counting dominates early rounds: first two exact-count spans 186.957 and
120.570 ms, versus filtering 80.430 and 53.161 ms. Later active-list clear/count/
filter sums were 100.437/102.137/62.057 ms for control. Profiling raises total trim
wall time to 2.421 s (control) / 2.562 s (candidate); do not use those as throughput
results. No atomic-contention or cache-miss hardware counters were collected.

Options considered against this measured phase and the allocation constraint:

- Bucketed edge organization, as in admitted Tromp mean.cu: can localize degree
  accesses, but needs additional movement, bounded bucket overflow handling and
  explicit original-ID storage. Too much layout change for this one pass.
- Warp aggregation of degree atomics: random endpoint IDs give little same-word
  reuse within a warp; grouping overhead is unlikely to help this count phase.
  Aggregating the removal counter targets the smaller filter phase instead.
- Shared-memory aggregation: random IDs span a very large node domain; per-block
  reuse is limited without first bucketing, with extra flush/collision handling.
- Tromp-style two-bit degree classification: only the exact predicate degree >= 2
  matters. Shrinking the random counter footprint 16x within existing storage was
  the smallest justified locality intervention. No new upstream code was copied;
  existing per-file GPL-2.0-or-later admission/attribution is retained.

## Candidate and controls

`TST_CUDA_LOCALITY_BITS=1` enables the candidate on SM 8.6 only (presence-based).
Unset selects the accepted exact-degree control. Existing compaction, legacy
submission and profiling controls remain available. Two-bit kernels apply only
before active-ID compaction; the later active kernels are unchanged.

Sixteen nodes share a 32-bit word. Atomic OR sets a seen-once bit; if already set,
a second atomic OR sets the seen-twice bit. Bits cannot overflow or clear adjacent
nodes. Filtering tests the second bit, exactly equivalent to degree >= 2. Dense
clears cover N/16 words, with aligned disjoint chunk ranges. The extra dependent
atomic on repeated nodes and increased word sharing can offset the smaller
footprint; the results below establish a net regression, without isolating stalls.

The original edge array/IDs, alive bytes, removal counter algorithm, work limits,
cancellation checks and allocations are unchanged. Initial compaction can reuse
the degree storage as before; active clearing then initializes every touched exact
counter. No extra large allocation or claimed VRAM saving.

## Essential validation

- Native Release build; 1228 CPU/emulation assertions pass.
- 209 native reduced assertions pass on both paths. Four seed 0/1, 10/12-bit jobs
  compare exact survivor IDs/endpoints and removed counts after every partition
  against independent exact CPU peeling, then compare CPU proof sets and the
  existing admitted reduced positive oracle. This extends the prior proof-only
  differential coverage to acyclic survivors too.
- Existing generation, queued dense count, initial compaction and queued active
  count cancellation checks pass; cancelled work yields no completion/candidates.
- Candidate memcheck (256-edge chunks): 209 assertions, zero errors/leaks.
  Racecheck/initcheck/synccheck (existing wide diagnostic chunks): 209 assertions
  each, zero errors/hazards/warnings. Reduced coverage only; nothing suppressed.
- After changing only the selector to opt-in, Release rebuild and both native
  paths pass again. Sanitized kernels are unchanged.

## Three alternating pairs

Fresh control then candidate processes per pair. Same RTX 3080 12 GB / SM 8.6,
Windows, driver 621.01, CUDA 13.5.37 and stock dynamic clocks; 350 W limit unchanged.
Both paths retain default 1/16 active compaction and 32-operation submission bound.
Profiling/population/early-compaction/legacy flags unset. Same synthetic CLI:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Idle GPU checked before each run; existing sensor/identity validation, 80 C stop,
75-second process-tree watchdog, 512 MiB reserve and 200 ms sampling plus query
overhead retained. No warmup, sweep or live mining. During measurement candidate
was enabled by default and control selected by a temporary disable flag; the
final opt-in selector above changes selection only, not either measured algorithm.

| Pair | Control trim (s) | Candidate trim (s) | Control graph (s) | Candidate graph (s) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 1.0042432 | 1.0544329 | 1.5418413 | 1.5708019 |
| 2 | 1.0307980 | 1.1049026 | 1.5807151 | 1.6246683 |
| 3 | 1.0066736 | 1.0378284 | 1.5279445 | 1.5428731 |

| Median | Control | Candidate |
| --- | ---: | ---: |
| Trimming (s) | 1.0066736 | 1.0544329 |
| Full graph, including setup/cleanup (s) | 1.5418413 | 1.5708019 |
| Throughput (graphs/s) | 0.6485752 | 0.6366175 |
| Peak sampled VRAM (MiB), every run | 6856 | 6856 |

Trim time rises **4.74%**; throughput falls **1.84%**. Each candidate is slower
than its paired control. Historical accepted baseline remains 0.6261 graphs/s,
1.597 s graph / 1.061 s trimming; contemporaneous control is the comparison here.
Small repeated set, stock boost/order noise, no sustained-throughput claim.

All six runs: 118887 survivors, 128 passes, 207770046045 work steps, zero candidates.
These full-size summaries do not establish bytewise survivor equality or positive
full-size recovery. Device payload 6982467588 bytes; combined high-water
6987938822 bytes. Sampled VRAM is a physical peak lower bound; baseline/after
0 MiB, maximum sampled benchmark temperature 37.03 C. Raw private logs retained
outside Git.

Next measured bottleneck remains scattered early dense degree counting. This pass
establishes that global two-bit packing alone does not solve it; no second
optimization attempted. Mainnet fixture, full-size positive proof recovery,
consensus, stability and release gates remain open. Atlas stayed offline; no live
mining, merge, daemon restart, system change or Vega infrastructure modification.
