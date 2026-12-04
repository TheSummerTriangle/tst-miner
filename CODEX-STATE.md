# Codex state — Phase 2B.1 complete

- Worktree TST-Miner-cuda-trimming; branch phase2b/cuda-trimming; base/previous
  code commit 8ebdeb9. Completion commit is HEAD (git log); no merge.
- One optimization: SM 8.6 bounded batches of 32 same-stream trim operations;
  legacy env switch and optional sampled CUDA-event profiling retained.
- Native build, 1228 host assertions, 15 native CPU differential/oracle/resource/
  cancellation assertions and four focused sanitizers pass. Racecheck small-chunk
  attempts hit unchanged deadline; production-sized sanitizer run passes.
- Three alternating A/B pairs: median trim 3.8205269 → 2.6901175 s (1.420×),
  graph 4.3288528 → 3.2054419 s; max sampled VRAM 6865 MiB both paths. No 2× claim.
- Receipt docs/CUDA-TRIMMING.md; private logs retained outside Git.
- Mainnet fixture/consensus, stability/release gates open. No live mining, daemon
  restart, merge, settings or Vega infrastructure changes.
- Next: commit/push then stop; recommended active-edge compaction is future work.
