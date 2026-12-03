# Hardware and platform compatibility

As of 2026-12-03, the CPU verifier/CLI builds on Debian 12 x86-64 with GCC 12.2,
CMake 3.31.6 and Python 3.11 for tests. Phase 1B adds a single-thread offline CPU
solver tested only with small reduced graphs; 29-bit execution was not performed.
Authoritative positive-proof validation is
blocked, so consensus compatibility is not declared. Windows is a portability
target and has not been tested. **No GPU support or benchmark results are
verified.** Available test equipment is not a compatibility claim.

| Target hardware | Memory supplied by project owner | Intended first backend | Priority | TST validation |
| --- | --- | --- | --- | --- |
| NVIDIA RTX 3080 (Ampere) | 12 GB | CUDA | Initial | Not tested |
| AMD Vega Frontier Edition (Vega/GCN) | 16 GB | OpenCL | Initial | Not tested |
| AMD Vega 64 (Vega/GCN) | 8 GB | OpenCL | Next | Not tested |
| AMD RX 580 (Polaris/GCN) | Capacity not specified; confirm exact card | OpenCL | Next | Not tested |
| NVIDIA Turing, Ada, Blackwell and future architectures | Model-dependent | CUDA, subject to compiler/driver availability | Extensibility target | Not tested |
| AMD RDNA and future architectures | Model-dependent | OpenCL first; Vulkan candidate | Extensibility target | Not tested |

Windows and Linux are both complete-product targets; the current Linux CPU
development build does not establish supported mining on either platform. Windows GPU memory budgets and display use can reduce available VRAM;
installed capacity alone does not establish viability. No minimum VRAM is set.
Historical upstream claims of 4–6 GB operation apply to those miners and versions,
not to TST Miner. Do not recommend unsupported legacy operating systems just to
meet an old miner's memory threshold.

## Qualification record required for support

Each future verified row must identify exact GPU model/revision, usable VRAM,
OS/kernel, driver/runtime, backend, toolkit/compiler, TST revision and workload
configuration. It needs correct proofs against the CPU oracle, accepted protocol
fixtures, observed allocation high-water mark, cancellation/fault handling,
telemetry availability and a linked stability/benchmark receipt.

Mark capabilities independently: enumerated, solver-correct, pool-tested,
solo-tested, telemetry-tested and stability-tested. Detection or a kernel compile
is not mining support. Missing board-power or temperature sensors remain explicit;
never present missing values as zero.

Multiple identical GPUs, multiple different GPUs and mixed NVIDIA/AMD rigs require
separate tests. Deduplicate devices across APIs by stable identity; do not schedule
the same physical GPU twice. Record aggregate and per-device behavior, CPU load,
nonce uniqueness and isolation when a worker fails.

Kernel capability checks must cover usable allocation sizes, workgroup/local
memory limits, integer operations and the atomics actually used. Query the
OpenCL extensions or Vulkan features on each OS/driver; do not infer them solely
from GPU marketing names. Unsupported capabilities should produce an explanation
and a safe disabled device, not a crash or an unverified fallback.

## Phase 1C protocol scope

Native protocol/actual loopback socket tests pass on the Debian development host.
Only reduced synthetic jobs are executed. Windows socket code is provided but
untested; TLS/public endpoint support and live pool/mainnet interoperability are
not qualified. No GPU support claim changes. The historical mainnet fixture gate
remains open. See [STRATUM.md](STRATUM.md).

## Phase 2A CUDA source scope

The CPU-only build, shared edge arithmetic, host orchestrator/resource manager,
reduced emulated execution and offline CLIs are checked on the Debian/GCC host.
The subsequent native reduced validation is recorded below. Full-size execution
and GPU memory-safety qualification remain open; no mining-support matrix entry
is promoted. The roughly 6.5 GiB dense device
payload plan is arithmetic, not a measured allocation or compatibility result.
See [CUDA.md](CUDA.md) for explicit native test controls and remaining gates.
The authoritative historical positive-proof acceptance gate stays open.

## Native reduced validation (2026-12-03)

RTX 3080 12 GB / Windows 11 build 26200 / driver 621.01 / CUDA 13.5.37 /
MSVC toolset 14.52.37025: native build and reduced 10/12-bit proof/reference,
allocation and cancellation checks pass. Sanitizer initialization is blocked by
WDDM debugger configuration. This is not full-size mining support; no other GPU,
OS or driver combination is promoted. See [receipt](CUDA-VALIDATION.md).
