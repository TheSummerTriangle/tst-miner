# TST Miner — development instructions

## Scope and recovery

- AMD workspace: the dedicated AMD worktree; repository: `TheSummerTriangle/tst-miner`.
  NVIDIA development runs concurrently in a separate worktree; do not modify it.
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
- GPU discovery and monitoring are read-only. Phases 3C.2–3C.5 and 3D.1 explicitly authorize
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  The independent Vega 64 fan controller is explicitly authorized for Phases 3C.2–3C.5 and 3D.1.
  Other clock, voltage, fan and power-limit changes need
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

Phase 3D.1 complete on phase3d/opencl-kernel-optimization from accepted 13749bf.
Control: --batched --early-trim --hash-batch --kernel-efficiency --pipeline.
Add --shard-indexing for power-of-two endpoint shard addressing: division and
remainder become shift/mask in load/append helpers. Original operators remain
control. No allocation/layout/stride/capacity/hash/consensus/work-bound changes.
One experiment; three short alternating pairs all improve (+3.35%, +11.21%,
+2.93%). Median control/experimental 0.973364/1.008079 graphs/s (+3.57%); median
graph 1.027365/0.991986 s, generation 0.306630/0.276117 s, trim 0.412038/0.404128 s.
Reused 3C.5 profiles; correctness-run trim device 0.357499->0.324985 s but first
trim 0.125126->0.130708 s regresses. No per-kernel/occupancy/register claim.
126 reduced assertions; 43 control/63 experimental full assertions: exact 132054
survivors/accepted checksum, nonce-41 proof, unchanged official Swap accepts.
Densest cancel 0.131177 s/max wait 0.131090 s; paired cancel 0.011399 s; exact reuse.
One-second validation gate preserved. Six native/eight SDK-disabled focused
CTests pass; no packages installed. Payload 7,791,706,120 B unchanged; sampled peak
7,891,386,368/7,889,813,504 B (7.349/7.348 GiB). PPT mean ranges 85.83–87.06 /
83.53–88.88 W are whole-arm PPT, not board power; no graphs/J claim. Maximum
edge/junction/memory 35/43/39 C both paths. Healthy existing fan 40%, auto policy,
no settings writes. Frontier original inference/fan preserved; target no default
route; used VRAM reclaimed to 8,355,840 B. Registered workers offline/undisturbed;
no infrastructure/NVIDIA/main/live-mining changes. Historical mainnet gate OPEN.
See docs/AMD-SHARD-INDEXING.md and benchmarks/phase3d1-opencl-shard-indexing.json.
Commit, push and stop; no further optimization/benchmark authorized.
