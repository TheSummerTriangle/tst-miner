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
- GPU discovery and monitoring are read-only. Phases 3C.2–3C.3 explicitly authorize
  bounded provisional offline solver execution on the PCI-identified Vega 64,
  including kernel development; no live mining is authorized.
  The independent Vega 64 fan controller is explicitly authorized for Phases 3C.2–3C.3.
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

Phase 3C.3 complete on phase3c/opencl-trimming from accepted c20a0dd.
--batched --early-trim retains control; --hash-batch merges each existing
8-chunk generation/recovery window into one checked dispatch (8,388,608 edges
at default chunk size). No kernel source, hashing, trim arithmetic, stride,
allocation or CPU verification changes. Dispatches 1541 ->645; reads remain 646.
Nonce-41 profile generation/recovery 0.587159/0.551292 ->0.313935/0.218254 s.
Recompute and global-staging prototypes were measured, rejected and removed.
84 reduced native, 35 full control and 46 full optimized assertions pass; exact
132,054 survivors, accepted survivor checksum and known nonce-41 proof agree;
unchanged official Swap accepts. Forced bucket/survivor overflow, cancellation
and persistent reuse pass. Warm trim cancellation 0.004010 s; cancelled-run
maximum wait 0.034792 s. Seven native-build/six SDK-disabled focused checks pass.
Three alternating pairs: median control/merged 0.501479/0.637734 graphs/s
(+27.17%); all pairs improve (+23.27% to +31.09%). Graph 1.994101/1.568052 s;
generation 0.510867/0.323283 s, deferred recovery 0.477536/0.239856 s,
trim 0.897395/0.913894 s. Payload unchanged 7,791,706,120 bytes; both sampled
peak 7,891,386,368 (7.349 GiB). Optimized edge/junction/memory max 35/43/38 C;
whole-arm PPT means 56.19–58.15 W, not established board power. Independent
Vega64 fan management remained healthy. One deferred VRAM-reclamation refusal
is retained; existing wait then passes without reserve change. See
docs/AMD-HASH-BATCHING.md and benchmarks/phase3c3-opencl-hash-batching.json.
Centralized MCP connection verified; workers refreshed but still registry-offline.
Two dormant queued tasks preserved; unique supervisor/task recorded, no workers
dispatched, no healthy service restarted or infrastructure change. Deneb remained
internet-offline with no default route; Frontier fan/inference PID preserved.
No live mining, NVIDIA changes, main merge, other hardware controls or unrelated
changes. Historical mainnet fixture gate OPEN. Commit, push and stop; no further
optimization/benchmark authorized.
