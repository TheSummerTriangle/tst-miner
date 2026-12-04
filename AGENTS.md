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
- GPU discovery and monitoring are read-only. Phase 3C.2 explicitly authorizes
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  The independent Vega 64 fan controller is explicitly authorized for Phase 3C.2.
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

Phase 3C.2 complete on phase3c/opencl-trimming from accepted 137d7ac.
--batched retains control; --batched --early-trim uses odd endpoint strides by
subtracting one checked slot per multi-bucket capacity (17408/12288 ->17407/12287
at 29 bits). No trim arithmetic, hash semantics or extra passes changed.
Fused trim profile 3.877795 ->0.429109 s; diagnostic first-eight classification
0.068679 s versus filter/rebucket 2.117169 s (not additive fused attribution).
81 reduced native, 32 full control and 41 full optimized assertions pass; exact
132,054 survivors and known nonce-41 proof agree, unchanged official Swap accepts.
Forced bucket/survivor overflow, cancellation and persistent reuse pass.
Three alternating pairs: median control/odd 0.181442/0.497673 graphs/s (+174.29%),
graph 5.511402/2.009350 s, trim 4.274733/0.917306 s. All pairs improve.
Payload 7,792,230,408/7,791,706,120 bytes; sampled peak 7,891,877,888/7,891,386,368.
Max optimized edge/junction/memory 41/49/43 C; PPT 57.52–59.84 W whole-arm means,
not established board power. Next GPU cost is generation/deferred-recovery SipHash.
Independent Vega64 fan service completed with explicit user authorization: bounded
40–100%, correct PCI binding, heartbeat/tachometer checks, tested restoration to
firmware automatic mode. Fan policy has six CPU tests. Four native-build/six
SDK-disabled focused checks pass. See docs/AMD-EARLY-TRIMMING.md,
docs/AMD-FAN-CONTROL.md and benchmark/safety JSON receipts.
MCP workers were offline/unreachable with queued ownership preserved; unique
supervisor/task recorded, no unverified worker dispatched. Target remained offline;
Frontier fan/inference preserved. No live mining, NV changes, main merge, other
hardware controls or unrelated infrastructure changes. Historical mainnet fixture
gate OPEN. Commit, push and stop; no further optimization/benchmark authorized.
