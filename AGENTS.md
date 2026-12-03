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

Phase 1B CPU reference solver/offline harness is complete on branch
`phase1b/cpu-solver`, based on Phase 1A code commit `c33d34a`. Development worktree:
`~/TST-Miner-phase1b`. The original `~/TST-Miner` worktree, its pre-existing local
AGENTS edits and its capture binaries were preserved. Do not merge this branch
or other unaccepted consensus-dependent work into main.

Implemented standard C++20 single-thread CPU reference DFS, deterministic synthetic
jobs, bounded memory/work/candidate handling, cancellation and JSON timing/GPS/
workspace/RSS measurements. The offline CLI requires `--run` and refuses full-size
CPU graphs. Header/key/block64 semantics remain Swap-specific. Only small reduced
graphs were executed. Admitted algorithm attribution and reduced-only oracle
modifications are recorded in `third_party/README.md` and `docs/CPU-SOLVER.md`.

Essential checks: build passed with one compiler job at nice 19; four applicable
CTest suites passed (608 + 204 existing assertions, 227 solver + 20 solver-CLI
assertions). The authoritative mainnet-positive fixture gate remains present and
was explicitly excluded, not disabled or marked passed. A deterministic synthetic
10-bit/32-edge fixture (seed 0, nonce 18) passed the modified 10-bit official-code
oracle and was rejected by the unchanged 29-bit mainnet oracle. The 64-graph
10-bit discovery/measurement receipt is `benchmarks/phase1b-smoke.json`.

Phase 1A acceptance is still blocked pending an authoritative historical mainnet
proof. The user reports a separate local official node syncing toward 555555 with
automatic capture. **Do not monitor, query, stop, reconfigure or otherwise interfere
with it for Phase 1B.** No node/infrastructure work, live mining, full-size solve,
GPU kernels, GUI or public-pool hosting was performed in this assignment.

Stop after committing and pushing Phase 1B. Future work needs a scoped assignment;
mainnet compatibility, 29-bit solver execution/yield, Windows execution and GPU
support remain unverified. Do not relabel reduced synthetic cycles as mainnet.
