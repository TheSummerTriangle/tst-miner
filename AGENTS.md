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

Phase 2H.2 complete on phase2h/cuda-staged-seeding, based on accepted 478be1c
(includes the accepted architectural research proposal). One CUDA V3 staged
seeding prototype (opt-in --v3): faithful source-partitioned two-level
magazine generation (Tromp mean.cu SeedA/SeedB adaptation at the admitted
pinned revision) with grouped reservations, warp-collective coalesced flushes
and a split-span refine into the exact V2 fine buckets; identical V2
trim/hash/recover downstream; fail-closed everywhere. Correctness fully
validated on the final binary: 1,282 host, 403 V2 control and 406 staged
native reduced assertions; exact 18-bit multisets; full-size nonce-41
identical (132,054 survivors, retained 32-edge proof, official Swap oracle);
staged/direct populations and fingerprints equal; four focused sanitizers all
exit 0 with zero findings. Historical mainnet fixture gate remains OPEN.
Falsified on the Concept 1 performance gate: generation 0.283 s cold / 0.763 s
steady vs the 0.103 s control (target < 0.085 s). Precise limitations: per-edge
block-barrier rounds collapse latency hiding (seed_a alone 0.218 s); the
staged write path removes only ~15–30 ms of append cost since the two-pass
SipHash floor dominates generation (the magazines-receipt scatter attribution
needs revision); 12.57 GB transient+persistent demand trips WDDM sysmem
fallback on the 12 GB card (sampled 12,000 MiB, 177 W mean). Amdahl correction
recorded: a perfect 50–60 ms staged generation supports ~14–18% complete-graph
improvement; no trimming benefit claimed or measured (0.165 vs 0.160 s within
noise). Prototype preserved on the research branch; default tree unchanged; no
merge. Incidental base fix: missing disabled-build v2_executor stub broke
CPU-only tst-cuda-solve links. Receipt docs/CUDA-V3-STAGED-SEEDING.md and
benchmarks/phase2h2-cuda-v3-staged.json. No Atlas online operations, mining,
tuning, daemon restart, system or Vega modifications. Commit/push and stop; no
further optimization authorized.
