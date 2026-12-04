# AMD non-trimming overhead — Phase 3C.3

The retained optimization merges each existing eight-chunk generation/recovery
window into one OpenCL dispatch. **`--batched --early-trim --hash-batch`** opts in;
**`--batched --early-trim`** remains the control. Median matched throughput rises
**0.501479 → 0.637734 graphs/s (+27.17%)**, with unchanged endpoint payload and
sampled peak VRAM. The historical mainnet fixture gate remains **OPEN**.

## Profile and choice

Fresh nonce-41 OpenCL events on the accepted control measured generation at
**0.587159 s**, deferred recovery at **0.551292 s**, and trimming at **0.441302 s**.
Generation and recovery each used 512 dispatches, with eight dispatches per
completion checkpoint. The full device span was 2.921524 s versus 1.734781 s of
command execution. Event profiling affects Rusticl timings; these diagnostics
are separate from the unprofiled matched measurements below.

Prior compiler diagnostics showed the hash-producing kernels at 128 VGPRs,
34,816 scratch bytes per wave, and a compiler maximum of two waves.
Two bounded prototypes tested whether removing their private 64-hash arrays
would help. Neither is retained:

| Nonce-41 diagnostic | Generation device s | Recovery device s | Decision |
| --- | ---: | ---: | --- |
| Accepted control | 0.587159 | 0.551292 | Control |
| Recompute final hash, then stream a replay | 0.562335 | 0.669721 | Extra hash arithmetic regressed recovery |
| Stage hashes in the idle endpoint plane | 0.595185 | 0.581818 | Staging traffic and extra dispatches erased gain |
| Merge existing hash dispatch window | 0.313935 | 0.218254 | Retained |

The retained profile uses the original hash kernel source. Its full device span
is 1.592505 s versus 1.073362 s of command execution. Larger dispatches reduce
host scheduling and per-dispatch costs; unchanged kernel work also executes
faster in this sample. No occupancy counters or clocks were sampled during the
measurement, so the result does not isolate device frequency, scheduling and
memory effects. It does not establish that scratch was the dominant cost.

## Implementation and bounds

The configured chunk remains 64-aligned and at most 1,048,576 edges. The opt-in
path submits at most **eight configured chunks**, then performs a blocking,
checked status read before any subsequent hash dispatch. At default settings,
that is **8,388,608 edges per dispatch/checkpoint**, exactly the prior queued
work window. A shorter final dispatch retains its exact edge count.

Generation and recovery each fall from **512 to 64 dispatches** at 29 bits.
Full-graph dispatches fall **1,541 → 645**; blocking reads stay **646**, with zero
per-graph `clFinish` calls. Trimming retains 512 dispatches, 128 endpoint passes,
odd strides, checked bucket reservations and the 8,192-bucket work bound.
`src/opencl/kernels.cl` is byte-identical to the accepted control: chained state,
rotation 21, final-output XOR exception, block boundaries and original edge IDs
are unchanged. No extra buffer or allocation is introduced.

The host still rejects overflow, honors work limits and checks cancellation
before and after each bounded operation. Merging makes work-limit admission
coarser: a budget insufficient for an entire merged operation stops before that
operation. An incomplete graph is never counted as completed. The new flag
requires both `--batched` and `--early-trim` and remains off by default.

## Three matched alternating pairs

Same final executable, dedicated Vega 64 (reported 56 CU, 8 GiB), Rusticl/radeonsi,
stock hardware controls and existing independent fan policy. Each arm warms
nonce 40 and measures 41/42 with persistent resources; order is A/B, B/A, A/B.
Completed graph timing includes CPU cycle recovery and proof verification,
excluding startup/JIT/allocation and warmup. All **18 graph attempts complete**.

| Pair order | Control graphs/s | Merged graphs/s | Paired gain | Control trim s | Merged trim s |
| --- | ---: | ---: | ---: | ---: | ---: |
| control / merged | 0.486473 | 0.637734 | +31.09% | 0.963259 | 0.913894 |
| merged / control | 0.510828 | 0.653534 | +27.94% | 0.871781 | 0.870702 |
| control / merged | 0.501479 | 0.618178 | +23.27% | 0.897395 | 0.947304 |

