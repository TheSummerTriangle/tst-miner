# Phase 2B.7 — fused filter / rebucket preparation

Base **48cf7ba**, branch `phase2b/cuda-fused`. One focused optimization:
`--fused-rebucket` / `SolverOptions::fused_rebucket` selects direct endpoint
buckets with next-partition histogram construction fused into filtering.
Existing persistent default, direct endpoint and old bucket paths remain available.

## Choice and bounds

The prior direct profile attributed 488.102 ms to prefix/scatter over eight early
partitions versus 137.245 ms for count/filter. A complete ping-pong record pipeline
would require another large buffer and a new capacity strategy. This smaller pass
removes the dense traversal that prepares rebucketing, while retaining exact
prefix ranges and checked scatter. **It does not fuse scatter into filtering or
eliminate the prefix scan.** No full-buffer pipeline redesign is claimed.

For each surviving original ID, the filter reads its opposite endpoint and
increments that destination bucket's next histogram. Stream ordering completes
all current filters before the next prefix scan; only count-array pointers swap.
The first partition still builds its histogram conventionally. Later early
partitions skip all dense histogram launches/traversals. Existing exact scan,
scatter and population/overflow checks remain. Removed IDs never enter the next
histogram; alive state and original endpoint storage remain authoritative.

Additional storage is one uint32 count per bucket: **524,288 bytes** at 29 bits,
no additional allocation, survivor list or full-size record buffer. Device payload
8,057,784,336 bytes; host+device bound 8,069,845,392, below 8 GiB. ID/node scratch
and original edges are unchanged. Counts cannot exceed 2^29; no clamping, padding
loss or approximate degree representation. Active compaction takes over unchanged.

Graph reuse resets histogram readiness after draining old work. Cancellation
invalidates cached resources as before; no partial graph completes or yields
candidates. The option requires the existing SM 8.6 bucket path; split endpoint
diagnostics are rejected with fusion because their phases do not produce the
fused histogram. Existing paths and their split diagnostics remain unchanged.
No new upstream code: existing Tromp GPL alternative and notices retained.

## Essential validation

Native Windows/CUDA 13.5.37/MSVC Release: 1275 host/emulation assertions;
400 fused native assertions covering exact partition survivors/CPU proof sets,
reduced official oracles, scan-group boundary, overflow injection, persistent
reuse and queued cancellation/fresh recovery. Existing default/direct native
paths pass 396/400 assertions. Full-size default/fused nonce-41 comparison passes
nine assertions: **132,054 exact IDs/endpoints agree**, identical retained proof,
independent official Swap verification succeeds. No search or historical fixture
substitution.

Memcheck: 400 assertions, zero errors/leaks. Racecheck: 400 assertions, zero
hazards/errors/warnings. Initcheck and synccheck: 400 assertions each, zero errors.
No suppressions; memcheck uses 256-edge chunks, the others existing wide diagnostic
chunks. Five focused CTest checks pass. No full-suite consensus pass is claimed.
Raw bounded validation logs remain outside Git in test-toolchain receipts.

## Three matched offline benchmark pairs

Same RTX 3080 12 GB / SM 8.6, Windows, driver 621.01, CUDA 13.5.37/MSVC
Release build. Stock dynamic clocks, unchanged 350 W limit/fan policy, idle check
before every process. 80°C stop, 75-second process-tree watchdog, existing 512 MiB
reserve and 60-second solver timeout. No profiler flags. A is direct endpoint,
B is fused: **A/B, B/A, A/B**. Compare against the faster existing path rather than
substituting an older control measurement.

Each process: seed 0, nonces 0–27, 29 bits, 64 rounds/128 passes, 262144 survivor
slots, 16 solution slots, 8 GiB memory and 300000000000 work bound. Command:

