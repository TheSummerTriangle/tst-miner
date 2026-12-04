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
- GPU discovery and monitoring are read-only. Phases 3C.2–3C.4 explicitly authorize
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  The independent Vega 64 fan controller is explicitly authorized for Phases 3C.2–3C.4.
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

Phase 3C.4 complete on phase3c/opencl-kernel-efficiency from accepted 7f1aaea.
Control: --batched --early-trim --hash-batch. Add --kernel-efficiency for one
bounded full trim pass per dispatch. Kernel source, allocation, layout and hash
semantics unchanged. Trim work window explicitly grows 8192->32768 buckets;
status/cancellation checked before another pass; coarser work-limit admission.
Hash 8M-edge and gather 8192-bucket windows unchanged. Dispatches 645->261,
reads 646->262. No low-level kernel prototype retained: workgroup/adaptive
sparse trimming, native wave reduction and tiled layouts were measured/rejected.
87 reduced native, 38 full control, 51 selected full assertions pass: exact 132,054
survivors and accepted checksum, nonce-41 proof and unchanged official Swap
oracle acceptance. Forced overflow, cancellation and reuse pass. Deterministic
stop after densest full-pass enqueue returns 0.127862s; cancelled maximum wait
0.127775s; completed full validation enforces <1s maximum checkpoint wait.
Seven native-build/six SDK-disabled focused CTests pass; seven fan/telemetry
unit tests. Three final alternating pairs all improve (+34.31% to +42.27%):
median control/full-pass 0.622441/0.868865 graphs/s (+39.59%); graph 1.606579/
1.150927s; trim 0.936309/0.476582s. Device payload 7,791,706,120 bytes and peak
7,891,386,368 bytes (7.349GiB) unchanged. Optimized edge/junction/memory max
34/42/38C. Whole-arm PPT 73.90–78.53W versus 55.04–57.85W, not established board
power. No graphs/J claim. Busy>=50% sample GPU-clock medians 858->1112MHz;
HBM 800MHz observations 34/63->36/45; clocks/busy asynchronous, no occupancy claim.
Auto clock/power policy unchanged; no settings writes. Fan healthy 40%, original
Frontier inference/fan preserved; Deneb internet-offline/no default route;
target VRAM reclaimed 8,355,840 bytes. MCP scope/task unique, dormant queued
tasks preserved, no healthy service restart, infrastructure/NVIDIA/main/live
mining changes. Historical mainnet gate OPEN. See docs/AMD-KERNEL-EFFICIENCY.md
and benchmarks/phase3c4-opencl-kernel-efficiency.json. Commit, push and stop;
no further optimization/benchmark authorized.
