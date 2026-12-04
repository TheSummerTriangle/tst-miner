# AMD kernel optimization — Phase 3D.1

One retained experiment from `13749bf`: **power-of-two endpoint shard
addressing**. The accepted `--batched --early-trim --hash-batch
--kernel-efficiency --pipeline` path remains control. Add **`--shard-indexing`**
to opt in. Three alternating pairs all improve; median complete-graph throughput
rises **0.973364 → 1.008079 graphs/s (+3.57%)**. No new allocation, layout,
capacity, work-window or consensus change. Historical mainnet gate remains **OPEN**.

## Evidence and targeted change

The existing Phase 3C.5 staged profile measured generation/trimming/recovery
kernel execution at **0.277155 / 0.358306 / 0.221305 s**. Trimming is the largest
aggregate kernel cost, and its first dispatch, **0.125004 s**, is the largest
single dispatch. This phase reuses that evidence; no profiling sweep was run.

Both endpoint loads and appends compute a bucket's shard and its offset using
runtime division/remainder. The host plan always produces a nonzero power-of-two
`shard_buckets`: bucket count is a power of two, divided among one, two or four
shards. The experimental OpenCL build uses `b & (shard_buckets - 1)` and
`b >> (31 - clz(shard_buckets))`. A shard size of one correctly gives shift zero.
The control keeps the original operators. Shared helpers affect generation,
trimming and gather; recovery's hash arithmetic remains unchanged.

This targets redundant address computations in the hot endpoint path. Source
loads remain contiguous and destination appends remain scattered. Atomics,
wave size, local memory, barriers, register policy, odd strides and bounded
writes are unchanged. No occupancy, cache, atomic-contention or register-count
improvement is claimed. No repeated-sweep architecture, new dependency, imported
code or extra large storage was introduced.

Full correctness checks also collect diagnostic events, separately from the
unprofiled performance comparisons:

| Kernel device execution s | Control | Experimental |
| --- | ---: | ---: |
| Generation | 0.281177 | 0.280003 |
| All trimming | 0.357499 | 0.324985 |
| First trim dispatch | 0.125126 | 0.130708 |
| Recovery | 0.216633 | 0.207315 |

The first trim dispatch regresses in this diagnostic. The throughput benefit is
established for complete graphs; these short samples and dynamic clocks do not
isolate an instruction-level cause or establish an improvement in every kernel.
No further experiment was attempted.

## Three matched short pairs

Same final executable, dedicated Vega 64 (reported 56 CU, 8 GiB), Rusticl/radeonsi
and unchanged `auto` policy. Each arm warms nonce 40, then measures 41/42 with
persistent resources. Timing includes GPU execution, CPU recovery and proof
verification; startup, JIT, allocation and warmup are excluded. Events are off.
All **18 graph attempts**, including warmup, complete.

| Pair order | Control graphs/s | Experimental graphs/s | Gain | Control / experimental mean PPT W |
| --- | ---: | ---: | ---: | ---: |
| control / experimental | 0.973364 | 1.005948 | +3.35% | 85.83 / 83.53 |
| experimental / control | 0.934866 | 1.039618 | +11.21% | 87.06 / 88.29 |
| control / experimental | 0.979393 | 1.008079 | +2.93% | 86.89 / 88.88 |

| Median of arm means, unless noted | Control | Experimental |
| --- | ---: | ---: |
| Complete graph s | 1.027365 | 0.991986 |
| Generation wall s | 0.306630 | 0.276117 |
| Trimming wall s | 0.412038 | 0.404128 |
| GPU recovery wall s | 0.208350 | 0.203385 |
| CPU recovery wall s | 0.104429 | 0.104605 |
| Device payload bytes | 7,791,706,120 | 7,791,706,120 |
| Sampled peak used VRAM bytes | 7,891,386,368 | 7,889,813,504 |
| Sampled peak used VRAM GiB | 7.349 | 7.348 |
| Maximum edge / junction / memory C | 35 / 43 / 39 | 35 / 43 / 39 |

Median generation wall time improves most; median trimming improves modestly,
and the first pair's trimming wall time regresses. Retention is based on all
three complete-graph improvements, not a claim that every stage gets faster.
The smaller sampled VRAM high-water mark does not change planned buffers.

PPT is **not established board power**. Whole-arm means include startup,
warmup and teardown, sampled every 0.2 s with unknown sensor update cadence.
No graphs/J or board/wall energy claim is made. These short samples do not
establish stability qualification.

## Correctness and safety

- **126 reduced native assertions** pass: CPU survivor/proof parity, one/two/four
  shards and two buckets per shard, overflow, work limits, cancellation and reuse.
  Existing pending-pair, tiny-tail and stability checks exercise the experimental
  path, with profiling both on and off where previously covered.
- **43 full control / 63 experimental assertions** pass. All **132,054** nonce-41
  survivor IDs/endpoints match, including after cancellation and persistent reuse.
  SHA-256 remains
  `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
  The known 32-edge proof passes the unchanged official Swap verifier.
- Densest-pass cancellation returns in **0.131177 s**, maximum checkpoint wait
  **0.131090 s**; paired cancellation returns in **0.011399 s**. Exact survivors
  and proof return on reuse. The **one-second validation gate** remains enforced;
  these samples are not worst-case guarantees.
- **Six native / eight SDK-disabled focused CTests** pass, including independent
  arithmetic, synthetic proof and fan-policy checks. CMake was absent locally;
  both builds/check sets ran on the target without installing packages.

The existing supervisor and independent fan controller remained healthy; PWM
stayed 102/255 (40%). Thermal/vendor protections and all accepted pipeline work
bounds are preserved. Target VRAM returns to **8,355,840 bytes**. Frontier retains
its original inference process and fan workload. The target has no default route.
Registered Vega workers were offline and left undisturbed. No clock/power/fan
settings, infrastructure, NVIDIA worktree, main branch or live-mining changes.

Explicit offline reproduction with a verified development PCI BDF:

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --shard-indexing \
  --pci-bus <verified-bdf> --output <new-result.json>
```

[Sanitized receipt and all arm telemetry](../benchmarks/phase3d1-opencl-shard-indexing.json).
[Per-file provenance](../third_party/README.md#phase-3d1-amd-shard-indexing).
This phase ends with one retained experiment. Commit, push and stop; further
optimization or benchmarking requires a new task.
