# Phase 2H.3 — CUDA deferred CPU proof recovery: accepted

Base **5a91c9b** (accepted 2H.1). Branch `phase2h/cuda-work-elimination`.
Feature commit **90c0db2** (bounded pipelined tail); harvest-ordering fix
commit **d747068**. Default tree changes only when `--pipelined-tail` is
passed; the synchronous V2 path, V1, generation, trimming and all kernels are
untouched.

## Motive and screening

The CPU cycle-search stage runs the synchronous DFS proof recovery after the
GPU has finished: ~62 ms of a ~342 ms graph, during which the GPU is idle. The
accepted AMD OpenCL solver (commit `2cb6437`, `docs/AMD-DEFERRED-RECOVERY.md`)
gained **+17.78%** by deferring a comparable step, but its mechanism is an
eager full-range ID sweep of the whole graph. CUDA already goes further: V2
trimming emits compact survivor endpoint records, so recovery is a
survivor-bounded DFS, not a sweep. The remaining cost is the CPU search itself
on an idle GPU — pure host/GPU serialization, not redundant GPU work.

Screening rejected repeated-sweep designs (the survivor-bounded DFS is already
narrower than the AMD sweep), hardware tuning and any change that alters kernel
bytes. The only credible double-digit path was **bounded CPU/GPU concurrency**:
copy the compact survivors into solver-owned host buffers and run the exact
unchanged DFS on one worker thread while the next graph's GPU stages proceed.
This is additive host memory only (46 bytes per survivor-capacity slot,
~12 MB), no extra VRAM.

## Change

- `SolverOptions::pipelined_tail` gates the mode. When set, `solve()` still runs
  every GPU stage synchronously, then under the configuration lock copies the
  compact survivor records into a solver-owned host slot (reused across
  graphs) and parks a `std::jthread` that runs the identical `Recovery` DFS.
  The GPU workspace is released for the next graph as soon as `solve()` returns.
- Recovery was refactored onto a small `SearchSink` interface so the worker runs
  the same code as the synchronous path: `DirectSink` (byte-identical inline
  semantics) and `TailSink` (worker-owned budget, work-step and candidate
  accounting). No algorithm change, so survivor sets and proofs are identical.
- `CudaSolver::take_pending_tail()` harvests one outcome. Concurrency is
  **bounded to depth one**: at most one searching worker, and a hard FIFO bound
  of two unharvested outcomes (a third `solve()` before harvesting throws
  `invalid_request`). The next park joins the previous worker before reusing the
  slot buffers.
- Each tail carries its own job identity, nonce, cancellation `stop_token` and
  remaining `work_steps` budget; the stop token is recomputed at harvest. A
  deferred driver fault (survivor/endpoint/proof corruption) is reported at
  harvest and poisons the cached resources so they are never reused. A mid-DFS
  fault now resets `visited_` (`std::fill_n`) so a reused slot cannot carry
  stale visited marks into the next search.

## Harvest-ordering defect fixed in `d747068`

The first implementation waited on `!searching && !outcomes.empty()`. Because
the park for graph *N* spawns a fresh worker before the CLI harvests graph
*N−1*, that condition forced every `take_pending_tail()` to wait for the
**just-spawned next** tail instead of returning the **already-completed
previous** one. The worker did overlap `solve()` correctly (instrumented runs:
park wait < 5 ms every iteration), but the harvest then re-serialized the
search, hiding all of the gain: per-graph clock improved while batch wall did
not. The fix requires only that some outcome be available
(`!outcomes.empty() || !searching`), which is safe because the single-worker
invariant guarantees the deque front is the oldest completed tail:

```cpp
if (slot.outcomes.empty() && !slot.searching) return {};
slot.done.wait(slot_lock, [&slot] { return !slot.outcomes.empty() || !slot.searching; });
if (slot.outcomes.empty()) return {};
```

It still blocks for a genuine in-flight drain (nothing completed yet and the
worker is searching, e.g. a cancellation drain). FIFO order, the double-park
rejection, cancellation, deferred faults, zero-survivor trivial tails and
worker join on destruction are all unchanged.

