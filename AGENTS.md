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

Phase 3E.3 complete on phase3e/opencl-compact-edges from 2cb6437 plus the
fan-readback correction c48db01. The accepted control is the Phase 3E.2 deferred
solver: --batched --early-trim --hash-batch --kernel-efficiency --pipeline
--shard-indexing --deferred-recovery. It measured 1.174531 graphs/s median in
three matched pairs and 1.226129 graphs/s in a 32-nonce population.

Opt-in --compact-edges stores split-plane 48-bit bucket records: a uint16
bucket-local current-side endpoint plus a uint32 full opposite endpoint. The
bucket index reconstructs the full endpoint exactly. Capacities, checked atomic
overflow, cancellation, resource reuse, zero endpoints, parallel edges,
bipartite identity and the eager/deferred recovery paths are unchanged. Device
payload falls 7,791,722,504 -> 5,845,696,520 bytes, saving 1,946,025,984 bytes
(1.812 GiB); sampled peak VRAM fell 7,891,910,656 -> 5,945,909,248 bytes.

The bounded first-pass prototype preserved exact survivor multisets at 15/16 bits
and identical 339,360,477 full-size survivors, but generation rose 36% and the
first trim pass 65%. The complete compact solver is exact but regressed median
throughput 1.174531 -> 0.833462 graphs/s (-29.12%) with every paired change
negative (-29.12%, -29.28%, -28.09%). It is retained only as an opt-in
experimental memory path, not an accepted default optimization.

Correctness passed 44 host and 48 disabled CLI assertions; 134 reduced compact,
180 reduced compact+deferred and 180 reduced control-deferred assertions; 53
full control-deferred, 53 full compact-deferred, 51 full control capture and 71
full compact comparison assertions. All 132,054 nonce-41 survivors match control
SHA-256 67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177;
the known 32-edge proof passed official Swap verification. A 32-nonce population
(40-71) found solutions at 41, 43 and 52 with equal yield. Trim cancellation
returned in 0.211375 s and paired cancellation in 0.016733 s.

The independent fan controller's strict PWM-readback equality was diagnosed:
Vega10 reports correct writes up to two counts lower, causing ten firmware-mode
restarts between 05:35 and 05:44 UTC. The correction accepts three counts,
forces 100% while unconfirmed, restores firmware mode after five mismatches and
bounds restarts. Installed hashes match the repository; no mismatch exit or
thermal stop occurred afterwards. The 32-nonce compact arm exercised PWM
102-120 (40-47%), fan 2357-2737 rpm and at most 45/53/48 C edge/junction/memory.
Thresholds were not changed; VRAM returned to 8,355,840 bytes.

No hardware tuning, live mining, Frontier execution, NVIDIA change, main merge
or infrastructure change was made. Deneb remained network-isolated. Historical
mainnet fixture gate remains OPEN.

See docs/AMD-COMPACT-EDGES.md, docs/AMD-FAN-CONTROL.md and the phase3e3
benchmark receipts. Commit, push and stop. Further optimization or benchmarking
requires a new assignment.
