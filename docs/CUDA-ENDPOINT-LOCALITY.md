# Phase 2B.6 — direct endpoint locality

Accepted base 5149489; branch phase2b/cuda-endpoint-locality. One architectural
layout change: exact buckets carry a local endpoint beside each original edge ID.
**Retain opt-in: all three steady pairs improve, with about 1 GiB extra VRAM.**
Persistent exact-degree/active-compaction solver remains default as instructed.
Two-bit degree classification and the previous ID-only bucket prototype remain
disabled by default. Select `--endpoint-locality` or
`SolverOptions::endpoint_locality=true`; SM 8.6 only. `--bucketed` still selects
the previous prototype. The CLI rejects selecting both experimental layouts.

## Estimate and selection

Before implementation, the 29-bit graph has N = 536,870,912 original IDs and 4096
nodes per bucket. Bucket high bits plus a local 12-bit node identify the endpoint
exactly. An ID needs 29 bits, so one 32-bit record cannot hold both. Considered
storage costs, retaining the original endpoint array for recovery/other partition:

| Bucket record | Scratch bytes/edge | Extra vs ID-only | Device payload, approximately |
| --- | ---: | ---: | ---: |
| ID only, accepted prototype | 4 | 0 | 6.5 GiB |
| ID + uint16 local node, separate arrays (chosen) | 6 | 1 GiB | 7.5 GiB |
| Packed uint64 ID/local-node record | 8 | 2 GiB | 8.5 GiB |
| Both uint32 endpoints + ID | 12 | 4 GiB | 10.5 GiB |

The chosen layout keeps the existing 8 GiB payload budget and substantial device
reserve. Full endpoint tuples leave much less physical headroom; a full tuple
ping-pong rewrite would exceed 12 GiB even before retaining all other buffers.
No alternative layout was implemented or benchmarked. Finer bit packing would
add shared-word scatter synchronization; it was not selected for this pass.

The old PTX loads one 32-bit endpoint per ID gather, not both endpoint words. The
old bucket count/filter logically reads 16 bytes/live edge (ID+endpoint twice).
The chosen path reads two uint16 nodes plus an ID only when removing an edge:
`4 + 4*r` bytes/live edge, where r is the removal fraction, plus the same alive
writes. Scatter adds a two-byte endpoint store per live edge. These estimates
exclude atomics, metadata, cache reuse and 32-byte sector amplification. They
justify testing the layout, not a predicted speedup. Separate scattered ID/node
stores can amplify writes; this was a known tradeoff before implementation.

## Layout, bounds and provenance

The degree allocation holds original uint32 IDs, then N uint16 nodes, then the
existing exact histogram/prefix/cursor metadata. Scatter writes the endpoint in
its **same checked slot** as the ID. The bucket block counts shared 32-bit degrees
from this contiguous plane and filters without any `edges[id]` gather. The
original endpoint array, IDs, alive representation, compaction/recovery and CPU
verification remain intact. Each partition rebuilds its buckets. After active-ID
compaction the accepted path is unchanged; endpoint scratch is then unused.

Device payload is **8,057,260,048 bytes**; host+device bound **8,069,321,104 bytes**,
below 8,589,934,592. Only the existing degree allocation grows; five allocations
and persistent reuse remain. Full-size sampled peak was estimated at 7882 MiB and
measured at 7882 MiB. No allocation, device setting or workload outside this solver
changes. Exact N-bounded bucket capacities, overflow flag before filtering,
population/range checks, budget/reserve gates and error/cache cleanup are retained.
A bad reservation writes neither field; no edge clipping or spill allocation.

The admitted Tromp `mean.cu::Round` high/low endpoint grouping and shared degree
foundation remain under its selected GPL-2.0-or-later alternative and retained
Vadura/Tromp notices. Compact SoA and diagnostics are project code; no new upstream
source/binary is imported. Per-file admission: third_party/README.md.

## Distinguishing the previous 479 ms phase

`TST_CUDA_ENDPOINT_SPLIT_PROFILE=1` with the new option diagnoses ID-only buckets:
scatter omits nodes, then separate gather/materialization, shared count/classify,
and alive-filter kernels run. Classification uses a spare high bit in the uint16
record. Production stage zero uses exact shared counters directly, with no
classification stores. Reduced per-partition differentials also pass in split mode.

Separate seed-0 nonce-0 diagnostic graphs, summed over eight early partitions:

| Diagnostic operation | Stream event span (ms) |
| --- | ---: |
| Gather original endpoints into the local plane | 213.276 |
| Shared counting + classify/write records | 43.875 |
| Read classification, write alive bytes/removal counts | 128.450 |
| Direct layout histogram | 54.615 |
| Direct layout prefix/scatter | 488.102 |
| Direct layout fused count/filter | 137.245 |