## Correctness (clean validated binary)

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01,
`tst-cuda-solve` SHA-256 `d3b1a0e1…8787b`:

- Host: **1,437** CPU/emulation assertions pass (includes the pipelined-tail
  suite); 13/14 CTest pass; the only failure is `authoritative-positive-fixtures`,
  the **OPEN** historical mainnet gate (missing synthetic positive fixture).
- Atlas native: **403** reduced assertions on the untouched V2 control path and
  **1,224** reduced assertions on the pipelined suite pass.
- Nonce-41 full-size (29-bit, seed 0) differential, same binary: identical
  32-edge proof on both paths (equal to the retained officially accepted proof),
  132,054 exact survivors, identical work steps (207,233,285,477), trim passes
  128; `recovery_seconds` 0.0835→0.0209 (GPU stage only) with the 0.064 CPU
  search moved to the worker; sampled peak 7,886 MiB, returning to 0 MiB.
- Full-size pipelined suite: 19/19 assertions, 132,054 exact survivors, proof
  recovered, overlap batch (nonces 41–42, reused workspace), deterministic
  mid-tail cancellation.
- Population parity (seed 0, nonces 40–47): candidate edge sets identical
  between control and pipelined arms on every graph.
- Benchmark cross-check: for all **28 graphs × 3 pairs**, nonce, status,
  survivors, trim passes, generated edges, work steps and candidate edges are
  identical between arms (0 mismatches).

The historical mainnet fixture gate remains **OPEN**; reduced proofs are not
mainnet consensus qualification.

## Measurements

Method: same binary, flag-gated; 28 graphs per process, nonces 0–27, seed 0,
29 bits, 512 MiB-class window, GPU confirmed idle before each process, 80 °C
thermal stop, 120 s watchdog, ~0.2 s `nvidia-smi` polling. Three alternating
pairs (s1 ctrl-first, s2 pipe-first, s3 ctrl-first). Steady figures are the
solver's own `batch_summary` clock (excludes cold start and final drain).

| Pair | Arm | batch wall s | steady s/graph | steady GPS | batch GPS |
| --- | --- | ---: | ---: | ---: | ---: |
| s1 | control | 10.059 | 0.3425 | 2.9196 | 2.7835 |
| s1 | pipelined | 8.445 | 0.2827 | 3.5376 | 3.3157 |
| s2 | control | 10.095 | 0.3450 | 2.8990 | 2.7737 |
| s2 | pipelined | 8.436 | 0.2832 | 3.5308 | 3.3193 |
| s3 | control | 10.116 | 0.3450 | 2.8984 | 2.7678 |
| s3 | pipelined | 8.437 | 0.2841 | 3.5196 | 3.3187 |
| **median** | **control** | **10.095** | **0.3450** | **2.8990** | **2.7737** |
| **median** | **pipelined** | **8.437** | **0.2832** | **3.5308** | **3.3187** |

- Steady throughput: **+21.80%** (2.8990→3.5308 graphs/s), per-graph
  0.3450→0.2832 s (−17.9%); pairs +21.17 / +21.80 / +21.43%.
- Batch throughput: **+19.65%** (2.7737→3.3187 graphs/s), batch wall
  10.095→8.437 s (−16.4%); pairs +19.12 / +19.67 / +19.90%.
- Control reproduces the accepted ~2.918 graphs/s baseline within noise.
- Peak VRAM identical at **7,886 MiB** (sampled), device payload unchanged
  (8,060,141,576 B), workspace peak unchanged; the tail is host-side only.
- Secondary: trapezoidal board energy over the batch falls slightly
  (~2,320–2,540→~2,270–2,330 W·s, ≈+6% graphs/J); the 200 ms power sampling is
  noisy, so throughput is the primary result.

The observed ~62 ms/graph saving matches the stage clock: the 0.060 s CPU
search now overlaps the next graph's GPU generation/trimming instead of idling
the GPU.
