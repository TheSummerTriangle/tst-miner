# Phase 2B.4 — persistent CUDA resources and offline batches

Accepted base 0e2d6b6; branch phase2b/cuda-persistent. One resource-reuse pass;
no kernel/peeling optimization. Regressed two-bit classification remains disabled.

## Resources and isolation

A solver instance retains its primary context reference, five bounded device
buffers, loaded module, stream and optional diagnostic events between successful
same-size graphs. No additional device allocation. `TST_CUDA_NO_PERSISTENCE=1`
(presence-based), or `SolverOptions::reuse_resources=false`, selects per-graph
construction/destruction. Device and capacity changes require reallocation.

Every graph drains pending work and resets active-list interpretation, population,
partition, filter state and diagnostic counters. Generation overwrites every
endpoint/alive byte; each degree phase clears its required counters. Counter resets
and stream order remain unchanged. IDs and CPU proof verification are unchanged.
A graph has its own result, identity, limits and stop token. Partial/cancelled/error
work discards the cache; stale cancellation clears candidates/completion. Overlapping
calls on one instance fail closed instead of sharing buffers. Memory/work preflight
still precedes GPU work, and cached graphs recheck the free-device reserve.

Executor destruction drains under the owning context before buffer destruction.
`release_resources()` explicitly frees the cache and reports cleanup errors; the
ordinary destructor also drains/frees it. Buffers intentionally remain allocated
between successful solves until release, resize, failure or destruction.

The offline CLI adds `--graphs 1..128` for consecutive nonces and optional
`--stop-after-proof`. Nonce overflow is rejected. Timeout covers the whole batch;
work/memory/solution limits apply per graph. Each graph prints a JSON record; a
multi-graph invocation adds a summary. Single-graph elapsed time includes final
release, retaining the old measurement boundary. No mining/network path is added.

## Three alternating pairs

Fresh control then persistent process per pair; each executes seed 0, nonces
0/1/2, 29 bits, 64 rounds, survivor capacity 262144, 16 solution slots. Identical
exact-degree/compaction/batching defaults; diagnostic/early/legacy flags unset.
Same RTX 3080 12 GB / SM 8.6, Windows, CUDA 13.5.37 and driver 621.01. Stock dynamic
clocks, 350 W limit unchanged. CLI:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0 --graphs 3
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Each process has one cold graph and two subsequent graphs. Steady rate is two
completed graphs divided by their summed solve wall times; it excludes cold setup
and final cache release. Batch rate includes cold setup, output and final release.
Cold-start interval excludes teardown on both paths. Final summary calls this
`cold_start_seconds`; benchmark logs also contain per-graph teardown for deriving
that same boundary. No warmup/sweep. Existing idle checks, identity/sensors, 80 C
thermal stop, 75-second process-tree watchdog, 512 MiB reserve and 200 ms sampling
plus query overhead retained. Sampled physical peaks are lower bounds.

| Pair | Control steady graph (s) | Persistent steady graph (s) | Control steady trim (s) | Persistent steady trim (s) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 1.5324343 | 1.2072306 | 1.0149340 | 1.0165054 |
| 2 | 1.5729371 | 1.2480590 | 1.0536407 | 1.0489396 |
| 3 | 1.5667484 | 1.2333347 | 1.0421594 | 1.0290947 |

| Median across pairs | Control | Persistent |
| --- | ---: | ---: |
| Steady throughput (graphs/s) | 0.6382646 | 0.8108099 |
| Steady graph (s) | 1.5667484 | 1.2333347 |
| Steady trimming (s) | 1.0421594 | 1.0290947 |
| Cold initialization + first graph, excluding teardown (s) | 1.4978717 | 1.5218119 |
| Batch throughput, including final release (graphs/s) | 0.6387553 | 0.7345295 |
| Peak sampled VRAM (MiB), every process | 6856 | 6856 |

Steady throughput improves **27.0%**, graph time falls **21.3%**; every persistent
pair improves. Retain persistence enabled. No demonstrated cold-start improvement
or trimming optimization. Cold timings/trim variation include boost/order noise;
three short pairs are not broad confidence intervals or sustained mining results.
Historical matched control was 0.6486 graphs/s / 1.5418 s, not substituted for
contemporaneous controls. Persistent final release median 0.0691674 s.