```text
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0 --graphs 28
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

A adds `--endpoint-locality`, B adds `--fused-rebucket`. Discard first four graphs;
measure completion 4 to completion 27: 23 graphs, nonces 4–26. Full generation,
trimming and CPU cycle search/recovery included. Same Phase 2C.1 measurement
method: monotonic observations of flushed graph JSON, query-midpoint timestamps,
100 ms requested sleep plus query cost, endpoint interpolation and trapezoidal
integration of `nvidia-smi power.draw` over the identical wall window. Gross board
power/energy only; no wall meter or idle subtraction. Sensor averaging period is
unknown. Maximum observed gaps 0.201–0.244 s; no failed/missing samples. Completion
polling contributes approximately 1–2% boundary uncertainty. Four-graph warmup
and these short runs do not establish long-term stability or confidence intervals.

| Pair | Mode | Window (s) / graphs | Graphs/s | Mean W | Graphs/J | Peak MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | Direct | 26.9410 / 23 | 0.85372 | 242.34 | 0.003523 | 7882 |
| 1 | Fused | 28.2914 / 23 | 0.81297 | 247.84 | 0.003280 | 7882 |
| 2 | Fused | 28.4126 / 23 | 0.80950 | 247.08 | 0.003276 | 7882 |
| 2 | Direct | 26.8519 / 23 | 0.85655 | 246.64 | 0.003473 | 7882 |
| 3 | Direct | 26.8608 / 23 | 0.85627 | 246.94 | 0.003468 | 7882 |
| 3 | Fused | 28.4173 / 23 | 0.80937 | 249.28 | 0.003247 | 7882 |

All six exit 0; **168/168 completed graphs**, matching work/survivor/pass/candidate
summaries across each nonce, no candidates, overflow or limit hit. Exact equality
is established separately by native differentials, not inferred from counts.
Maximum sampled temperature 50.94°C. VRAM returns to 0 MiB; peaks are sampled
lower bounds. Board clocks remain dynamic; thermal/order effects are not removed.
Solver-internal GPS agrees within about 0.5% with observed-window rates.
[Machine-readable receipt](../benchmarks/phase2b7-fused.json) retains each result;
raw stdout, telemetry and bounded scripts remain private toolchain receipts.

## Decision and consensus limits

**Retain opt-in; no default change.** Aggregate 69 measured graphs per mode:
direct 0.85551 graphs/s, 245.30 W, 0.003488 graphs/J; fused 0.81061 graphs/s,
248.07 W, 0.003268 graphs/J. Fusion regresses throughput in every pair and offers
no measured memory advantage. Median GPS is 0.85627 direct / 0.80950 fused.
The previously accepted persistent default remains 0.8095 graphs/s at 224.3 W
from Phase 2C.1, not a new contemporaneous measurement.

The removed traversal does not compensate for opposite-endpoint gathers and
per-survivor global histogram atomics in this design. That is a plausible
explanation, not isolated profiler attribution. No further variant or tuning sweep
was attempted. Prefix/scatter remains unchanged; this result does not assess a
complete fused scatter/ping-pong architecture.

The strongest existing RTX 3080 exact-XWP published figure remains **15.5 G/s at
350 W**, [Coin Blooms' RTX 3080 Vision OC 10 GB review](https://coinblooms.com/rtx-3080-mining-hash-rate-review/).
It explicitly labels Swap Cuckaroo29s, but lacks miner/version, trustworthy graph
counters, yield and measurement window; its publication/prose timing is unclear
and its GPU is 10 GB rather than our 12 GB. It is an indicative competitor claim,
not independently verified completed GPS or a controlled speed ratio. Research
is retained in [Phase 2C.1](COMPETITIVE-BASELINE.md), not repeated here.

Historical mainnet fixture gate remains **OPEN**. The synthetic nonce-41 proof is
not a historical mainnet fixture or release qualification. No live mining,
third-party binary execution, Atlas networking, daemon restart, tuning, system
change, merge or Vega modification. This pass stops after commit and push.
