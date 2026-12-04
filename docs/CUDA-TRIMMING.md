# Phase 2B.1 — bounded trimming submission batches

Based on 8ebdeb9, branch phase2b/cuda-trimming. No main merge or mainnet
qualification. RTX 3080 12 GB, SM 8.6; existing Phase 2A toolchain/settings.

## Diagnosis and one optimization

Baseline trimming schedules 128 partition passes × 512 chunks × 3 operations
(clear, count, filter): 196608 host waits, plus counter boundaries. Optional
`TST_CUDA_PROFILE=1` records CUDA events around one chunk per 512 operations,
forcing the legacy submission path. An idle full-size profile measured 3.8967952 s
trimming and 65536 operations of each kind. 128 samples per kind totaled
2.29843 ms clear, 3.33229 ms count and 2.66234 ms filter (~18/26/21 us per sample).
These are sampled stream event spans with instrumentation/enqueue effects, not
Nsight hardware counters or precise extrapolated aggregate GPU execution times.
The repeated uninstrumented A/B comparison below establishes optimization impact.

The contiguous alive-byte/edge scans are coalesced; dense degree-array endpoint
updates/readbacks are scattered. Exact global degree atomics and a shared global
removed counter can contend, especially early. All rounds still scan the original
edge range after most edges die. No hardware atomic-contention counters were
collected, so contention is a structural concern, not a measured dominant stall.
The unnecessarily frequent host waits are the low-risk intervention for this pass.

SM 8.6 now batches at most 32 clear/count/filter submissions on the same stream.
Stream ordering preserves clear→count→filter dependencies. Counter boundaries
explicitly synchronize before pageable host copies; reset, generation and final
compaction retain synchronization. Cancellation checks still occur between
submissions; destruction drains the bounded pending batch before freeing buffers
and records asynchronous cleanup errors. No kernel, graph semantics, trim count,
allocation layout or payload budget changed. Other devices retain per-call waits.
Set `TST_CUDA_LEGACY_TRIM=1` to select the original per-operation path; unset to
select SM 8.6 batching. Environment flags are presence-based. Profiling always
forces legacy behavior and must be unset for performance runs.

Reviewed admitted pinned Tromp mean.cu at
558528250f981e900e9d1b1d3fd87a741a54e6e5: bucket-organized edges, bucket-local
shared two-bit counters and shrinking active edge sets reduce scattered traffic
and repeated scans. Existing GPL-2.0-or-later admission and attribution apply;
no new upstream code copied. Implementing that layout now would require new
bounded bucket-overflow handling and ID-preserving compaction. No GGM3 import.

## Validation

Native tests use deterministic seed 0/1 jobs at 10/12 bits, compare complete proof
sets with CPU reference and validate positives with the admitted reduced oracle.
Default 256-edge test chunks exercise repeated batches and cross-phase ordering;
cancellation covers completed generation and queued count work. Test-only
`TST_CUDA_TEST_WIDE_CHUNKS=1` uses production-sized chunks for expensive sanitizer
tools; cross-phase dependencies and pending-work cancellation remain exercised.
The 64- and 256-edge racecheck attempts reached the unchanged 30-second test
deadline with zero displayed hazards; these incomplete runs are not passes.
The test now diagnoses incomplete/deadline work separately from proof mismatch.

## Reproduction and limits

Same synthetic seed 0, nonce 0, 29 bits, 64 rounds, 262144 survivor capacity and
16 solution slots as Phase 2A. CLI:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Three original/batched pairs alternate in that order, with profiling unset, in
fresh CLI processes. No warmup or parameter sweep. Existing 75-second process-tree
watchdog, 80 C thermal stop, sensor/identity checks and 200 ms sampling plus query
overhead are reused. 8 GiB combined payload limit and 512 MiB device reserve
unchanged. GPU must be idle before each process. VRAM figures are sampled physical
high-water lower bounds, not exact peaks. Solver time includes setup/cleanup.
No driver, power-limit, clock, voltage, TDR, network or daemon changes.

Initial profiling attempt was refused by the VRAM reserve guard while unrelated
Strata occupied the GPU. Operator subsequently made it idle; no competing process
was stopped by this task. Private raw stdout/stderr/monitoring logs remain outside
Git; this receipt contains synthetic data only.

Authoritative mainnet fixture/consensus acceptance remains open. No live mining,
public pool connection, daemon restart or Vega infrastructure changes.

## Results

Native Release build and 1228 host/emulation assertions pass. Fifteen native
assertions pass for both paths. Memcheck with 256-edge diagnostic chunks passes
with zero errors/leaks. Racecheck, initcheck and synccheck with production-sized
chunks pass all fifteen assertions with zero errors/hazards/warnings. Kernels
are unchanged; this validates stream ordering and cancellation/resource cleanup.
Sanitizer success is reduced-graph coverage, not full-size instrumentation.

| Pair | Original trimming (s) | Batched trimming (s) | Original graph (s) | Batched graph (s) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 3.8557581 | 2.8737922 | 4.4269916 | 3.3863785 |
| 2 | 3.6852787 | 2.6693773 | 4.2476282 | 3.1858536 |
| 3 | 3.8205269 | 2.6901175 | 4.3288528 | 3.2054419 |

| Median measurement | Original | Batched |
| --- | ---: | ---: |
| Trimming (s) | 3.8205269 | 2.6901175 |
| Graph execution (s) | 4.3288528 | 3.2054419 |
| Graphs/s | 0.2310081 | 0.3119695 |
| Generation (s) | 0.1287840 | 0.1285567 |
| CPU recovery (s) | 0.0677059 | 0.0532123 |

Median trimming speedup **1.420×**, time reduction **29.6%**.
The 2× stretch target was not achieved. Every batched result beats every original
result in this small set; three pairs establish a repeatable local improvement,
not a broad confidence interval. The historical 4.194 s Phase 2A trimming figure
is retained but not used instead of this contemporaneous original-path control.

Both paths produced 118887 survivors, 128 trim passes, 207233175133 work steps
and zero candidates on every full-size run. These are matching summaries, not
full-size survivor-set equality or positive-mainnet-proof qualification.
Device payload remains 6982467588 bytes; combined payload high-water 6987938822.
Maximum sampled VRAM was 6865 MiB for both paths (individual samples 6856–6865),
versus historical 6856 MiB. Baseline/after memory was 0 MiB throughout. Peak
sampled temperature was 40.31 C. Driver remained 621.01 and power limit 350 W;
stock dynamic clocks moved from idle P8 to P2 during the sequence. No clock or
power controls were written. Alternating runs reduce, but do not eliminate,
thermal/boost/order effects; this is a bounded feasibility comparison.

Conclusion: per-chunk waits are a confirmed material bottleneck, but not the
sole or demonstrated dominant remaining cost. Batching removes most explicit
waits while retaining all launches and full-range scans. Recommended next pass:
profile and compact the active edge/ID list after early peeling rounds, so late
rounds avoid scanning 2^29 dead/live slots and issuing full-range kernels.
Preserve exact original IDs and bounded overflow behavior before considering
Tromp-style bucket-local counters. That follow-up is not implemented or authorized
by this completed pass.