Median host wall measurements over the six subsequent graphs per path:

| Operation | Control (ms/graph) | Persistent (ms/graph) |
| --- | ---: | ---: |
| Context/session construction | 59.7930 | 0 |
| Five device allocations | 22.9301 | 0 |
| Executor/module/stream initialization + graph reset | 147.6233 | 0.0042 |
| Per-graph resource teardown | 77.0745 | 0 (deferred to batch end) |
| Transfers, host call spans | 2.5789 | 2.7272 |
| Synchronization waits | 1031.0918 | 1022.7777 |

Synchronization includes GPU kernel execution, not purely removable overhead.
Transfer timing includes synchronous counter/survivor copies and asynchronous
ID-copy submission; completion of the latter is charged to synchronization.
These spans overlap the existing generation/trim/recovery timers; do not add them
as disjoint stages. Both paths perform 132 transfers / 1177 stream waits per
measured graph. Dense GPU counter clearing stays inside trimming.

All nine matched graph pairs agree on work steps, survivor populations, passes and
candidates. Every graph completes 128 passes. Device payload remains 6982467588
bytes; maximum accounted combined payload in these pairs is 6988322186 bytes
(variable host survivor storage). Baseline/after VRAM 0 MiB, peak temperature
39.75 C. Next measured cost remains early dense degree counting inside trimming;
no second optimization attempted.

## Full-size proof recovery

Bounded seed-0 batch starts at nonce 3, after the three already measured nonces;
maximum 128 graphs, stop after first proof, same limits except a 240-second batch
deadline and 255-second supervised watchdog. **39/39 graphs completed (nonces
3..41), one 32-edge proof recovered at nonce 41.** Batch wall 48.4633258 s,
including final release; sampled peak 6856 MiB / 46.25 C, before/after 0 MiB.

[Retained synthetic proof](../benchmarks/phase2b4-synthetic-positive.txt) contains
pre_pow hex, decimal nonce, 32 decimal edges, difficulty 1 on four lines. It is
produced by `solver::synthetic_job(0,41,{29})`, not a historical block. The unchanged
admitted official Swap verifier at 32dd8f1755cb4a602909f4979ebd5a5caf637855
accepts it and matches its cycle hash through the independent test adapter:

```
tst-consensus-tests --synthetic-proof benchmarks/phase2b4-synthetic-positive.txt
```

Seven positive/hash/mutation/difficulty assertions pass. The new explicit
synthetic mode never changes the authoritative fixture test/path. This establishes
one full-size GPU recovery, not historical consensus acceptance or mainnet work.

No batch graph hits a solver limit: maximum survivors 133568 < 262144, maximum
work 207770176289 < 300000000000, maximum solutions 1 < 16. Peeling 64 rounds
preserves cycles; remaining tails cost recovery work. Survivor overflow, work,
solution or deadline limits can stop recovery and miss further candidates; they
remain explicit partial/error outcomes, never silently successful truncation.
Stopping after nonce 41 intentionally leaves later nonces unsearched; no claim of
exhaustive proof recovery across the full requested range.

## Essential validation and boundary

Native Release build; 1270 host/emulation assertions pass. Focused CTest interface,
embedding, host pipeline and help checks pass. Invalid batch count/nonce overflow
checks pass; native reduced two-graph CLI reports reuse and separate cold/steady
metrics. 220 native assertions pass on both resource paths: exact per-partition
survivor IDs/endpoints, CPU proof sets and reduced oracle, reuse/resize, queued
reused cancellation, fresh identity/positive after cancellation, cleanup. Host
checks additionally cover pre-cancel, reduced budgets, overlapping calls and
explicit cached cleanup-error reporting.

All four focused persistent native sanitizer checks pass 220 assertions each:
memcheck with 256-edge chunks, zero errors/leaks; racecheck/initcheck/synccheck with
existing wide diagnostic chunks, zero hazards/errors/warnings. No new kernel or
suppression. Later edits clarify the cold summary and discard cached resources on context
cleanup errors. Host fault injection and native memcheck pass again on the final
source; the other three checks cover the same normal resource path and kernels. Raw private logs stay outside
Git. Historical mainnet fixture, consensus acceptance, stability and release gates
remain open. Atlas remained offline; no live mining, merge, system/settings change,
daemon restart or Vega infrastructure modification.
