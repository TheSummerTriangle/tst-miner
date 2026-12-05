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

Phase 3D.4 complete on phase3d/opencl-deepseek-research from a1a9f3a.
Control remains --batched --early-trim --hash-batch --kernel-efficiency
--pipeline --shard-indexing, with the accepted 1.00808 graphs/s baseline.
A bounded experiment retained the leading 12,288 bucket-local nodes in a
24 KiB LDS array during the fused trim classify pass, so the filter could
reject dead edges without reloading the source record (--trim-node-cache,
requiring --shard-indexing). Static gfx900 code kept trim at 74 VGPR, 100
SGPR and zero scratch, with 29,696 bytes of LDS (two resident groups).
Reduced native validation passed 128 assertions at bits 10/12/15 with
identical survivor counts.

The alternating AB BA AB screen at nonces 41 and 42 regressed complete-graph
throughput by 1.88%, 4.42% and 2.22%. Mean trim time rose from 0.418347 s to
0.470703 s (+12.5%) while recovery fell from 0.203122 s to 0.177695 s.
Survivor counts matched control exactly (132,054 and 122,091) and every
graph completed, so the added LDS traffic, not correctness, lost the screen.
The prototype was removed.

Peak VRAM was 7,887,716,352 bytes; maximum labelled temperature 35 C and the
independent fan held 2357-2374 rpm. The Frontier adapter was not used and no
live mining, hardware tuning, main merge, NVIDIA or infrastructure change was
made. Historical mainnet fixture gate remains OPEN.

See benchmarks/phase3d4-opencl-trim-node-cache.json. Commit, push and stop.
Further optimization or benchmarking requires a new assignment.
