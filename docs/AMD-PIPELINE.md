# AMD pipeline utilization — Phase 3C.5

One retained optimization from accepted `6beffb1`: a **two-entry device status
pipeline**. Control flags remain `--batched --early-trim --hash-batch
--kernel-efficiency`; add **`--pipeline`** to opt in. Three matched pairs improve
median throughput **0.866461 → 0.967324 graphs/s (+11.64%)** with unchanged device
payload and **7.349 GiB** sampled peak VRAM. Kernel source is unchanged. The
historical mainnet fixture gate remains **OPEN**.

## Profile and decision

A fresh warmed nonce-41 control profile measured:

| Stage | Wall s | Device command execution s |
| --- | ---: | ---: |
| Generation | 0.384861 | 0.282269 |
| Trimming | 0.674240 | 0.362165 |
| GPU recovery, including gather/hash/read | 0.320298 | Recovery kernel 0.208923 |
| CPU cycle recovery and verification | 0.098556 | CPU only |

The device command span was **1.379092 s**, with **0.940545 s** of command
execution and **0.438546 s** of gaps. Gaps preceding fills and reads accounted for
0.160427/0.113279 s. After the first eight trim passes, 120 passes took
**0.405383 s wall / 0.116658 s device**. These measurements identify short-work
completion/command submission overhead as the largest measured avoidable cost.
Host waits overlap execution; they must not be added to device durations.

Transfer instrumentation records **261 status reads carrying 2,088 bytes** and
one **1,584,648-byte survivor read**. The survivor copy took about **5.25 ms**;
CPU recovery took about 99 ms. The bulk copy is small compared with repeated
status/completion costs. Payloads are API byte counts, not physical PCIe bus
counters or a bandwidth measurement.

A bounded event-driven prototype queued nonblocking status reads and waited on
the last completion event of each pair. It passed 107 reduced assertions and
reduced the diagnostic command span to 1.297698 s, but retained all 262 host
reads and borrowed host-memory/event lifetimes. Independent review proposed
capturing status in idle device storage instead. The selected version measured
1.297718 s, halved the relevant host-read calls and avoids asynchronous host
borrowing. Its similar elapsed time and simpler lifetime contract justified
selection. The event prototype is measured and removed.

| Warm nonce-41 diagnostic | Control | Event prototype | Selected staging |
| --- | ---: | ---: | ---: |
| Complete graph s | 1.478281 | 1.403011 | 1.406920 |
| Device command span s | 1.379092 | 1.297698 | 1.297718 |
| Device gaps s | 0.438546 | 0.368642 | 0.402487 |
| Host read calls | 262 | 262 (248 nonblocking) | 138 |
| Read-command device s | 0.082688 | 0.086670 | 0.043803 |

The selected version adds 248 tiny device copies (0.003603 device s). Its extra
profiling events also perturb Rusticl; performance claims use the unprofiled
pairs below. Generation/trim/gather/hash/recovery kernel execution divided by the
profiled command span rises **61.9% → 65.0%**. This derived timeline fraction is
not a hardware occupancy measurement.

## Queue dependencies and bounds

One in-order queue preserves this sequence:

```text
kernel A → copy status 8 B → kernel B → copy status 8 B
         → read both snapshots 16 B → CPU validates both
```

The host prepares the second work item before needing the first status result.
GPU commands remain ordered; no concurrent-kernel or DMA/compute overlap claim
is made. No second compute queue or cross-graph CPU/GPU concurrency is added.
CPU recovery remains serial because it consumes completed host records; broader
resource/statistics ownership changes were not needed for this optimization.

The snapshots reuse the first 16 bytes of existing storage:

- **Generation:** `b[0]`, unused until trimming writes it.
- **Late trimming:** tail storage, unused until checked gather overwrites it.
- **Recovery:** `b[0]`, unused after gather/hash. Recovery reads tail/table/records.

There is **no new device allocation**. The host memory plan increases by **16
bytes** for two status records. A tail smaller than 16 bytes uses synchronous
trimming. Both snapshots are consumed in order; sticky error flags reject the
graph before output. Every queued kernel retains its original bounded loads and
appends, so an overflow in the first pass cannot make the queued second pass
write out of bounds.

Work windows are explicit:

| Checkpoint | Control | Pipeline |
| --- | ---: | ---: |
| Generation/recovery, maximum default edges | 8,388,608 | 16,777,216 |
| First eight trim passes | One 32,768-bucket pass | Unchanged |
| Later trim work | One pass | At most two passes / 65,536 buckets |
| Gather | 8,192 buckets | Unchanged |

Stop and work-budget checks still precede/follow each dispatch. A stop or budget
exit with one snapshot pending drains the queue before reuse or destruction.
A pair can execute one extra stable/empty pass already queued; actual passes are
counted and the configured pass limit is never exceeded. Both removed counts
are checked before final survivor selection, including stability reached on the
first result of a pair. Profiling labels such rows with `pass_count=2`; `pass`
is the final index and wall/kernel times cover the pair.

Full nonce-41 accounting changes **262 → 138 host reads**, including **261 →
137 status reads**, with **124 paired completions** and **248 device copies**.
Status D2H payload remains 2,088 bytes; device copies add 1,984 bytes. Kernel
launches remain 261, fills 262, trim passes 128 and complete-graph `clFinish`
calls zero. Hash arithmetic, odd strides, capacities and independent verification
are unchanged.

