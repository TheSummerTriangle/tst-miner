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

Worktree `~/TST-Miner-cuda-validation`, branch `phase2a/cuda-validation`, based on
solver `9918275`. No merge. See `docs/CUDA-VALIDATION.md` for the retained receipt.
Native Release build on RTX 3080 12 GB / Windows 11 / driver 621.01 / CUDA 13.5.37 /
MSVC toolset 14.52.37025 passes. Seven focused CTest checks and eight native reduced
assertions pass, including a real 10-bit positive proof against the reduced Swap
oracle, CPU agreement at 10/12 bits, allocation caps and cancellation after a real
kernel. No full-size graph or mainnet qualification. Windows portability changes:
NOMINMAX for Stratum and a test-only MSVC x64 sys/param endian shim; official
consensus source stays unmodified. Native-only test extensions are explicitly opt-in.

Certificate remediation succeeded using official Microsoft PCA 2024, fingerprint
verification against the existing trusted issuer, and LocalMachine CA import.
Installer OPC integrity/package signatures verified; C++/SDK offline installation
completed (3010 reboot requested; not performed). CUDA/Compute Sanitizer/CMake
reused. Exact original SSH policy restored; connectivity verified, temporary proxy
settings/tunnels/listeners removed. Driver, GPU controls, existing projects and
suspended Swap node preserved. Private installation receipts remain outside Git.

STOP: Compute Sanitizer memcheck cannot initialize WDDM debugger interface (exit
99, eight initialization errors). NVIDIA's EnableDebuggerInterface.bat enables
HKLM NVIDIA Corporation/GPUDebugger EnableInterface; not executed under the
no-driver-changes constraint. No further GPU tests or repeated installer attempts.
Next task needs a scoped resolution of this debugger setting, then one focused
memcheck pass. Sanitizer acceptance, authoritative mainnet fixture, full-size,
stability/performance and release qualification remain open. Never call the leak
summary a memcheck pass. No live mining, pool hosting, GUI or Vega infrastructure
work. Stop after committing/pushing the validation changes; never merge to main.