Median rates improve **27.17%**; the median paired gain is **27.94%**, and every
pair improves. These are short warm samples, not stability qualification.

| Metric (median of arm means unless noted) | Control | Merged |
| --- | ---: | ---: |
| Complete graph s | 1.994101 | 1.568052 |
| Generation wall s | 0.510867 | 0.323283 |
| Deferred recovery wall s | 0.477536 | 0.239856 |
| Trimming wall s | 0.897395 | 0.913894 |
| CPU recovery wall s | 0.102579 | 0.103716 |
| Device payload bytes | 7,791,706,120 | 7,791,706,120 |
| Sampled peak used VRAM bytes | 7,891,386,368 | 7,891,386,368 |
| Largest measured checkpoint wait s (all benchmark graphs) | 0.034432 | 0.033969 |
| Maximum edge / junction / memory C | 34 / 42 / 37 | 35 / 43 / 38 |
| Whole-arm mean PPT range W | 56.70–60.87 | 56.19–58.15 |

Peak VRAM remains **7.349 GiB**. Both paths observed PWM 102/255 (40%), with
2,361–2,381 RPM across all arms. PPT is **not established board power**; these
whole-arm means include warmup and teardown, and sensor update cadence is
unknown. No graphs/J, board-energy or wall-energy claim is made. Process CPU
time/RSS and active-window clocks were not sampled.

Reproduce the explicit offline comparison with a verified development PCI BDF:

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --hash-batch \
  --pci-bus <verified-bdf> --output <new-result.json>
```

The existing harness checks fan health, temperatures, VRAM reclamation, a
90-second process watchdog and an 80-second CLI deadline per arm. No hardware
controls are changed by the harness.

## Correctness, coordination and limits

- **84 reduced native assertions** pass: CPU survivor/proof parity, two/four
  shards, small configured chunks, work limits, forced bucket/survivor overflow,
  cold/warm cancellation and persistent reuse.
- **35 control capture and 46 optimized full assertions** pass: all **132,054**
  nonce-41 survivor IDs/endpoints match, the known 32-edge proof is recovered,
  and the unchanged official Swap verifier accepts it. Control survivor SHA-256
  remains `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
- Warm full trimming cancellation returns in **0.004010 s**, with a **0.034792 s**
  maximum checkpoint wait in that cancelled graph. Subsequent persistent reuse
  reproduces exact survivors and proof. This sample is not a worst-case guarantee.
- Seven focused native-build CTests and six SDK-disabled CTests pass, including
  independent consensus/arithmetic checks, synthetic proof regression and the
  six fan-policy unit tests. Ordinary CTest executes no GPU kernels or fan writes.
- An immediate full optimized launch after control was refused for insufficient
  free VRAM during deferred driver reclamation. The failed attempt is retained;
  retry through the existing reclamation wait passes without changing the reserve.

Centralized MCP authenticated health, registry and task tools responded. Worker
availability was refreshed through existing reads; registered workers still had
stale liveness, so no worker dispatch was needed. Their two dormant queued tasks
remain unchanged. A unique supervisor/task records this AMD scope. No heartbeat
spoofing, MCP changes or healthy-service restarts occurred.

The development host retained no default route. The dedicated Vega 64 fan
controller stayed healthy; Frontier inference retained its original PID and
its fan workload. After cleanup, target used VRAM returned to 8,355,840 bytes.
No live mining, external target networking, NVIDIA worktree edits, new hardware
controls or main merge occurred. The historical mainnet fixture and live
interoperability gates remain open. No new dependency or upstream code was
imported; [per-file provenance](../third_party/README.md#phase-3c3-amd-hash-dispatch-batching)
is preserved. [Sanitized measurements and rejected/failed attempts](../benchmarks/phase3c3-opencl-hash-batching.json).

Phase 3C.3 ends with this single retained optimization. Trimming wall time is now
the largest stage; any subsequent optimization or benchmark campaign needs a new
assignment.
