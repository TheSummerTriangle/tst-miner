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
- GPU discovery and monitoring are read-only. Phases 3C.2–3C.5 explicitly authorize
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  The independent Vega 64 fan controller is explicitly authorized for Phases 3C.2–3C.5.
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

Phase 3C.5 complete on phase3c/opencl-utilization from accepted 6beffb1.
Control: --batched --early-trim --hash-batch --kernel-efficiency. Add --pipeline
for paired status snapshots in 16B of idle device storage. No new device
allocation/kernel/stride/hash/consensus changes; planned host data +16B. GPU
queue remains in-order; CPU recovery serial. First 8 trim passes stay single 32K;
later at most 2 passes/65536 buckets. Generation/recovery window 8M->16M edges;
gather 8192 unchanged. Host reads 262->138 (status 261->137), 124 paired waits,
248 device copies. Status D2H 2088B unchanged; copies 1984B. Launches 261,
fills 262, full trim passes 128, no completed-graph clFinish. Event-driven
CL_FALSE prototype measured and removed in favor of simpler device staging.
121 reduced assertions pass, including pending-one work-limit, one/two pending
cancel, exact reuse, paired overflow, tiny-tail fallback and stability crossed
mid-pair; recording on/off. Full control 41/selected 61 assertions: exact 132054
survivors/accepted checksum, nonce 41 proof and unchanged official Swap accepts.
Densest cancel 0.127084s (max wait 0.127025s); paired cancel 0.011527s; exact reuse.
One-second validation gate preserved. Seven native/six SDK-disabled CTests pass.
Three alternating pairs all improve (+9.35% to +14.77%): median control/pipeline
0.866461/0.967324 graphs/s (+11.64%), graph 1.154120/1.033780s, trim 0.477908/
0.417707s. Gen 0.320754/0.304605s, recovery 0.246678/0.203159s, CPU 0.104001/
0.105292s. Payload 7,791,706,120 bytes/peak 7,891,386,368 bytes (7.349GiB)
unchanged. Optimized edge/junction/memory max 34/42/37C; PPT 86.44–88.00W vs
72.50–75.50W whole-arm means, not board power. No graphs/J claim. GPU busy
whole-arm mean 60.72/60.76% effectively unchanged; median 73/78%. Profile gaps
0.438546->0.402487s; read device 0.082688->0.043803s. No occupancy claim.
Auto policy/no settings writes; healthy independent fan 40%, Frontier original
inference/fan preserved, Deneb internet-isolated/no default route. Target VRAM
reclaimed 8,355,840B. MCP scope unique, dormant tasks preserved, no workers
restarted/dispatched. No infrastructure/NVIDIA/main/live-mining changes.
Historical mainnet gate OPEN. See docs/AMD-PIPELINE.md and
benchmarks/phase3c5-opencl-pipeline.json. Commit, push and stop; no further
optimization/benchmark authorized.
