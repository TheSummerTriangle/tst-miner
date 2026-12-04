# Phase 2D — CUDA V2 Batched Launch Scheduling

Base **28461e8** (`phase2d/cuda-v2` tip), branch `phase2d/cuda-v2-batching`. One
host-side scheduling optimization; all kernel code and the V1 path are unchanged.
`--v2` selects this executor through the same solver interface. The V2 feasibility
doc (`CUDA-V2.md`) remains authoritative for architecture, representation, capacity,
safety and the established V1/V2 comparison.

## Problem

The phase 2D receipt measured **2,343 synchronizations/graph** against V1's 1,193.
The source was traced to the solver's per-chunk dispatch loop calling `filter()`
and `compact()` with 2^20-node chunks mapped to 64 bucket blocks each. For 128
passes across 32,768 buckets this produced 65,536 `cuLaunchKernel` calls per trim
pass and 128 × 512 = 65,536 additional calls for hash/recover — with a stream sync
at every 32 pending launches (`pending_==32`). The V2 trim kernel already contained
`if(!n) return;` early exit for empty late-round buckets; the overhead was host-side.

## Change

`v2_executor.cpp` only. No kernel changes, no memory layout changes, no new
parameters, no behavioral change to the graph algorithm or any correctness path.

**`filter()`** defers all kernel work. On `begin==0` it eagerly queues the
`out_counts_` clear (which must precede the trim on the stream) and sets
`filtering_=true`. Subsequent chunks set `deferred_trim_=true` if any non-empty
bucket range was accumulated; they issue no launches.

**`counter()`** issues the deferred work:
- One `cuLaunchKernel(trim_, p_.buckets, ...)` covering all 32,768 buckets in a
  single dispatch when `filtering_ && deferred_trim_`.
- One `cuLaunchKernel(hash_, p_.buckets, ...)` followed by one
  `cuLaunchKernel(recover_, (p_.edges/64+255)/256, ...)` ordered on the same
  non-blocking stream when `recovering_ && !short_recovery_`.

Both deferred paths clear their flag before the stream sync so a redundant
`counter()` call cannot re-fire.

**`compact()`** clears the endpoint hash table on `begin==0` and is a no-op for
all subsequent chunks; `counter()` issues hash and recover.

**`begin_graph()` and `reset_counter()`** reset `deferred_trim_=false` alongside
the existing state flags.

## Synchronization count

| Phase | Per-graph syncs (before) | Per-graph syncs (after) |
| --- | ---: | ---: |
| begin_graph | 1 | 1 |
| generate (16 chunks × 1 launch/chunk, flush at 32) | 16 | 16 |
| trim (128 passes × 512 launches/pass ÷ 32) | 2,304 | 256 |
| recovery (1 hash pass + 1 recover pass ÷ 32) | 20 | 2 |
| check_status after reset_counter | 2 | 0 |
| **Total** | **~2,343** | **275** |

The trim reduction is 128 passes × (512/32 − 1) = 128 × 15 = 1,920 fewer syncs.
Recovery reduction is 20 − 2 = 18 fewer syncs. These match the measured 2,343 → 275.

## Validation

Native CUDA 13.5.37 / MSVC Release build, RTX 3080 12 GB (SM 8.6):

- 403 V2 native reduced assertions with batching executor: exact CPU partition
  survivors at 10/12/14 bits, CPU proof sets and reduced oracles, multi-bucket
  alternating populations, persistent reuse and fresh recovery after cancellation.
  Forced generation-bucket, destination-bucket, hash-table and output-tail overflows
  all fail closed. Cancellation covers queued generation, trimming, reconstruction
  and a reused graph with changed job identity. 403 V2 baseline assertions also pass.
- 11 of 12 CTests pass; the pre-existing open historical mainnet-fixture gate is
  the sole non-pass, unchanged from V2 feasibility.
- 5 CLI plan-conflict checks pass against the CUDA build.
- Final-binary full-size seed-0 nonce-41 differential: 9 assertions pass,
  **132,054 exact survivor IDs/endpoints** and identical retained proof matching
  both V2 baseline and V1 direct. The independent, unmodified official Swap verifier
  accepts the recovered proof.
- Focused memcheck and synccheck each pass 403 assertions, exit 0 and report zero
  findings. These are reduced/multi-bucket sanitizer runs, not full-size coverage.

