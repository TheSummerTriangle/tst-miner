# Phase 2B.2 — active-edge compaction

Branch phase2b/cuda-compaction, based on accepted 0a0a372. One focused pass;
no merge. Same RTX 3080 12 GB / SM 8.6 / Windows / CUDA toolchain as Phase 2B.1.

## Population and threshold selection

`TST_CUDA_POPULATION=1` logs remaining edges after each complete two-partition
round using the already-read removal counters; no new per-round GPU readback.
Control and both candidate thresholds produced identical populations for all 64
rounds. Selected checkpoints:

| Round | Live edges |
| --- | ---: |
| 1 | 159003849 |
| 2 | 62666529 |
| 3 | 33830562 |
| 4 | 21256109 |
| 8 | 6434005 |
| 16 | 1796541 |
| 32 | 474760 |
| 48 | 213684 |
| 64 | 118887 |

Only two threshold candidates were evaluated, one synthetic graph each with
population logging (selection trials, not repeated benchmark statistics):

| Switch threshold | First eligible round | Trimming | Full graph | Initial transition |
| --- | ---: | ---: | ---: | ---: |
| 1/16 (default) | 4 | 1.5175751 s | 2.0387074 s | 0.0092005 s |
| 1/8 | 2 | 1.4920141 s | 2.0668132 s | 0.0116422 s |

The 1/8 trial's small trim advantage did not improve total time. Retained the
conservative 1/16 threshold: smaller initial list and lower transition cost.
These isolated trials do not establish a statistically optimal threshold.

## Implementation and bounds

SM 8.6 switches once live edges fit the chosen threshold. The existing 4N-byte
degree array stages the original 32-bit edge IDs, using one atomic reservation
per nonempty warp. A count/capacity validation precedes copying those IDs into
the existing N-byte alive allocation. That allocation becomes two disjoint ID
lists, each of capacity N/8. Original endpoint storage is never overwritten.
No extra device allocation, pinned allocation or full-size host copy is added.

Later clear/count/filter kernels traverse the active IDs. Atomic exchange clears
only touched degree entries safely when endpoints repeat; count increments exact
degrees. Filtering emits retained IDs into the other list using warp-aggregated
reservations, fusing repeated compaction into the filter. At most one ID is
written per input ID, so output is bounded by the established capacity. Lists
swap only at the existing synchronized partition counter boundary. Final GPU
recovery gathers endpoints and original IDs into the existing bounded survivor
buffer; CPU sorting/search and independent proof verification stay unchanged.

The initial transition uses bounded launches with stop checks, validates the
packed population, and charges N additional work steps before packing. Subsequent
work accounting conservatively retains the original dense upper bound. Initial
staging/copy completes before the allocation's interpretation changes. Pending
work drains before buffer destruction, including cancellation/errors. Existing
32-operation submission bound, memory reserve and cleanup checks remain.

Environment switches (presence-based):

- `TST_CUDA_NO_COMPACTION=1`: selectable Phase 2B.1 batched dense control.
- Unset: enable compaction on SM 8.6; other devices retain the prior path.
- `TST_CUDA_COMPACT_EARLY=1`: use 1/8 instead of default 1/16.
- `TST_CUDA_POPULATION=1`: per-round population diagnostics; unset in final pairs.

For old sampled event profiling use NO_COMPACTION as well as TST_CUDA_PROFILE;
active-list operations are not included in the old dense-operation samples.
New compaction kernels/glue are original project code; existing admitted Tromp
algorithm attribution/license notices remain. No GGM3 or new upstream code import.

## Essential validation

- Native Release build and 1228 CPU/emulated assertions pass.
- Seventeen native assertions pass on both paths. Four deterministic jobs
  (seed 0/1 at 10/12 bits) match CPU proof sets, including the known positive
  checked by the admitted reduced oracle. Final survivor IDs/endpoints retain
  the existing bounds/duplicate checks in CPU recovery.
- Cancellation tests cover completed generation, queued dense count work,
  completed initial compaction, and queued active-list count work. On a control
  executor with no transition the latter cases instead require normal completion.
