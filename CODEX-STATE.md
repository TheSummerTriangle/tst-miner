# Codex state — Phase 2B.3 complete

- Worktree TST-Miner-cuda-locality; branch phase2b/cuda-locality; accepted base /
  previous code commit a05bd02. Completion code/state commit identified by git log
  on this branch; committed together. No merge.
- Dominant early dense phase: degree count (472.725 ms instrumented sum across
  eight partition passes, versus 221.556 ms filter). Global two-bit locality
  candidate regresses all three alternating pairs; opt-in TST_CUDA_LOCALITY_BITS.
  Exact-degree control, batching and active compaction remain default.
- Median control/candidate: trim 1.0066736 / 1.0544329 s; graph 1.5418413 /
  1.5708019 s; throughput 0.6485752 / 0.6366175 G/s; sampled VRAM 6856 MiB both.
- Native Release build; 1228 host/emulated assertions, 209 native assertions on
  each path (exact per-partition survivor differential, CPU proofs, cancellation).
  Candidate all four focused sanitizers pass. Final selector-only rebuild and
  native checks pass both paths. Receipt docs/CUDA-LOCALITY.md; private raw logs
  outside Git. No additional allocation or second optimization.
- Next measured bottleneck remains scattered early dense degree counting.
  Mainnet fixture, full-size positive recovery and other acceptance gates open.
- Atlas offline. No live mining, settings/system changes, daemon restart, Vega
  modification or merge. No cross-agent dependencies/blockers. Next action:
  commit/push this focused pass and stop; no further development authorized.
