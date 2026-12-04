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
- GPU discovery and monitoring are read-only. Phase 3C.1 explicitly authorizes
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

Phase 3C.1 complete on phase3c/opencl-batching from accepted a179ce0.
Original AMD path remains default control; --batched opts into 8192-bucket
dispatches and completion by blocking in-order status reads. --profile exposes
OpenCL event timings; no kernel or device-buffer layout changes. Queue work
bound remains 8192 buckets or eight generation/recovery chunks per checkpoint.
80 optimized reduced native assertions, 32 full control capture assertions and
41 full optimized comparison/cancel/reuse assertions pass. Exact 132,054 nonce-41
survivors agree and official Swap accepts the known proof. Trim cancellation
returned in 0.165027 s and subsequent reuse preserves exact survivors/proofs.
Three alternating pairs (one warmup + two measured graphs per arm): median
control/optimized 0.149436 / 0.180987 graphs/s (+21.11%), graph 6.691849 /
5.525265 s, trimming 5.374488 / 4.283386 s. All pairs improve. Kernel dispatches
5153 / 1541; clFinish 777 / 0; blocking reads 777 / 646. Device payload remains
7,792,230,408 bytes and sampled peak VRAM is identical at 7,891,877,888 bytes.
Next measured bottleneck: GPU trimming, concentrated in the first 32 passes.
PPT increased; it is not established total board power. No energy-efficiency
claim. Three native-build and five disabled-build OpenCL CTest checks pass.
See docs/AMD-OPENCL-BATCHING.md and benchmarks/phase3c-opencl-batching.json.
Historical mainnet fixture gate remains OPEN. No live mining, Frontier kernels,
inference restart, hardware controls, NVIDIA worktree or infrastructure changes,
remote internet access, new packages or main merge. Commit, push and stop;
no further optimization or benchmark campaign authorized by this checkpoint.
