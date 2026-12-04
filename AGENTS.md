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
- GPU discovery and monitoring are read-only. Phase 3B explicitly authorizes
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  Clock, voltage, fan and power-limit changes need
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

Phase 3B complete on phase3b/opencl-solver, based on phase3a/opencl-amd 7428288.
Functional AMD OpenCL Cuckaroo29s solver: compact sharded endpoint buckets,
LDS two-plane leaf peeling, persistent resources, batched dispatch, checked
capacity and deferred original-ID recovery, bounded CPU 32-cycle search and
independent proof verification. Native execution requires verified PCI identity;
Frontier Edition is prohibited. Target: dedicated Vega 64, 56 CU, 8 GiB.
79 reduced native assertions cover CPU survivor/proof parity, 15/16-bit sharding,
cold/warm cancellation, reuse, work bounds and fail-closed overflow.
One bounded 29-bit seed-0 nonce-41 graph completed: 132,054 survivors, retained
known synthetic proof accepted by the unchanged official Swap verifier.
7.782739 s including startup (0.128489 graphs/s), generation 1.478882 s,
trimming 5.478868 s, deferred recovery 0.533183 s, CPU recovery 0.102179 s.
Sampled VRAM peak 7,889,776,640 bytes; device payload 7,792,230,408 bytes.
Next measured bottleneck is trimming; no individual-kernel attribution measured.
PPT sensor is not established board power; no board/wall graphs/J claim.
Historical mainnet fixture gate remains OPEN. See docs/AMD-OPENCL-RESEARCH.md
and benchmarks/phase3b-opencl-solver.json for provenance, dependencies, checks
and limits. Offline native execution was explicitly authorized for this phase.
No live mining, Frontier kernels, inference restart, NVIDIA worktree changes,
hardware controls, infrastructure changes or main merge. Commit, push and stop;
no further optimization or broad benchmarking authorized by this checkpoint.
