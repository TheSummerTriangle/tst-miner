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

CUDA solver source is implemented on `phase2a/cuda-solver`, based on accepted
CUDA preparation `129746a`, in isolated `~/TST-Miner-cuda-solver`. No main merge;
separate earlier worktrees and local files are preserved.

Foundation: pinned Tromp Cuckaroo mean/graph algorithms, GPL-2.0-or-later option
selected with attribution and per-file admission in `third_party/README.md`.
GGM3 was evaluated but not imported (Cuckarood semantics and unresolved file grant).
Implementation: optional nvcc→embedded PTX→Driver API generation/leaf peeling/
compaction, bounded deterministic CPU cycle recovery and CPU verification. Exact
original IDs and 32-edge Swap rules are retained. No optimized bucket kernels,
fee controllers or vendor binaries imported. Native CUDA source is uncompiled
and GPU execution is unverified; do not describe it as tested GPU functionality.

`CudaSolver` implements the existing interface; `cuda_execution.hpp` exposes
configuration, memory planning and executor injection. Host/device payload,
logical work, survivor slots and cooperative stop/deadline are bounded. Stale
cancellation clears candidates; caller identity checks still guard return races.
Driver/module/stream/buffer failures unwind resources; cleanup faults invalidate
results. Stage wall times and completed-graph throughput are explicit.

Essential validation: complete default CPU-only Debug build on Debian/GCC passed
without warnings, with one low-priority build worker. Eight focused CTest checks
passed (1586 assertions plus help): CPU solver 227 + CLI 20, shared GPU arithmetic/
serial execution host suite 1228, resource interface 73, disabled info CLI 8,
offline CUDA CLI 27 and PTX embedding 3. Reduced 10/12-bit candidates match the
CPU reference and modified reduced Swap oracles; sampled block outputs also match
the unchanged official 29-bit edge oracle. These are NOT positive mainnet proof
validation or native CUDA compilation. CUDA-ON configure correctly fails because
no toolkit exists here. No SDK installed, Atlas access or GPU work performed.
Unchanged consensus/protocol receipts are retained; no redundant audit/run.

Safe controls: help/startup is inert; `tst-cuda-solve --plan` uses no driver.
Synthetic work needs `--run`; 29-bit work additionally needs `--allow-full-size`
and explicit larger memory/work budgets. Default budgets refuse full-size before
GPU initialization. The 6.5 GiB device payload plan is calculated, not measured.
`tst-cuda-solver-tests --native --run [--device N]` is a separately opt-in reduced
GPU differential test with a cooperative 30-second deadline, never in CTest.
Read `docs/CUDA.md` before future native compilation/testing. Use existing thermal
protections and an external watchdog for authorized GPU runs; cooperative tokens
cannot preempt synchronous driver calls or a hardware hang.

The Swap daemon/supervisor and its automatic capture/monitoring remain suspended
pending laptop migration. Boot startup is disabled; blockchain data, binaries,
config and captures are preserved. Do not restart/query/modify them. The
historical authoritative mainnet fixture CTest/gate remains open and unchanged.
No live mining, public-pool connection/hosting, GUI or Vega work occurred.

Stop after committing/pushing this branch. Next scoped task: Atlas native toolkit
build, reduced differential + Compute Sanitizer/cancellation/resource checks;
only after those pass consider a separately authorized bounded 29-bit synthetic
run. Windows, GPU memory/performance/stability and mainnet consensus remain
unqualified. Do not merge unaccepted consensus-dependent work into main.
