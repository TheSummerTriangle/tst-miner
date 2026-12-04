# AMD execution batching — Phase 3C.1

One focused host-execution change from accepted `a179ce0`, targeting the dedicated
Vega 64 (56 CU, 8 GiB) under Mesa Rusticl 26.0.3. The original path remains the
default control; **`--batched` opts in**. No OpenCL kernel arithmetic, graph
layout, trimming rules, recovery algorithm or device buffer size changed.
The historical mainnet fixture gate remains **OPEN**.

## Measurement and justified change

`--profile` enables `CL_QUEUE_PROFILING_ENABLE` and collects QUEUED, SUBMIT, START
and END timestamps for generation, trimming, gathering, hashing, recovery, fills
and reads. Events are released at existing completion boundaries; at most 32
handles can be retained, with no additional device buffers. Profiling is optional.
Counters and host API timings remain available with profiling disabled.

On the warm nonce-41 diagnostic graph:

| Metric | Control | Batched |
| --- | ---: | ---: |
| Solve wall seconds, profiling enabled | 9.440177 | 6.853113 |
| Device command execution seconds | 5.618964 | 5.280656 |
| Device timeline span seconds | 9.335461 | 6.744084 |
| Gaps between device commands, seconds | 3.716497 | 1.463428 |
| Time in blocking host APIs, seconds | 8.929687 | 6.596566 |
| Trim wall seconds | 7.245313 | 4.742118 |
| Trim kernel execution seconds | 4.101120 | 3.813024 |
| Maximum checkpoint wait, seconds | 0.446272 | 0.442389 |

Host waiting overlaps device execution: these durations must **not** be added.
Device gaps include host/driver submission and synchronization gaps; they are not
an isolated CPU-time measurement. Per-command queued-to-submit and submit-to-start
sums overlap across queued commands and are not elapsed-time attribution.
Profiling perturbs this driver substantially, so the paired performance comparison
below disables events for both paths.

The control launched eight consecutive 1,024-bucket kernels before each checkpoint,
then called both `clFinish` and a blocking in-order status read. Batched execution
launches that same **8,192-bucket workload in one dispatch**, and the blocking read
establishes completion. Generation and ID recovery retain the original maximum
of eight 1,048,576-edge chunks per checkpoint. Cached status is reused only while
no new command has been enqueued. Completed graph teardown skips an empty finish;
cancellation/error cleanup still drains outstanding work before reuse/destruction.

The bucket workload bound per checkpoint is unchanged. This is a work bound,
not a hard guarantee against a hung driver; the external supervisor remains
required. An explicit warm full-size trim cancellation returned **0.165027 s**
after the request, with a maximum observed wait of **0.433777 s**. The next solve
reused the workspace and matched all control survivors and proofs.

Existing kernel empty-bucket avoidance is retained: a uniform zero-count return
occurs before LDS initialization and barriers. Of 32,768 final nonce-41 buckets,
4,245 (12.95%) were empty. The first 32 passes accounted for 3.147771 s (82.6%)
of optimized trim kernel time. A separate active-bucket scan/list would add work
and scheduling complexity to the much cheaper tail; this pass does not introduce
one. No additional VRAM is allocated to skip empty buckets.

## Matched steady-state comparison

| Pair order | Control graphs/s | Batched graphs/s | Gain | Control trim s | Batched trim s |
| --- | ---: | ---: | ---: | ---: | ---: |
| control / batched | 0.150125 | 0.181921 | +21.18% | 5.337282 | 4.283017 |
| batched / control | 0.149436 | 0.180987 | +21.11% | 5.374488 | 4.283385 |
| control / batched | 0.148340 | 0.180293 | +21.54% | 5.428097 | 4.309233 |

Median steady throughput is **0.149436 → 0.180987 graphs/s (+21.11%)**;
median graph time **6.691849 → 5.525265 s**, and median trimming
**5.374488 → 4.283386 s**. Every pair improves.

