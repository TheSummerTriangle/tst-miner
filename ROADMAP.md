# TST Miner roadmap

These milestones are implementation proposals, not standing authorization to run
mining, change GPU settings or alter existing deployments. Correctness precedes
speed; every release remains free with zero developer fees.

| Milestone | Deliverable and acceptance gate | Status |
| --- | --- | --- |
| Phase 0 — foundation | Independent public repository; pinned upstream research; license risks; modular design; measurement plan and honest support matrix | Complete |
| Phase 1 — correctness foundation | CMake/C++20 CPU-only library and CLI verifier; deterministic public positive/negative fixtures; exact Cuckaroo29s hashing, target and nonce semantics; bounded mock pool and node replay | Phase 1A verifier implemented; positive-fixture acceptance blocked; protocol replay deferred |
| Phase 1B — CPU reference | Single-thread deterministic CPU solver; safe reduced offline harness, measurements and explicit incomplete-search status | Implemented on separate branch; mainnet acceptance remains blocked |
| Phase 1C — offline protocol lifecycle | Native Swap protocol client, bounded loopback runner, deterministic mock pool and solver/session tests | Implemented on separate branch; mainnet acceptance remains blocked |
| Phase 2A — CUDA solver | Optional CUDA generation/trimming, bounded CPU cycle recovery, CPU verification and deterministic reduced harness | Source implemented on separate branch; CPU/emulation tested, native/toolkit/hardware and mainnet gates open |
| Phase 2 — minimal headless miner | Audited reference solver integration, CUDA Ampere and OpenCL Vega paths; explicit start; CPU verification of all proofs; one GPU per run; memory/error/cancellation handling; public-pool dialect tests | Planned |
| Phase 3 — local autonomy | Official local node manager; direct solo mining; modernized micropool service if licensing permits; one receiving address, loopback defaults, optional authenticated LAN workers; no custodial payouts | Planned |
| Phase 4 — measured efficiency and scale | Reproducible comparison runs; safe kernel autotuning; three profiles; telemetry; multiple and mixed GPUs; Vega 64/Polaris and further architecture validation | Planned |
| Phase 5 — desktop experience | Windows/Linux wizard over the same headless interfaces; external official wallet handoff; installation/sync progress; explicit Start/Stop; useful error and sensor states | Planned |
| Phase 6 — release qualification | Windows/Linux builds, license and dependency notices, corresponding source, clean-machine checks, opt-in endurance tests, documented support matrix and reproducible performance results | Planned |

## Current Phase 1A status

CPU verifier, offline CLI, CMake/CTest and component/differential harness are
implemented. A full-size authoritative positive proof is still missing, so
consensus compatibility and Phase 1A acceptance remain blocked. See
[validation status](docs/VERIFIER.md). Pool/node protocol replay was not included
in the narrower Phase 1A assignment and remains a separate task.

## Phase 1B result

A bounded CPU reference solver and deterministic offline harness are implemented
on `phase1b/cpu-solver`, independently of node synchronization. Reduced synthetic
cycle checks, resource/cancellation tests and basic measurements pass. The
[solver interface and limitations](docs/CPU-SOLVER.md) are documented. No mainnet
merge, full-size CPU execution, GPU implementation or Phase 1A acceptance follows.

## Phase 1C result

The [Swap protocol client and offline mock](docs/STRATUM.md) now exercise login,
job replacement, bounded solver work, submissions, rejection/stale responses,
timeouts, cancellation and reconnects entirely on loopback. The two new suites
pass 171 assertions. No public pool connection, full-size mining, TLS qualification
or mainnet acceptance follows. The existing daemon is outside this assignment.

## Phase 2A result

[CUDA solver source](docs/CUDA.md), based on preparation `129746a`, implements
Tromp-derived Cuckaroo generation/leaf peeling, exact bounded survivor handling,
CPU cycle discovery/recovery and independent proof verification. CPU/emulated
checks use reduced jobs and the admitted Swap oracles; no native compilation,
GPU execution or performance claim follows. Next gate: authorized Atlas toolkit
build and reduced offline differential/sanitizer checks before any full-size run.
Fixture acquisition remains suspended pending migration; its files are preserved
and the authoritative mainnet proof gate remains open. No main merge.

## Correctness milestone scope

Build an **offline C++20 Cuckaroo29s verification and fixture harness**, without
GPU execution, mining network connections or full GUI work.

1. Admit only the specifically licensed verifier/hash files needed, with origin,
   exact revision, license choice and notices. Use the official Swap v3.4.1
   verifier as the differential oracle; avoid pulling in the full daemon.
2. Establish public known-good full-size proofs from independently checked chain
   data or bounded offline reference generation. Record their source and license.
   Do not label invented or reduced-graph proofs as mainnet-valid.
3. Verify header-to-SipHash keys, chained block64 edge generation, strict sorted
   32-edge cycle checks, 116-byte cycle packing, BLAKE2b-256 and target arithmetic.
   Test zero/max nonce, endian boundaries, non-32 proof sizes, duplicates,
   disconnected/short cycles, out-of-range edges and exact target boundaries.
4. Replay synthetic jobs for the micropool and public-pool dialects. Preserve
   full-width IDs/difficulties; test stale/duplicate replies, job replacement,
   64-bit node extranonce versus 32-bit miner nonce and malformed messages.
5. Provide a CPU-only Windows/Linux build and focused tests. No mining on launch,
   downloads during tests, fee destinations or wallet-secret handling.

Exit: admitted-source notices and deterministic tests pass; verifier results
match the pinned node oracle; remaining dialect unknowns are explicit. This is
not an optimization task and does not establish GPU support.

## Gates that shape later work

- Obtain clear micropool/verifier permissions and complete dependency provenance
  before importing them. If unavailable, retain protocol knowledge and write a
  small independent service using the admitted verifier rather than copy code.
- GGM3 released GrinPro2 improvements for Cuckarood29, not a ready Swap engine.
  Any adaptation must restore and validate Swap's graph semantics.
- Measure CUDA/OpenCL memory use and driver behavior before choosing minimum
  VRAM or accepting architecture/OS support. Vulkan needs an evidence-based
  prototype and comparison before becoming a supported backend.
- Node installation needs verified official artifacts, safe extraction,
  cancellation, disk-space checks, version compatibility and an upgrade policy.
- Personal LAN mode initially directs all rewards to one public address. A
  custodial pool with balances and automated wallet payouts is outside this plan.
- Profile names describe objectives, never guaranteed speed or savings. Hardware
  controls are separate opt-in capabilities, not prerequisites for normal mining.
