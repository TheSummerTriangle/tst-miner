# Codex state — Phase 2C.1 complete

- Worktree TST-Miner-cuda-endpoint-locality; branch phase2c/competitive-baseline.
  Last code commit b15694d; current documentation commit identified by git HEAD.
- docs/COMPETITIVE-BASELINE.md contains sourced exact-Swap competitive reports,
  all seven requested miner/solver investigations, license/offline limitations,
  matched TST board-energy measurements and next-architecture recommendation.
- 28 graphs per default/direct run; matched 23-graph windows: 0.80951/0.85664 GPS,
  224.27/243.25 W, 0.003610/0.003522 graphs/J. Both exit 0; 56 completed summaries
  match; no candidates/overflow. Poll-boundary uncertainty about 1–2%; one short pair.
- No code optimization or third-party binary execution. Existing synthetic proof
  and sanitizer receipts reused. Historical mainnet fixture gate remains OPEN.
- Atlas offline; no live mining, driver/tuning/network/infrastructure changes,
  daemon restart, merge or Vega changes. No dependencies/blockers.
- Exact next action: commit/push documentation and stop. No further work authorized.