## Three alternating pairs

Each arm uses the same final binary, warms nonce 40 and measures 41/42 with
persistent resources. Events are disabled. Timing includes complete GPU work,
CPU recovery and proof verification, excludes startup/JIT/allocation and warmup.
All **18 graph attempts complete**.

| Pair order | Control graphs/s | Pipeline graphs/s | Paired gain | Control trim s | Pipeline trim s |
| --- | ---: | ---: | ---: | ---: | ---: |
| control / pipeline | 0.884648 | 0.967324 | +9.35% | 0.467275 | 0.417707 |
| pipeline / control | 0.866461 | 0.951545 | +9.82% | 0.477908 | 0.431538 |
| control / pipeline | 0.857484 | 0.984157 | +14.77% | 0.488350 | 0.412600 |

Median rate gain is **11.64%**; median paired gain is **9.82%**. Every pair
improves. These short warm samples do not establish stability qualification.

| Metric (median of arm means unless noted) | Control | Pipeline |
| --- | ---: | ---: |
| Complete graph s | 1.154120 | 1.033780 |
| Generation wall s | 0.320754 | 0.304605 |
| Trimming wall s | 0.477908 | 0.417707 |
| Deferred recovery wall s | 0.246678 | 0.203159 |
| CPU recovery wall s | 0.104001 | 0.105292 |
| Survivor read host s | 0.005250 | 0.005298 |
| Device payload bytes | 7,791,706,120 | 7,791,706,120 |
| Sampled peak used VRAM bytes | 7,891,386,368 | 7,891,386,368 |
| Maximum benchmark checkpoint wait s | 0.126951 | 0.127133 |
| Maximum edge / junction / memory C | 33 / 40 / 37 | 34 / 42 / 37 |
| Whole-arm mean PPT range W | 72.50–75.50 | 86.44–88.00 |

PPT rises under the unchanged `auto` policy. It is **not established board
power**; the whole-arm window includes startup, warmup and teardown, with unknown
sensor update cadence. No graphs/J or board/wall energy claim is made. PWM stayed
102/255 (40%), RPM 2,358–2,379 across all arms. No hardware settings were changed.

## Utilization observations

Read-only observations use the existing 0.2-second sampler:

| Observation | Control | Pipeline |
| --- | ---: | ---: |
| Whole-arm GPU busy mean / median % | 60.72 / 73 | 60.76 / 78 |
| Whole-arm samples | 60 | 54 |
| Busy ≥50%: median reported busy % | 78 | 84 |
| Busy ≥50%: GPU clock median MHz | 1,107 | 1,180 |
| Busy ≥50%: HBM2 at 800 MHz | 34/45 (76%) | 33/39 (85%) |

The whole-arm busy mean is effectively unchanged, despite higher median busy,
clock observations and useful throughput. Faster GPU work leaves the serial CPU
portion and startup gaps in a shorter arm. These asynchronous observations do
not establish higher hardware occupancy or a phase-aligned utilization rate;
no such rate is claimed. Memory-busy telemetry remains missing. The receipt
keeps all samples; no missing reading is replaced with zero.

## Correctness and safety

- **121 reduced native assertions** pass: CPU survivor/proof parity, work limits
  with one snapshot pending, cancellation with one/two pending late snapshots,
  exact reuse, forced paired overflow, tiny-tail fallback and paired stability.
  New unwind tests run with profiling both off and on. A reduced 10-bit fixture
  (seed 0, nonce 3) reaches stability during the first snapshot and correctly
  completes/counts 30 passes with two unchanged survivors.
- **41 full control / 61 selected assertions** pass: all **132,054** nonce-41
  survivor IDs/endpoints match the accepted checksum, known 32-edge proof
  recovery succeeds, and the unchanged official Swap verifier accepts.
  Survivor SHA-256 remains
  `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
- Densest-pass cancellation returns in **0.127084 s**, maximum wait **0.127025 s**;
  queued late-pair cancellation returns in **0.011527 s**. Both full cancellations
  reproduce exact survivors/proof on persistent reuse. Completed maximum waits
  and cancellation retain the **one-second validation gate**; this is not a
  worst-case latency guarantee for other graphs/drivers/hardware.
- Seven native-build and six SDK-disabled focused CTests pass, including
  independent consensus/arithmetic and synthetic proof checks. Ordinary CTest
  starts no GPU kernels or fan writes.

The independent Vega 64 fan controller, vendor protections, thermal thresholds
and existing bounded supervisor remain active. Frontier inference retains its
original process and fan workload. Target VRAM returns to 8,355,840 bytes; no
default route or external target networking is enabled. MCP task ownership and
both dormant queued records are preserved. Registered workers remained offline;
independent read-only review checked queue dependencies, idle storage and unwind.
No healthy-service restart, infrastructure change, clock tuning, live mining,
main merge or NVIDIA worktree change occurred.

Reproduce the explicit offline comparison with a verified development PCI BDF:

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --pipeline \
  --pci-bus <verified-bdf> --output <new-result.json>
```

[Sanitized receipt, profiles and activity traces](../benchmarks/phase3c5-opencl-pipeline.json).
[Per-file provenance](../third_party/README.md#phase-3c5-amd-pipeline-utilization).
Historical mainnet fixture and live interoperability gates remain open. Phase
3C.5 ends with this one retained status pipeline; further work needs a new task.
