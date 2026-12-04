# AMD kernel efficiency — Phase 3C.4

One retained optimization from accepted `7f1aaea`: submit **one complete bounded
trim pass per dispatch**. `--batched --early-trim --hash-batch` remains the control;
add **`--kernel-efficiency`** to opt in. Three matched pairs improve median
throughput **0.622441 → 0.868865 graphs/s (+39.59%)**. Device payload and sampled
peak VRAM remain unchanged. The historical mainnet fixture gate remains **OPEN**.

## Measured bottleneck and rejected experiments

Fresh nonce-41 control events measured **0.408731 s trimming**, **0.308071 s
generation** and **0.215775 s recovery**. Trimming took **0.875977 s wall time**;
full device span was 1.631437 s versus 1.069649 s of command execution. The first
eight trim passes accounted for 0.248097 device seconds. Event profiling perturbs
Rusticl, so diagnostics are separate from the unprofiled comparisons below.

The investigation covered each requested efficiency axis:

| Axis | Evidence and decision |
| --- | --- |
| Wave utilization and workgroup sizing | Bounded 64/128/512-thread diagnostics compared with 256. The first eight passes were similar (0.2520/0.2506/0.2431 versus 0.2481 device s). Smaller groups helped later sparse work; 512 worsened late passes. Compiler ceilings do not establish runtime occupancy. |
| Register pressure | Original trim: 16 VGPRs, 64 SGPRs, zero spills/scratch; compiler maximum ten waves. Hash kernels: 128 VGPRs, 34,816 scratch bytes/wave, five spilled VGPRs, compiler maximum two waves. Those hash costs remain; prior recomputation/staging regressions were not repeated. |
| LDS and synchronization | Original trim uses 5,120 LDS bytes. A 64-thread variant reported 4,608 bytes and a three-wave compiler ceiling; a packed sparse kernel used 2,048 bytes and a ten-wave ceiling. An adaptive combination passed exact validation but regressed in two of three matched pairs and was removed. |
| Native wave reduction | Replacing the portable LDS reduction with subgroup reduction left nonce-41 trim device time at 0.409794 s. No useful gain; removed. |
| Memory access | Source reads are contiguous, destination appends scattered. Original odd strides remain. Capacity-preserving 63/64-edge tiled layouts measured 0.400217/0.420850 trim device s; no high-impact trim gain. The 63-edge variant passed CPU parity across multiple buckets per shard. Both layouts were removed. No cache/TLB counters were available. |

The adaptive experiment's paired gains were **+2.19%, −6.66%, −10.35%**; its
lower diagnostic device time did not establish a useful throughput improvement.
All prototype measurements are retained in the receipt, with their rejected
status. An available Vega inference worker was consulted; incorrect occupancy
arithmetic was rejected. Independent source reviews checked barriers, capacities,
layout bounds, the selected launch geometry and cancellation testing.

The useful change reduces launch/completion gaps: trim dispatches fall **512 →
128**, full-graph dispatches **645 → 261**, and blocking reads **646 → 262**.
There are still 128 endpoint passes, 262 fills and zero per-graph `clFinish`
calls. The retained kernel source is byte-identical to `7f1aaea` (SHA-256
`9935d761663eaec5623edb4aed94a39d35ed784c5bd126021b2d89bdd405e780`).
The default trim instruction stream also matched the earlier diagnostic hash.

The selected nonce-41 diagnostic measured **0.358954 s trim device time** and
**0.660437 s trim wall time**. Longer submissions also change the driver's
normal clock response; no clock, power or voltage setting was changed.

## Explicit work-window tradeoff

A full pass contains at most **32,768 buckets** because graph bits are bounded
at 29. The opt-in path submits that pass, then completes a checked status read
and cancellation check before another pass. This **enlarges the trim work window
from 8,192 to 32,768 buckets**. It does not retain the old cancellation work bound.
Generation/recovery retain their 8,388,608-edge window; gather retains 8,192
buckets. Bucket capacities, endpoint strides, allocations, hash semantics and
all guarded writes remain unchanged.

Work-limit admission becomes coarser: if the remaining budget cannot cover the
whole trim pass, the solver stops before enqueueing it. Overflow rejects the
graph before the next pass. Cancelled partial graphs are never counted complete.
The new option requires all three control flags, stays off by default and cannot
combine with split trimming diagnostics.

A diagnostic observer requests stop synchronously immediately after the first,
densest fused trim dispatch is enqueued. The native test then waits for the
checked queued work and measures return latency. It returned in **0.127862 s**,
with **0.127775 s** maximum checkpoint wait in that cancelled graph. Completed
full validation also asserts maximum checkpoint wait below **one second**.
These are measured validation bounds, not worst-case guarantees for other
hardware, graphs or drivers.

## Three final alternating pairs

Same final executable, dedicated Vega 64 (reported 56 CU, 8 GiB), Rusticl/radeonsi,
stock dynamic clock/power policy and existing independent fan protection. Each
arm warms nonce 40 and measures 41/42 with persistent resources. Timing includes
CPU cycle recovery and proof verification, excluding startup/JIT/allocation and
warmup. Profiling events are disabled. All **18 graph attempts complete**.

