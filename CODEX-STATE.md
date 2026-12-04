# Codex state — Phase 2B.7 complete

- Worktree TST-Miner-cuda-fused; branch phase2b/cuda-fused, base 48cf7ba.
  Last pre-pass code b15694d; this pass's code/state commit identified by git log.
- Added opt-in --fused-rebucket: fuse next histogram preparation into direct
  endpoint filtering; exact prefix/scatter and original IDs retained. +512 KiB
  metadata at 29 bits, no new allocation. No full fused-scatter rewrite claimed.
- 1275 host assertions; 400 fused native assertions including exact partition,
  overflow, scan boundary, reuse/cancellation; default/direct 396/400 pass.
  Full-size nonce 41: nine assertions, 132054 exact survivors, same synthetic
  proof independently accepted by official Swap. Four focused sanitizers and
  five focused CTest checks pass. Historical mainnet fixture gate remains OPEN.
- Three direct/fused pairs AB/BA/AB, 28 graphs/process; all 168 complete. Aggregate
  measured windows: direct 0.85551 GPS / 245.30 W / 0.003488 graphs/J, fused
  0.81061 GPS / 248.07 W / 0.003268 graphs/J. Peak 7882 MiB both. Regression:
  -5.25% throughput, -6.30% efficiency; retain opt-in, persistent default unchanged.
- Receipt docs/CUDA-FUSED-REBUCKET.md and benchmarks/phase2b7-fused.json.
  Raw private logs/scripts remain outside Git. No cross-agent dependencies.
- Atlas offline; no live mining, merge, tuning, daemon restart, system/network/
  infrastructure or Vega changes. No blockers. Exact next action: commit/push
  this focused pass and stop; no additional optimization authorized.
