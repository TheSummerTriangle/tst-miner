# Codex state — Phase 2B.2 complete

- Worktree TST-Miner-cuda-compaction; branch phase2b/cuda-compaction; previous
  code commit/base 0a0a372; completion commit is HEAD (git log). No merge.
- Active ID compaction on SM 8.6 reuses degree/alive buffers, preserves IDs,
  fuses list emission into filters and bounds all allocations/launches. Control
  TST_CUDA_NO_COMPACTION retained. Default 1/16 threshold; 1/8 evaluated.
- Native Release build, 1228 host assertions, 17 native differential/resource/
  cancellation assertions on both paths; all four focused sanitizers pass.
- Population matches all 64 rounds. Three alternating pairs: median trimming
  2.5745834 → 1.0611729 s (2.426×), full graph 3.1127171 → 1.5973083 s;
  throughput 0.3212627 → 0.6260532 G/s. Sampled peak 6856 MiB both paths.
- Initial compaction hook median 12.7705 ms; fused filter overhead not isolated.
- Receipt docs/CUDA-COMPACTION.md; raw private logs outside Git. Prior receipts
  retained. Mainnet fixture/consensus/stability/release gates open.
- No live mining, settings/driver changes, daemon restart, Vega modification,
  merge or follow-up optimization. Next: commit/push and stop.
