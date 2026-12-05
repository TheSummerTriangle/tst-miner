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

Phase 3D.5 complete on phase3d/opencl-generation-efficiency from ac03ade.
Control remains --batched --early-trim --hash-batch --kernel-efficiency
--pipeline --shard-indexing, with the accepted 1.00808 graphs/s baseline.
Prior profiles put generation (0.280003 s device) ahead of deferred recovery
(0.207315 s) and CPU cycle recovery (0.098556 s), making SipHash generation
the largest non-trimming stage. A bounded experiment staged each chained
64-hash block in 32,256 bytes of per-workgroup LDS with 64-thread groups,
replacing the per-lane private 528-byte hash array (--hash-lds, requiring all
accepted flags). Static gfx900 code removed scratch entirely: generation 73
VGPR/100 SGPR/0 scratch and recovery 64 VGPR/100 SGPR/0 scratch, but the LDS
footprint limited residency to two 64-thread groups per CU.

The AB screen pair at nonces 41 and 42 regressed complete-graph throughput
from 0.983826 to 0.732349 graphs/s (-25.56%). Generation rose from 0.275 s
to 0.370 s and recovery from 0.208 s to 0.474 s; trimming was unchanged.
Survivor counts matched exactly (132,054 and 122,091) with valid nonce-41
proofs and every graph complete, so occupancy and LDS latency, not
correctness, lost the screen. The prototype was removed.

Reduced native validation passed 128 assertions at bits 10/12/15/16/17 with
the prototype. Peak VRAM was 7,889,813,504 bytes; maximum labelled
temperature 37 C and the independent fan held 2359-2375 rpm. Frontier was not
used and no live mining, hardware tuning, main merge, NVIDIA or infrastructure
change was made. Historical mainnet fixture gate remains OPEN.

See benchmarks/phase3d5-opencl-hash-lds.json. Commit, push and stop.
Further optimization or benchmarking requires a new assignment.