The probe demonstrates substantial gather/data-movement cost relative to shared
counting in this decomposition. It is **not an additive attribution of the prior
479.032 ms fused phase**: added stores/loads, barriers, kernel launches, occupancy,
cache behavior and host submission gaps change the measurement. No pure counting
instruction time, hardware cache-miss rate or stall counter is claimed. The direct
layout's largest measured early phase is now **prefix/scatter**, consistent with
its additional scattered endpoint stores; individual scatter causes are not isolated.
Later active clear/count/filter spans sum to 100.973/103.298/63.061 ms. Profiling is
excluded from throughput runs. Split mode completes each diagnostic partition in
one host operation; ordinary runs retain per-chunk stop checks and bounded queues.

## Correctness and focused validation

Existing Windows / CUDA 13.5.37 / MSVC Release build; no toolchain/system changes.
1274 host/emulation assertions and five focused CTest checks pass. These include
the retained synthetic positive regression; the historical fixture test is unchanged
and the full CTest suite is not claimed to pass.

396 control / 400 direct native assertions pass: exact IDs/endpoints after every
partition against CPU peeling on seed 0/1 at 10/12/14 bits, CPU proof sets, admitted
10/12-bit official reduced oracles, reuse/resize, scan-group boundary and injected
capacity overflow. Cancellation now also covers a queued endpoint filter, alongside
generation, scatter, compaction, active count and reused-graph cancellation. Each
cancel yields no completion/candidates and fresh recovery succeeds. Retained
ID-only bucket mode and diagnostic split mode also pass 400 native assertions.

`tst-cuda-solver-tests --native-full --run`, with `TST_CUDA_TEST_ENDPOINT=1`, runs
seed 0 nonce 41 on persistent control and direct layout. **132,054 exact final
survivors match**, and both recover the exact retained 32-edge synthetic fixture.
Official Swap code accepts the recovered proof; nine full-size assertions pass.
This is not historical mainnet evidence or a proof search.

Memcheck (256-edge chunks), racecheck/initcheck/synccheck (wide diagnostic chunks)
each pass 400 direct native assertions: zero errors/hazards/warnings, zero memcheck
leaks, no suppression. Split diagnostics additionally pass memcheck with 400
assertions and no errors/leaks. GPU checks require the existing idle/sensor/watchdog
harness and explicit invocation; no automatic CTest GPU work or full-size sanitizer
claim. Driver-free full-size plan reports the exact bound above; ambiguous CLI
selectors fail with argument-error exit 2.

## Three alternating steady-state pairs

Fresh control then direct process per pair. Each executes three graphs, seed 0,
nonces 0/1/2, 29 bits, 64 rounds, 262144 survivor slots, 16 solution slots:

```
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0 --graphs 3
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Candidate adds `--endpoint-locality`. Persistence/compaction enabled; two-bit,
old bucket, legacy, early-compaction and profiler flags unset. Steady metrics use
the two subsequent graphs, excluding cold setup and final release. Same RTX 3080
12 GB / SM 8.6 / driver 621.01, stock dynamic clocks and unchanged 350 W limit.
Idle check, 512 MiB reserve, 80 C stop, 75-second process-tree watchdog and 200 ms
sampling plus query cost retained. No additional warmup, sweep or live mining.

| Pair | Control graph (s) | Direct graph (s) | Control trim (s) | Direct trim (s) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 1.295283 | 1.188995 | 1.084539 | 0.990906 |
| 2 | 1.230085 | 1.175610 | 1.025501 | 0.964780 |
| 3 | 1.260720 | 1.156687 | 1.044106 | 0.959717 |

| Median | Control | Direct |
| --- | ---: | ---: |
| Steady graphs/s | 0.793198 | 0.850622 |
| Steady graph (s) | 1.260720 | 1.175610 |
| Steady trimming (s) | 1.044106 | 0.964780 |
| Peak sampled VRAM (MiB), every process | 6856 | 7882 |

Matched median throughput improves **7.24%**, graph time falls **6.75%**, trimming
falls **7.60%**. Every pair improves, but these are short stock-clock measurements,
not confidence intervals or sustained mining qualification. Control varies from
the approximate historical 0.81 graphs/s; that baseline is not substituted for
contemporaneous controls. VRAM rises **1026 MiB**, including metadata/allocation
granularity. Peaks are sampled lower bounds; before/after are 0 MiB and maximum
sampled benchmark temperature is 44.09 C. All nine matched graph summaries agree
on work, survivors, 128 passes and zero candidates; no benchmark limit hit. Exact
survivor equality is established by the dedicated tests, not inferred from counts.

[Machine-readable receipt](../benchmarks/phase2b6-endpoint-locality.json); raw private
logs stay outside Git. Historical mainnet fixture, consensus, stability and release
gates remain open. No Atlas operations, live mining, merge, daemon restart, system
changes or Vega modifications. Commit/push and stop; no additional tuning authorized.
