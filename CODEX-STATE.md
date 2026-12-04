# Codex state — Phase 2B.4 complete

- Worktree TST-Miner-cuda-persistent; branch phase2b/cuda-persistent; accepted
  base/previous code commit 0e2d6b6. Completion implementation/state commit is
  identified by git log on this branch; committed together. No merge.
- Persistent context/five device buffers/module/stream reuse enabled; exact-degree
  counting + compaction unchanged. TST_CUDA_NO_PERSISTENCE selects control;
  regressed two-bit counting stays disabled. Bounded offline CLI batches 1..128
  consecutive nonces; separate cold, steady and full-batch measurement boundaries.
- Three alternating three-graph pairs: median steady control/persistent graph
  1.5667484 / 1.2333347 s; throughput 0.6382646 / 0.8108099 G/s; trim 1.0421594 /
  1.0290947 s; sampled peak VRAM 6856 MiB both. No demonstrated cold benefit.
  Largest removed repeated cost: executor/module initialization ~147.6 ms/graph.
- 39/39 deterministic full-size graphs (seed 0, nonces 3..41), stopped at one
  recovered nonce-41 proof. Official pinned Swap verifier accepts proof and cycle
  hash; seven positive/mutation/difficulty assertions pass. Artifact in
  benchmarks/phase2b4-synthetic-positive.txt; NEVER substitutes historical fixture.
- Native Release build; 1270 host/emulation assertions, 220 native assertions on
  both paths. Exact survivor differentials, reuse/resize, stale cancellation,
  cleanup fault injection, resource budgets and CLI bounds pass. Four focused
  sanitizers pass; final cleanup-guard change revalidated with host + memcheck.
- Receipt docs/CUDA-PERSISTENT.md; private raw logs outside Git. Proof batch has
  no partial outcomes/solver-limit hits; later unsearched nonces not claimed.
- Next measured cost remains early dense degree counting. Historical mainnet
  fixture, consensus acceptance, stability and release gates remain open.
- Atlas offline; no live mining, system/settings changes, restart, Vega changes
  or merge. No cross-agent dependencies/blockers. Only remaining action is
  commit/push this pass and stop; no follow-up development authorized.
