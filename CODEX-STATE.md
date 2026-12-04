# Codex state — Phase 2D V2 feasibility complete

- Assignment complete: one CUDA V2 prototype, essential offline validation and
  matched measurements. Branch pushed to origin; no further work authorized.
- Branch phase2d/cuda-v2, isolated worktree TST-Miner-cuda-v2, base dbd7f4a.
  Last code commit **2b4d073**; final documentation/state commit is separate HEAD.
- Opt-in --v2 SM 8.6 executor: direct endpoint bucket generation, checked
  asymmetric ping-pong buffers, shared two-plane degree classification, fused
  trim/rebucket and exact endpoint-hash/nonce regeneration at recovery. Existing
  solver/consensus gates retained; V1 default and rejected switches unchanged.
- 1278 host assertions, 403 V2 native assertions, 396 V1 native assertions,
  five focused CTests and five CLI plan/conflict checks pass. Four focused
  sanitizers each pass 403 assertions with zero findings/leaks. Forced generation,
  destination, hash and tail overflow plus queued/stale cancellation covered.
- Final-binary nonce-41: nine assertions, 132054 exact survivor IDs/endpoints,
  same retained proof, independent official Swap acceptance. Historical mainnet
  fixture gate remains OPEN; no release/mainnet acceptance claim.
- Three alternating V1-direct/V2 pairs, 28 graphs/process, all 168 complete.
  Aggregate measured windows: V1 0.84724 GPS / 244.47 W / 0.003466 graphs/J;
  V2 1.08220 GPS / 182.17 W / 0.005941 graphs/J. +27.73% GPS, +71.42% graphs/J.
  VRAM 7882/7886 MiB sampled; maximum temperature 49.97°C; returns to 0 MiB.
  3 GPS target not achieved. V2 device payload 8060665864 bytes, combined bound
  8072726920. Full receipt docs/CUDA-V2.md and benchmarks/phase2d-cuda-v2.json.
- Remaining architectural cost: ~0.6865 s trimming, 65536 trim launches and 2343
  waits/graph. Recommended later task: bounded bucket-based launch scheduling
  independent of V1 dense chunks, with empty-bucket avoidance; requires new task.
- Tromp GPL alternative/per-file scope documented; no GGM3 source imported.
  Atlas stays internet-offline. No mining, merge, daemon restart, tuning,
  network/system/production or Vega infrastructure changes. No blockers.
- Benchmark binary SHA256 fca8480173423004d3ed7020ca7cbe09a57be0e46d90b8dfa2591f710aac90b2.
  Private scripts/raw receipts /tmp/tst-v2 and existing Windows toolchain area;
  Windows SFTP download truncated at 200 KiB; legacy SCP copied the complete
  653312-byte results archive, all contents extracted/parsed. No system changes.
- Published code 2b4d073 and results c42d04b on origin/phase2d/cuda-v2.
  This final state-only commit is separate HEAD.
- Exact next action: report actual results and stop. No pending task or blocker.
