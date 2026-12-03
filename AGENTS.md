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

Phase 2A CUDA preparation is implemented on `phase2a/cuda-prep`, based on
Phase 1C `9cafdaa`, in the isolated `~/TST-Miner-phase2a` worktree. No main merge.
Separate Phase 1A/B/C worktrees and existing local files are preserved.

`tst_cuda` provides optional CMake Driver API integration (default OFF), NVIDIA
identity/capability queries, explicit VRAM queries, bounded RAII allocations,
context retain/release and push/pop, cancellation and typed errors. An injectable
Driver makes resource behavior testable without CUDA. `CudaSolver` implements the
unchanged Solver interface but throws `kernels_unavailable` for execution and
memory planning; pre-cancelled calls return cancelled with no work. No kernels,
GPU workloads, toolkit installation, Atlas access or Vega changes occurred.
`tst-cuda-info` queries nothing on startup/help; `--list` is explicit, and
`--memory` separately opts into context creation. No allocation/mining CLI exists.
See `docs/CUDA.md` for contracts and remaining qualification gates.

Essential validation: low-priority, one-job Debian/GCC Debug build passed without
warnings. All three CUDA-related CTest checks pass: 73 fake-driver interface
assertions, 8 disabled CLI assertions and the help check. An explicit CUDA-ON
configuration failed clearly because the toolkit is absent, as intended. Native
adapter compilation against an SDK, real driver/hardware operation and Windows
remain untested. Prior Phase 1A/B/C receipts (1059 + 171 assertions) are retained;
unchanged parent tests were not rerun. No GPU support/performance is claimed.
The authoritative positive-fixture CTest and its failure gate are unchanged.

Owner suspended blockchain synchronization pending migration to a new laptop.
The separately managed Swap daemon/supervisor was stopped and boot startup is
disabled; automatic capture and resource monitoring lived in that supervisor and
are stopped too. Data, binaries, configuration and captures remain in place with
a local suspension note. Do not resume, monitor or reconfigure them without a new
scoped instruction. The historical authoritative mainnet proof gate remains open.
No live mining; public pool hosting and additional infrastructure are deferred.

Stop after committing/pushing this branch. Next hardware step, only when separately
authorized: toolkit build, read-only RTX 3080 12 GB discovery, then a tiny bounded
resource lifecycle check. CUDA kernels/OpenCL development need their own tightly
scoped assignment; no unaccepted consensus-dependent work is merged into main.
