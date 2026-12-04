# TST Miner — development instructions

## Scope and recovery

- Workspace: `~/TST-Miner`; repository: `TheSummerTriangle/tst-miner`.
- This is an independent project. Do not modify Vega.cpp, Vega Control Center,
  existing MCP infrastructure or unrelated workloads as part of this project.
- Read this file, the current checkpoint below and only the relevant documents.
  Inspect Git status and preserve pre-existing work before editing or switching.
- Use isolated branches/worktrees for subsequent implementation and explicit file
  ownership when multiple contributors work concurrently.
- The roadmap records direction; it does not authorize every future milestone.
- Keep work narrow. No package installation, remote hardware changes or mining
  runs are authorized by a research or documentation assignment.

## Non-negotiable product behavior

- Permanently zero developer fees. No hidden fee destinations, fee scheduling,
  diverted nonces, undisclosed donations or bundled fee miners.
- No mandatory accounts, telemetry, advertisements or proprietary services.
- Never request or ingest private keys, private view keys, seeds, wallet files or
  wallet passwords. Use public receiving addresses and external official wallets.
- Installation, first launch, discovery, updates, synchronization and tests must
  never start mining. Require an explicit mining start from the user.
- Bind node RPC, control APIs and pool services to localhost by default. LAN
  access is opt-in to a selected interface with worker access controls; never
  silently open a firewall, enable UPnP or expose an administration endpoint.
- GPU discovery and monitoring are read-only. Kernel tuning requires an
  authorized mining session; clock, voltage, fan and power-limit changes need
  explicit hardware-control consent, bounded settings and restoration.
- Preserve existing host safety protections and other workloads. Hardware listed
  as available is not permission to stop production or run a benchmark.
- Supervise GPU runs with duration limits, sensor checks, thermal stops and safe
  cleanup. Never disable vendor protections or claim support from detection alone.

## Correctness, provenance and publication

- Cuckaroo29s is not interchangeable with Grin's other PoW variants. Match the
  pinned Swap verifier, byte order, nonce partition and 32-edge proof format.
- Establish CPU verification and deterministic fixtures before GPU optimization.
  GPU results must pass independent CPU verification before submission.
- Reuse suitable code only after a per-file license/provenance decision recorded
  in `docs/UPSTREAM.md` and `third_party/README.md`. A repository badge is not a
  license decision. Preserve copyright and license notices; do not claim upstream
  code as ours. Never copy code with unclear or incompatible licensing.
- Never import legacy reference-miner connection/fee controllers or opaque PTX,
  WASM or solver binaries. Rebuild admitted source with recorded toolchains.
- Keep hardware targets distinct from verified combinations of model, OS, driver,
  backend and release. No fabricated or extrapolated benchmark results.
- Use the benchmark methodology; compare the same algorithm, hardware, settings
  and measurement boundary. Record failures, missing sensors and incomplete runs.
- Public history must contain no tokens, credentials, private host details,
  personal paths, raw private pool traffic or wallet secrets. Redact benchmark
  identities and use synthetic fixtures.
- Stage explicit files only; no `git add .`, destructive resets or force pushes.
  Publication requires task authorization. Preserve upstream license obligations
  and supply corresponding source for distributed derivative binaries.
- Use focused checks that exercise changed behavior. Do not repeat completed
  qualification or launch broad benchmark sweeps without a scoped reason.

## Current checkpoint

Phase 2B.5 complete on phase2b/cuda-bucketed, based on 3638ca7. Bounded Tromp-style
bucket/shared counting prototype is opt-in only (`--bucketed`); rejected as default.
Three alternating three-graph pairs: median steady control/bucket throughput
0.809102 / 0.788755 graphs/s, graph 1.235939 / 1.267821 s, trim 1.038583 /
1.074205 s; sampled VRAM 6856 / 6858 MiB. All three regress; retain persistent
exact-degree control and active compaction; two-bit classification stays disabled.
Prototype reuses degree storage for original IDs, adds 1,050,636 metadata bytes,
and fails closed on bucket overflow/population mismatch. Seed 0 nonce 41 recovers
the exact retained 32-edge synthetic proof on both paths (official Swap accepts);
132,054 exact final survivors agree. This is NOT the historical mainnet fixture.
1272 host, 394 control / 398 bucket native assertions, five focused CTest checks,
and four focused sanitizers pass. Next measured prototype cost is combined shared
count/filter (479 ms across eight early passes, including endpoint gathers).
See docs/CUDA-BUCKETED.md and benchmarks/phase2b5-bucketed.json. Historical mainnet
fixture/consensus/stability/release gates remain open. No Atlas operations, mining,
merge, daemon restart, system changes or Vega modifications. Commit/push and stop;
no further optimization authorized.
