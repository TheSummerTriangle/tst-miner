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

Phase 1C Stratum client/offline pool simulation is complete on branch
`phase1c/stratum-client`, based on Phase 1B `e88231b`. Worktree:
`~/TST-Miner-phase1c`. Separate Phase 1A/1B worktrees and their existing files,
including daemon capture binaries, were preserved. No merge into main.

Implemented native protocol state machine, exact integer/opaque ID handling,
login/jobs/submissions/replies/keepalives, bounded deadlines/reconnect backoff,
cooperative solver cancellation and stale/late/lost-share handling. A bounded
nonce ledger prevents lost acknowledgments from replaying submitted work.
The transport is literal loopback only; known node ports are refused. Runtime
executes only domain-checked reduced synthetic jobs under finite graph/work/
memory/submission/time limits. `tst-session --run --port N` is explicit; opening
help starts no socket/solver. Test mock is `tools/mock_pool.py`, not a service.

Essential validation: one-job low-priority build passed with no warnings. The new
`stratum-protocol` suite passed 73 assertions; `stratum-offline-lifecycle` passed
98 assertions over actual loopback sockets (171 total), covering accepted,
rejected/stale replies, malformed/oversize/fragmented/coalesced frames, replacement,
nonces, disconnect/reconnect, lost acknowledgments without replay, cancellation,
auth/job timeouts and mainnet execution refusal. Existing Phase 1A/1B code/tests
were not modified; their prior 1059-assertion receipts are retained rather than
repeated. The mainnet-positive gate remains in CTest and is not marked passed.

Admission: pinned yyjson 0.10.0 reader under its compatible MIT license; source,
exact commit and build flags are documented in `third_party/README.md`. No
license-gated pool/controller code was copied. `docs/STRATUM.md` records supported
Swap dialects, simulation extensions, interfaces, controls and limitations.

Phase 1A acceptance still needs the authoritative historical mainnet proof.
Public transport/TLS, real-pool interoperability, Windows socket execution and
mainnet solving remain unqualified. **Do not query, monitor, reconfigure or stop
the separately running Swap daemon.** No live mining, public pool connection,
GPU/GUI work or additional infrastructure was performed in Phase 1C.

Stop after committing/pushing this branch. Future work requires a scoped task;
never use reduced mock acceptance to close the historical mainnet fixture gate.
