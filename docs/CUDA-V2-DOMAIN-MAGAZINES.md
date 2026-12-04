# Phase 2E — CUDA V2 Domain-Partitioned Magazine Trim

Base **0eea37e** (phase2d/cuda-v2-magazines tip), branch `phase2e/cuda-domain`.

## Problem recap

V2.2 scatter cost (from `CUDA-V2-MAGAZINES.md`):
- 4.5 GB written per graph at ~11% DRAM efficiency → ~43% peak bandwidth
- Each alive-edge append issues one `atomicAdd` to a pseudorandom bucket counter
- V1 trim does the same; this is the next identified bottleneck

## Phase 2E.1 — domain-partitioned trim (96ccf06)

Add `tst_v2_trim_domain` and `SolverOptions::domain_trim`.  Restrict each
trim block's output to a 64-bucket domain slice `[d_low, d_low+64)`.
Issue 512 serial kernel passes per trim side (once per domain).

**Flaw**: 512 passes × 32,768 source blocks × 147 KB per block = **~75 GB global
reads per trim side** (vs 4.83 GB for V2.2).  Included as reference only;
not benchmarked.

## Phase 2E.2 — shared-memory magazine trim (33822f8)

Add `tst_v2_trim_magazine` and `SolverOptions::magazine_trim`.  Single
global-memory read per source bucket; domains sweep the shared-memory cache.

### Kernel structure

```
Pass 1 — classify: build seen/degree-2 bitmaps in shared memory (4,096 B).
Pass 2 — cache:    for each source edge, write dest bucket (uint16) or
                   0xFFFF (dead) to shared dest_cache (36,864 B for cap=18432).
                   Accumulate removed count.
Domain sweep — 512 iterations over dest_cache (shared memory, no global re-read):
   • init 64 mag_count slots (256 B)
   • scan dest_cache; stage alive edges in magazine[64][14] (7,168 B)
   • flush: 1 atomicAdd per non-empty slot + coalesced burst write
```

Shared memory total: **48,416 B** — 736 B below the 48 KiB SM 8.6 limit.
(V2_MAG_DEPTH=14 chosen: Poisson(λ≈0.56) overflow probability per slot ~2×10⁻¹⁵,
negligible across all 16M domain-bucket pairs per trim side.)

### Global memory traffic comparison

| Path | Reads per trim side |
| --- | ---: |
| V2.2 (control) | ~4.83 GB (single pass) |
| Phase 2E.1 (512 passes) | ~75 GB |
| Phase 2E.2 (magazine) | ~8 GB (classify + scattered re-reads) |

V2.2 reads less per side than phase 2E.2; the magazine reduces the
per-write atomic count but adds ~93 KB of scattered source re-reads per
block from L2 cache.  Whether the atomic saving outweighs the extra
re-reads is an empirical question resolved below.

## Phase 2E.3 — native validation (pending)

**Control**: `--v2` at **0eea37e** (V2.2 two-pass streaming, `tst_v2_trim`).
**Treatment**: `--v2 --magazine-trim` at **33822f8** (`tst_v2_trim_magazine`).
Phase 2E.1 domain prototype is **not** benchmarked.

### Build instructions (Atlas / SM 8.6 Windows)

```
git checkout phase2e/cuda-domain   # or pull latest
cmake -S . -B build -DTST_CUDA_ARCH=86 -DCMAKE_BUILD_TYPE=Release
cmake --build build --target tst-cuda-solver-tests tst-cuda-tests tst-cuda-solve
```

### Reduced-size correctness (required before full-size)

```
TST_CUDA_TEST_V2=1 TST_CUDA_TEST_MAGAZINE=1 build/tst-cuda-solver-tests
TST_CUDA_TEST_V2=1 build/tst-cuda-solver-tests   # V2.2 control
```

Expected: same candidate sets at bits 10/12/14, all overflow paths fail closed,
reuse/cancellation tests pass.  Nonce-41 differential at 29 bits: 132,054
exact survivors, retained proof, official Swap verifier accepts.

### Focused sanitizers

```
compute-sanitizer --tool memcheck  ./tst-cuda-solver-tests  (TST_CUDA_TEST_V2=1 TST_CUDA_TEST_MAGAZINE=1)
compute-sanitizer --tool synccheck ./tst-cuda-solver-tests  (same env)
```

### Occupancy note

`tst_v2_trim_magazine` uses 43,296 B shared memory per block vs 4,128 B for
`tst_v2_trim`.  On SM 8.6 (96 KB max shared / SM, 4 blocks max per SM by
shared-memory):

| Kernel | SMEM/block | Max blocks/SM | Register limit |
| --- | ---: | ---: | --- |
| `tst_v2_trim` | 4,128 B | 6 (register-limited) | 6 |
| `tst_v2_trim_magazine` | 48,416 B | 2 (SMEM-limited) | TBD |

The 512-domain loop is in-kernel shared-memory work; latency hiding depends
on the reduced block count.  Trimming time should be measured directly.

### Benchmark methodology

Same as `CUDA-V2-MAGAZINES.md`: 28 graphs/process, nonces 0–27, seed 0,
29 bits, 128 passes; discard first 4, measure nonces 4–26 (23 graphs).
Order **A/B, B/A, A/B** where A = `--v2 --magazine-trim` (33822f8),
B = `--v2` at **0eea37e** (control).  Trapezoidal gross board energy.
Record gps, mean watts, gpj, mean trimming seconds, mean syncs, peak MiB.

If magazine trim is slower than V2.2 control: **retain V2.2 as default**.
Magazine path remains opt-in via `--magazine-trim`.

### Decision criterion

Accept magazine trim if:
1. All correctness gates pass (exact survivors, proof, sanitizers).
2. Throughput ≥ V2.2 control, or trimming seconds demonstrably lower.
3. VRAM unchanged.

Reject if any gate fails or magazine trim is slower without clear occupancy
or atomic-contention evidence of future improvement.

## Status

Native validation **pending**. Receipt: `benchmarks/phase2e-cuda-domain-magazines.json`.
Historical mainnet fixture gate remains **OPEN**.
