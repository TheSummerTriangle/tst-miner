# Phase 2G.4 — CUDA V2 redundant per-pass reset synchronization: rejected

Base **72f0cbb** (solver tree equal to accepted **07c6fbd**; the 2G.3 negative
receipt is part of history). Prototype commit **d39a308**, removed again by
**101c64b**; both stay on `phase2g/cuda-execution-efficiency`. The default
tree is unchanged. V1 and all kernels are untouched.

## Bottleneck evidence

The executor's own per-graph statistics (nonce-41, 29 bits, 64 rounds =
128 side passes) record **275 synchronizations and 389 transfers**. Of
these, 127 synchronizations and 127 status copies are provably redundant:
`reset_counter()` runs after the preceding `counter()` already synchronized
the stream and validated the sticky error word, and no V2 chunk call queues
work in between — the synchronize observes an empty queue. At Windows WDDM
host cost (~10–15 µs for an empty synchronize plus a 4-byte pageable
device-to-host copy) this is ~1.3–1.9 ms per graph of pure host overhead
inside the trimming timer. The same fixed per-pass chain also floors the
late passes (0.123 ms/pass at 4–195 edges/bucket in the 2G.2 pass curve).

The accepted AMD OpenCL solver pipelines per-pass status with in-order
8-byte staging copies consumed at batch boundaries and short-circuits its
finish when the queue is clean. Full adoption of that scheduling (or CUDA
Graph replay of the per-pass `[memset, memset, kernel]` chain) requires the
host round loop to accept deferred per-pass removed counts, which conflicts
with the native validation harness: `DifferentialNative` and
`CancelNativeWork` wrap the executor per pass and require exact per-pass
`counter()` returns (cancellation stage 4 fires inside a `filter` call;
`trim_passes==4/==2` are asserted). A batched path the harness cannot wrap
would ship untested, so those designs were not adopted. The bounded,
harness-compatible subset — dropping the redundant reset synchronize and
status copy, keeping every fail-closed check one call later at the same
pass's `counter()` — was measured instead.

## Change

`V2Executor::reset_counter` no longer calls `check_status()`. The 4-byte
counter clear is unchanged. Stream ordering already guarantees the trim
kernel follows generation and the previous pass; any error raised by
generation or a queued kernel remains fail-closed and is still read by the
same pass's `counter()` `check_status`. Cancellation, reuse and the host
loop are untouched.

## Correctness (prototype binary)

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01:

- 403 native V2 reduced assertions pass, including forced generation,
  destination and hash overflow, cancellation of queued trimming and
  stale/reused job identity.
- Standalone nonce-41 (29-bit, seed 0): 132,054 survivors and the identical
  32-edge proof, equal to the retained officially accepted seed-0 nonce-41
  proof; identical work steps (207,233,285,477) and trim passes; sampled peak
  7,886 MiB, returning to 0 MiB.
- All four benchmark pairs: 28/28 graphs per process, every graph identical
  between modes (nonce, status, survivors, trim passes, work steps,
  candidates). Synchronizations 275 → 146, transfers 389 → 260. The
  historical mainnet fixture gate remains **OPEN**. Compute Sanitizer was
  not run: the prototype was rejected and removed.

## Measurements

Control: `e712bb20…4e1`. Experiment: `e6ac08de…3e5`. Method unchanged from
2G.2/2G.3: 28 graphs per process, nonces 0–27, seed 0, 29 bits, window =
completion 4–27, ~0.2 s polling (±3%), trapezoidal gross board energy, idle
GPU before each process, 80 °C thermal stop, 120 s watchdog. Screen s1 ran
control-first; m1/m3 ran sync-first, m2 control-first.

| Pair | Order | d GPS polled | d steady GPS | d trim | d graphs/J |
| --- | --- | ---: | ---: | ---: | ---: |
| s1 | ctrl-first | −1.65% | −0.11% | −1.60% | −1.91% |
| m1 | sync-first | +0.89% | +0.93% | −2.09% | +0.78% |
| m2 | ctrl-first | −2.20% | −0.14% | −0.21% | −2.70% |
| m3 | sync-first | +0.35% | +0.08% | −0.35% | +0.46% |
| **mean** | | **−0.67%** | **+0.19%** | **−1.06%** | **−0.87%** |

Aggregate control → sync-drop: polled 2.9214 → 2.9020 graphs/s; steady
2.9275 → 2.9330; trim 0.157918 → 0.156239 s; mean board power 250.19 →
250.68 W; graphs/J 0.011678 → 0.011577; generation/recovery unchanged.
Peak VRAM identical at 7,886 MiB; maximum temperature 48.4 °C.

## Decision

**Reject and remove.** The change performs exactly as designed — trimming
−1.06% (4/4 pairs, ~1.7 ms/graph, about ten times the same-binary trim
spread), synchronizations −47%, transfers −33% — but no end-to-end metric
moves beyond noise: steady GPS +0.19% (2/4 pairs), polled GPS −0.67%,
graphs/J −0.87%, board power +0.5 W, VRAM unchanged. At steady state the
GPU, not the ~13 µs/pass host chain, is the binding constraint, so the
phase bar of rejecting improvements within measurement noise applies. The
prototype stays reachable at d39a308 in branch history. Larger host-side
gains need AMD-style deferred per-pass status consumption, which the
per-pass native validation harness currently precludes; that would be a
harness evolution decision, not a quiet executor change. No further
optimization was attempted. No live mining, merge, AMD work, hardware
tuning, or system or Vega change.
