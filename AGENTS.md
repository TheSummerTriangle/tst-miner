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

Phase 3E.2 complete on phase3e/opencl-deferred-recovery from 4df2faf.
The accepted eager-recovery solver remains control with --batched --early-trim
--hash-batch --kernel-efficiency --pipeline --shard-indexing, 1.00808 graphs/s
baseline. Opt-in --deferred-recovery canonicalizes the survivor endpoint
multigraph and runs the exact incremental 32-cycle DFS without IDs; only graphs
with at least one endpoint cycle pay one targeted edge-ID regeneration sweep.
Ambiguous, duplicate-ID, incomplete, over-bound or failed-validation mappings
fall back to the unchanged eager path. The target-pair buffer adds 16,384 device
bytes; resource reuse checks its capacity.

Three alternating paired screens improved median complete-graph throughput
0.989531 -> 1.165697 graphs/s (+17.78%), with paired changes +17.78%, +17.05%,
+19.67%. Nonce 42 (solution-free) recovery fell 0.2078 -> 0.0082 s; nonce 41
(solution-bearing) fell 0.2041 -> 0.1498 s. A supervised 8-nonce population
(40-47) found solutions at 41 and 43 in both modes with equal yield; deferred
steady throughput was 1.240368 vs 0.996681 graphs/s. Observed targeted/no-sweep
counts were 2/6 in that deliberately solution-enriched window; no base-rate claim
is made (the theoretical 32-cycle rate is about 3.1%). Device payload is
7,791,722,504 bytes; sampled peak VRAM 7,891,910,656 bytes. PPT is sensor data,
not board power.

Validation passed 38 host, 174 reduced native, 47 full deferred and 42 full
control assertions. Seed 0 nonce 41 retained the exact 132,054 survivors and
known 32-edge proof; nonce 43 produced a valid second proof; nonces 40/42 were
negative. Longer 64/96-nonce population attempts were aborted safely by repeated
pre-existing independent fan-controller PWM-readback restarts; the supervisor
failed closed and no check was bypassed. Short arms stayed at or below 50 C,
fan 2359-2384 rpm, and returned VRAM to 8,355,840 bytes. No hardware tuning, live
mining, Frontier execution, NVIDIA change, main merge or infrastructure change
was made. Historical mainnet fixture gate remains OPEN.

See docs/AMD-DEFERRED-RECOVERY.md and the phase3e2 benchmark receipts. Commit,
push and stop. Further optimization or benchmarking requires a new assignment.