| Pair order | Control graphs/s | Full-pass graphs/s | Paired gain | Control trim s | Full-pass trim s |
| --- | ---: | ---: | ---: | ---: | ---: |
| control / full-pass | 0.646886 | 0.868865 | +34.31% | 0.898757 | 0.477306 |
| full-pass / control | 0.622441 | 0.879870 | +41.36% | 0.936309 | 0.473286 |
| control / full-pass | 0.610573 | 0.868655 | +42.27% | 0.955188 | 0.476582 |

Median rate gain is **39.59%**; median paired gain is **41.36%**. Every pair
improves. These are short warm samples, not stability qualification.

| Metric (median of arm means unless noted) | Control | Full-pass |
| --- | ---: | ---: |
| Complete graph s | 1.606579 | 1.150927 |
| Trimming wall s | 0.936309 | 0.476582 |
| Generation wall s | 0.321411 | 0.320691 |
| Deferred recovery wall s | 0.244266 | 0.246615 |
| CPU recovery wall s | 0.104893 | 0.105422 |
| Device payload bytes | 7,791,706,120 | 7,791,706,120 |
| Sampled peak VRAM bytes | 7,891,386,368 | 7,891,386,368 |
| Largest measured benchmark checkpoint wait s | 0.033941 | 0.127153 |
| Maximum edge / junction / memory C | 33 / 40 / 36 | 34 / 42 / 38 |
| Whole-arm mean PPT range W | 55.04–57.85 | 73.90–78.53 |

Peak VRAM remains **7.349 GiB**. Both arms observed PWM 102/255 (40%) and
2,363–2,380 RPM. Increased work submission raises measured PPT under the same
settings. PPT is **not established board power**; means include startup, warmup
and teardown with unknown sensor update cadence. No graphs/J or board/wall
energy claim is made.

## Actual clocks and utilization

Read-only AMDGPU hwmon clock and GPU-busy samples were collected every 0.2 s;
missing or invalid readings remain null. The driver reports clocks in hertz;
the receipt converts to MHz. [Linux sensor documentation](https://docs.kernel.org/gpu/amdgpu/thermal.html).
Memory-busy telemetry is absent on this device. Performance policy remains
`auto`; listed top DPM states are **1,590 MHz GPU / 800 MHz HBM2**.

| Samples with reported GPU busy ≥50% | Control | Full-pass |
| --- | ---: | ---: |
| Number of observations | 63 | 45 |
| GPU clock median / maximum MHz | 858 / 1,286 | 1,112 / 1,359 |
| HBM2 at 800 MHz | 34/63 (54%) | 36/45 (80%) |
| HBM2 at 167 MHz | 21/63 (33%) | 7/45 (16%) |

The control is not sustaining the listed top states; more continuous work raises
observed GPU clocks and the frequency of HBM2 top-state observations without tuning. Together with
the device idle gaps, this is consistent with intermittent utilization. It does
not establish an occupancy limit or a power cap. Clock and busy observations are
sequential, asynchronous, include CPU/startup gaps and are not phase-aligned;
busy-counter averaging cadence is unknown. No voltage, clock, power limit,
performance-level or power-profile write was made.

## Correctness and safety

- **87 reduced native assertions** pass: exact CPU survivor/proof parity, shards,
  small chunks, work limits, forced bucket/survivor overflow, cancellation and
  persistent reuse.
- **38 control capture / 51 selected full assertions** pass: all **132,054**
  nonce-41 survivor IDs/endpoints agree, known 32-edge proof recovery succeeds,
  and the unchanged official Swap verifier accepts. Control survivor SHA-256
  remains `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
  Reuse after densest-pass cancellation reproduces exact survivors and proof.
- Seven focused native-build CTests and six SDK-disabled CTests pass, including
  consensus/arithmetic and synthetic-positive gates. Seven CPU fan/telemetry
  tests cover optional clock units and missing/invalid samples. Ordinary CTest
  executes no GPU kernels or hardware writes.

The existing supervisor requires healthy independent fan status, tachometer and
manual-mode readback, checks temperatures and critical thresholds, and enforces
90-second process / 80-second CLI bounds per benchmark arm. A larger work window
is explicitly disclosed above; thermal and vendor protections are preserved.
The target retains no default route. Frontier inference retains its original
process and fan workloads; target VRAM returns to 8,355,840 bytes after cleanup.
Centralized MCP task ownership and both dormant queued tasks are preserved.
No healthy services were restarted, and no infrastructure, NVIDIA worktree,
live mining, main merge or new hardware-control change occurred.

Reproduce the explicit offline comparison with a verified development PCI BDF:

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --kernel-efficiency \
  --pci-bus <verified-bdf> --output <new-result.json>
```

[Sanitized receipt, clock traces and rejected experiments](../benchmarks/phase3c4-opencl-kernel-efficiency.json).
[Unchanged upstream admission](../third_party/README.md#phase-3c4-amd-kernel-efficiency).
Historical mainnet fixture and live interoperability gates remain open. Phase
3C.4 ends with this single retained launch-geometry optimization; further tuning
or benchmarking needs a new assignment.
