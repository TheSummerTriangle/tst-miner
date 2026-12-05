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

Phase 3E.4 complete on phase3e/opencl-staged-generation from d4fc962. The
accepted control is unchanged: --batched --early-trim --hash-batch
--kernel-efficiency --pipeline --shard-indexing --deferred-recovery, with the
Phase 3E.2/3E.3 results (1.174531 graphs/s paired median, 1.226129 graphs/s in
the 32-nonce population). Opt-in --compact-edges remains an experimental
memory-saving path (1.812 GiB saved, about 29% slower); it is not a default.

A bounded standalone generation-decomposition probe on the dedicated Vega 64
measured production generation at 0.177098 s: hash 0.088050 s (49.7%), atomic
reservation +0.005360 s (3.03%), and the scattered append/store path 0.089048 s
(50.3%). The probe used one warm-up plus seven measured alternating passes and
did not modify the solver, kernels or capacities.

Hierarchical staged generation and atomic-reservation optimisation are a
confirmed no-go. Wave64 grouping can remove at most about 0.003% of generation
because 32,768 exact buckets make duplicate destinations rare. A 16 KiB exact
stage cannot coalesce (about 97% of staged edges are unique to their bucket),
and a 40 KiB exact hash stage halves the VGPR-limited occupancy. A 64-group
coarse stage is feasible but requires an exact rebucket pass or a two-level trim
redesign; the store-only rebucket lower bound is 0.164194 s, 9.3x the 0.0177 s
10% generation target. A second full edge copy (4.295 GB) does not fit the
244,563,960 bytes remaining after the accepted 7,791,722,504-byte payload and
512 MiB reserve. No staged-generation prototype was implemented because no
bounded design had a credible path to the 10% gate while preserving the exact
14-bit bucket layout and 8 GiB budget.

The compact-edge split-plane path remains preserved and opt-in; the accepted
solver, kernels, capacities and default flags are unchanged. No hardware tuning,
live mining, Frontier execution, NVIDIA change, main merge or infrastructure
change was made. Deneb remained network-isolated. The historical mainnet fixture
gate remains OPEN.

See docs/AMD-GENERATION-DECOMPOSITION.md and the phase3e4 receipt. Commit, push
and stop. Further optimization or benchmarking requires a new assignment.