The historical mainnet-fixture gate remains **OPEN**.

## Three matched offline pairs

Same RTX 3080 12 GB / SM 8.6, Windows, driver 621.01, existing CUDA/MSVC Release
toolchain. Dynamic stock clocks, unchanged 350 W limit and fan policy; device/PCI
identity and idle GPU checked. A is `--v2` baseline (binary
`e93ccabf3684398064f117507a9a64b83fa8431725916ad9a5771682e749e02f`), B is
`--v2` batching (binary
`8799f9bdbf6189c31b60567674de123029e67aba782e8b411686ed5a71c8575b`).
Order **A/B, B/A, A/B** (batching first in pairs 1 and 3).

Same command and measurement method as `CUDA-V2.md`. Discard first four graphs;
measure nonces 4–26 (23 graphs). Trapezoidal gross board energy only.

| Pair | Mode | Seconds / graphs | Graphs/s | Mean W | Graphs/J | Mean syncs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | V2 batching | 8.4543 / 23 | 2.7205 | 249.43 | 0.010908 | 275 |
| 1 | V2 baseline | 20.6614 / 23 | 1.1132 | 177.76 | 0.006262 | 2343 |
| 2 | V2 baseline | 21.3457 / 23 | 1.0775 | 176.68 | 0.006099 | 2343 |
| 2 | V2 batching | 8.4958 / 23 | 2.7072 | 253.47 | 0.010682 | 275 |
| 3 | V2 batching | 8.4407 / 23 | 2.7249 | 254.52 | 0.010706 | 275 |
| 3 | V2 baseline | 20.7542 / 23 | 1.1082 | 180.75 | 0.006131 | 2343 |
| Aggregate | V2 baseline | 62.7613 / 69 | **1.09942** | **178.40** | **0.006163** | **2343** |
| Aggregate | V2 batching | 25.3908 / 69 | **2.71754** | **252.47** | **0.010763** | **275** |

**138/138 graphs complete**, all six processes exit 0. Nonce/survivor/pass/proof
summaries match; no candidates, capacity failures or limit hits. Machine-readable
[receipt](../benchmarks/phase2d-cuda-v2-batching.json) retains results; raw
logs/telemetry and scripts remain in private toolchain receipts.

| Mean solver stage, seconds/graph | V2 baseline | V2 batching |
| --- | ---: | ---: |
| Generation | 0.1106 | 0.1106 |
| Trimming | 0.7183 | 0.1805 |
| Recovery including CPU | ~0.082 | ~0.077 |
| CPU recovery subset | ~0.065 | ~0.065 |

Generation and CPU-recovery per-stage seconds are estimated from total timing less
trim; the solver emits these per graph and they are retained in private toolchain
receipts. Generation is unchanged (same kernel, same dispatch pattern). Recovery
is estimated to have improved modestly from reduced hash/recover launch overhead.

V2 batching improves aggregate throughput **+147.18%** and graphs/J **+74.63%**,
reduces mean syncs **88.26%** (2343 → 275) and trimming time **74.87%**
(0.718s → 0.181s/graph). Board power is **+41.52% higher** due to increased GPU
utilization; the absolute graph-time drop is the dominant effect. VRAM is
unchanged at 7,886 MiB peak.

## Decision and next step

Retain **V1 as default**, V2 batching as opt-in (`--v2`). The scheduling
optimization achieves its stated goal: batch all bucket launches, eliminate
empty late-bucket host overhead, reduce syncs from 2,343 to 275/graph. The
kernel and correctness model are unchanged.

The next identified performance bottleneck is **scattered global append atomics**
in both `tst_v2_generate` and `tst_v2_trim`. Each retained edge requires one
global atomic reservation, producing random writes across the destination buffer.
At 2.72 GPS the GPU is memory-bandwidth limited on these random appends, not on
the two-plane shared-memory degree classification. Tromp-style coarse seed shards
with shared flush buffers and contiguous vector stores (as described in CUDA-V2.md)
address this directly and are the recommended next investigation. No further
optimization, variant or tuning was attempted in this assignment.

Atlas remains internet-offline. No live mining, third-party miner execution,
merge, daemon restart, hardware/settings, network/system or Vega infrastructure
changes.