- Memcheck with 256-edge chunks: 17 assertions, zero errors, zero allocations leaked.
  Racecheck/initcheck/synccheck with production-sized diagnostic chunks: 17
  assertions each, zero errors/hazards/warnings. Non-warp-aligned active tails
  exercise ballot/shuffle handling. No sanitizer finding was suppressed.
- All 64 round populations match control in the selection trials. All six
  full-size benchmark runs complete with 118887 survivors, 128 trim passes,
  zero candidates. These are population equality checks, not bytewise full-size
  survivor-set comparison or an authoritative positive mainnet proof.

## Three alternating pairs

Each pair runs control then compaction in fresh CLI processes. Same synthetic
seed 0 / nonce 0 / 29 bits / 64 rounds / capacity 262144 / 16 proof slots, default
2^20-edge launch chunks. CLI arguments:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Profiling/population/early-threshold flags unset. Idle VRAM checked before each
run; original 8 GiB combined payload cap, 512 MiB reserve, 60-second cooperative
deadline, 75-second process-tree watchdog, identity/sensor checks and 80 C thermal
stop retained. Same 200 ms sampling plus query overhead as preceding receipts.
Driver 621.01 and power limit 350 W unchanged; stock dynamic clocks were allowed
to vary (P8 before, P0 after). No settings were written. No warmup/sweep or
prolonged benchmark; alternating order reduces but does not remove boost/order
noise. Contemporaneous controls are used rather than the historical 2.690 s.

| Pair | Control trim (s) | Compact trim (s) | Control graph (s) | Compact graph (s) | Initial transition (s) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 2.5575326 | 1.0653691 | 3.1000143 | 1.5973083 | 0.0127705 |
| 2 | 2.6055591 | 1.0208172 | 3.1127171 | 1.5434925 | 0.0089729 |
| 3 | 2.5745834 | 1.0611729 | 3.1162882 | 1.6134133 | 0.0133371 |

| Median | Control | Compact |
| --- | ---: | ---: |
| Trimming (s) | 2.5745834 | 1.0611729 |
| Full graph (s) | 3.1127171 | 1.5973083 |
| Throughput (graphs/s) | 0.3212627 | 0.6260532 |
| Generation (s) | 0.1295069 | 0.1264742 |
| CPU recovery (s) | 0.0559540 | 0.0606514 |
| Initial compaction hook time (s) | 0.0000153 | 0.0127705 |

Median trimming speedup **2.426×**; full-graph speedup **1.949×**.
Every compacted run beats every control run in this small repeated set. Retain
compaction enabled on SM 8.6. This establishes a local net improvement, not a
sustained mining throughput or broad confidence interval.

Compaction overhead field measures wall time in the initial transition hook
(and tiny no-op checks on other rounds), included in trimming; median 12.7705 ms.
Ongoing list emission is fused into filtering and included in trimming. Its
incremental cost is not separately isolated, so 12.8 ms is not claimed as the
entire compaction cost. Generation/recovery timing boundaries remain unchanged.

Device payload is unchanged at 6982467588 bytes; combined payload high-water
6987938822 bytes on both paths. Every final run sampled peak VRAM 6856 MiB,
versus historical 6865 MiB; baseline/after 0 MiB. This is sampling variation,
not a claimed VRAM reduction; sampled peaks are lower bounds on physical peaks.
Maximum sampled temperature 39.38 C. Work steps are 207233175133 control versus
207770046045 compact (the additional bounded initial N-edge scan).

Next highest-impact candidate: profile the early dense rounds and their random
degree accesses/atomics before considering bucket-local counters or endpoint
locality improvements. The remaining early dense scans are not removed by this
late-round optimization. No follow-up implementation in this pass.

Mainnet fixture/consensus acceptance, stability and release qualification remain
open. No live mining, pool connection, driver/system change, daemon restart,
Vega modification or main merge. Raw private logs/monitoring data retained outside
Git; this receipt contains synthetic measurements only.
