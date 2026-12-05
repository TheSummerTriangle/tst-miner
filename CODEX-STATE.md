# Codex state — Phase 2H.2 V3 staged seeding complete

- Assignment complete: one CUDA V3 staged-seeding prototype on
  `phase2h/cuda-staged-seeding`, base 478be1c, prototype commit 194e7fe.
  Branch pushed to origin; no further work authorized.
- Faithful source-partitioned two-level staged generation (Tromp mean.cu
  SeedA/SeedB adaptation, GPL-2.0-or-later per-file admission recorded):
  coarse row-group magazines with warp-collective grouped-reservation bursts,
  split-span refine into the exact V2 fine buckets, identical V2
  trim/hash/recover downstream. Fail-closed everywhere; no clamping, no zero
  padding, no silent loss; zero endpoints and multiplicities preserved.
- Correctness fully validated on the final binary (SHA 9ab4274c…): 1,282 host,
  403 V2 control and 406 staged native reduced assertions, exact 18-bit
  multisets, full-size nonce-41 identical (132,054 survivors, retained proof,
  official Swap oracle), staged/direct populations and fingerprints equal,
  memcheck/racecheck/synccheck/initcheck all exit 0 with zero findings.
  Historical mainnet fixture gate remains OPEN.
- Falsified on the performance gate: generation 0.283 s cold / 0.763 s steady
  vs the 0.103 s control (target < 0.085 s). Precise limitations: per-edge
  block-barrier rounds collapse latency hiding (seed_a alone 0.218 s); the
  scatter the staging removes is worth only ~15–30 ms of the control's
  generation (two-pass SipHash floor dominates — the magazines-receipt
  scatter-attribution needs revision); 12.57 GB transient+persistent demand
  trips WDDM sysmem fallback on the 12 GB card (sampled 12,000 MiB peak).
- Amdahl correction recorded: a perfect 50–60 ms staged generation would
  support ~14–18% complete-graph improvement; no trimming benefit claimed or
  measured (trim 0.165 vs 0.160 s, within noise).
- Prototype preserved on the research branch for the record; default tree
  unchanged; no merge. Retry requirements documented in the receipt: barrier-
  free magazines and a transient-VRAM-fit redesign first.
- Incidental fix on the base: missing disabled-build v2_executor stub broke
  CPU-only tst-cuda-solve links; fixed with the established stub pattern.
- Atlas stayed internet-offline throughout. No mining, tuning, AMD, system or
  Vega infrastructure changes. Machine-readable receipt
  benchmarks/phase2h2-cuda-v3-staged.json; full receipt
  docs/CUDA-V3-STAGED-SEEDING.md.
- Exact next action: report actual results and stop. No pending task or
  blocker.
