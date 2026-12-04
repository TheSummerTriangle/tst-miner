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

Phase 2B.6 complete on phase2b/cuda-endpoint-locality, based on accepted 5149489.
One direct uint16 endpoint-plane layout retained opt-in (`--endpoint-locality`).
Persistent exact-degree/active-compaction solver remains default as instructed;
two-bit classification and old ID-only bucket prototype remain disabled by default.
Three alternating three-graph pairs: median steady control/direct throughput
0.793198 / 0.850622 graphs/s (+7.24%), graph 1.260720 / 1.175610 s, trimming
1.044106 / 0.964780 s; sampled VRAM 6856 / 7882 MiB. All pairs improve. Extra
endpoint plane costs 1 GiB; total payload bound 8,069,321,104 fits 8 GiB budget.
132,054 exact final survivors and retained seed-0 nonce-41 proof agree with control;
official Swap accepts. Historical mainnet fixture gate remains OPEN.
1274 host, 396 control / 400 direct native assertions, five focused CTest checks,
four focused direct sanitizers and split-diagnostic memcheck pass. Overflow,
scan-group boundary, reuse and queued-filter/stale cancellation checks pass.
Diagnostic split of eight early passes: gather/materialization 213.276 ms,
count/classify 43.875 ms, filtering 128.450 ms (not additive attribution of old
479 ms fused phase). Direct fused count/filter 137.245 ms; next measured cost is
prefix/scatter at 488.102 ms. See docs/CUDA-ENDPOINT-LOCALITY.md and benchmark JSON.
No Atlas operations, mining, merge, daemon restart, system or Vega modifications.
Commit/push and stop; no further optimization authorized.