| Per complete full-size graph | Control | Batched |
| --- | ---: | ---: |
| Kernel dispatches | 5,153 | 1,541 |
| Trim dispatches | 4,096 | 512 |
| Gather dispatches | 32 | 4 |
| `clFinish` calls | 777 | 0 |
| Blocking reads | 777 | 646 |
| Blocking completion API calls (sum) | 1,554 | 646 |
| Device payload, bytes | 7,792,230,408 | 7,792,230,408 |
| Sampled peak used VRAM, bytes | 7,891,877,888 | 7,891,877,888 |

Peak used VRAM is **7.350 GiB**, identical in all six arms. The raw legacy
`synchronizations` counter reports control finish checkpoints and batched reads;
the separate API counts above provide the consistent comparison. The largest
unprofiled waits were 0.432870 s control and 0.432854 s batched.

Whole-arm mean **PPT** readings ranged 63.60–65.76 W control and 84.40–85.72 W
batched. These include warmup and teardown and are not steady-state board power.
The hardware sensor update cadence is unknown; the supervisor's integration omits
the final unsampled interval. No board-power, wall-energy or graphs/J claim is
made. The timing improvement does not establish an energy-efficiency improvement.

**Next measured bottleneck:** GPU trim execution, particularly the first 32
endpoint passes (82.6% of profiled trim kernel time). No separate attribution to
atomics, classification or memory bandwidth was measured. No second optimization
pass was performed. [Sanitized measurements and setup failures](../benchmarks/phase3c-opencl-batching.json).


Each arm warms persistent resources on synthetic nonce 40, then measures nonces
41 and 42. Three alternating pairs use order **control/batched, batched/control,
control/batched**, with the same executable and budgets. Throughput is two complete
graphs divided by their summed solve time, including CPU cycle recovery and proof
verification. Warmup, JIT and initial allocation are excluded; timings are short
warm samples, not long-duration stability qualification or a comparison to another
miner. The older 0.1285 graphs/s startup-inclusive result is a different boundary.

`tools/opencl_compare.py --run --pci-bus <verified-bdf> --output <new-json-file>`
reproduces this sequence using the existing read-only thermal/duration supervisor.
Each arm has a 90-second watchdog and an 80-second CLI deadline. The harness waits
up to ten seconds for deferred VRAM reclamation before starting another process;
it never relaxes the solver's 512 MiB reserve. Partial results are retained, and
`--resume` requires the same binary/configuration and preserves completed arms.

## Validation, scope and limitations

Three focused native-build OpenCL CTest checks and five disabled-build OpenCL
checks pass. The optimized reduced native suite passes **80 assertions**, including exact CPU
survivor/proof parity, two/four-shard addressing, small chunks, cold/warm
cancellation, work limits, overflow rejection and reuse. New host checks verify
that opting into batching/profiling leaves the memory plan unchanged. Ordinary
CTest invocations do not execute GPU kernels.

Full-size control capture passes **32 assertions**. A separate optimized process
passes **41 assertions**: all **132,054** survivor triples match the saved control
exactly, the known nonce-41 proof is accepted by the unchanged official Swap
oracle, and full trim cancellation followed by reuse preserves the result. The
capture/compare test flags operate only on synthetic survivor files.

Two initial comparison setups hit the enforced free-VRAM reserve during immediate
reallocation: one in-process and one immediately after a previous process exited.
No reserve was bypassed. Waiting for reclamation and using separate processes
resolved the validation setup. One harness proof-text check expected `ok` while
the CLI reports `valid`; the completed control arm was independently reviewed,
retained and resumed without repeating GPU work. This introduced a gap between
the first pair’s arms; each arm still used its own identical warmup. These outcomes remain recorded
in the receipt.

All execution used the PCI-verified development GPU with duration limits and
read-only sensors. Frontier inference retained its original process and remained
active. No Frontier kernels, hardware controls, new packages, remote internet
access, live mining, main merge, NVIDIA changes or infrastructure changes occurred.
No additional upstream source or dependency was imported; existing per-file
Tromp GPL alternative/notices remain intact. New profiling, orchestration and
benchmark glue are original project code.
