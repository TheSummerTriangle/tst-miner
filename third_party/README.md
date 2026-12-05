# Dependency admission

Phase 1A admits only the following files from official Swap **v3.4.1**, commit
`0e0cad7ed34420fb7132f1f100d0d42ddd6f1b6e`. They are stored in `swap-c29/`.
All source files listed as whole files are byte-for-byte upstream copies.
No network fetch is performed by CMake or tests.

| Files / upstream location | Copyright / grant / chosen terms | Use and modifications |
| --- | --- | --- |
| `src/crypto/cuckaroo/blake2b-ref.c`, `blake2.h`, `blake2-impl.h` | Samuel Neves, 2012; headers explicitly offer CC0, OpenSSL or Apache-2.0. Select CC0-1.0; retain original notices and [CC0 text](licenses/CC0-1.0.txt) | Shared reference BLAKE2b implementation; unmodified. Independently checked against Python hashlib at block-length boundaries |
| `src/crypto/cuckaroo/cuckaroo29s.cpp`, `cuckaroo29s.h` | Official Swap root BSD-style grant covers project contributions; verifier credits John Tromp, 2013–2019. Tromp's corresponding Cuckaroo algorithms explicitly offer GPL-2.0-or-later as an alternative to FAIR MINING. Preserve both notices/license texts; use GPL alternative for inherited Tromp material | Test-only differential oracle; unmodified. Not used to implement production cycle validation |
| `src/crypto/cuckaroo/int-util.h` | Monero Project, 2014–2018, with CryptoNote attribution; explicit BSD-style grant in file | Test-only upstream oracle helper; unmodified |
| `src/crypto/cuckaroo/portable_endian.h` | Mathias Panzenböck; explicit public-domain dedication and BSD/MIT/Apache alternatives in file; use public-domain dedication | Test-only upstream oracle helper; unmodified |
| `difficulty64.inc` | Exact excerpt of `src/cryptonote_basic/difficulty.cpp`, from `#if defined(__x86_64__)` through `check_hash_64`; Monero/CryptoNote BSD-style notices | Test-only compiled official multiplication/carry/64-bit check; one provenance comment added, code unchanged |
| `hashing_blob.inc` | Exact `get_block_hashing_blob` function from `src/cryptonote_basic/cryptonote_format_utils.cpp`; Monero/CryptoNote BSD-style notices | Test-only compiled function with small adapter types for supplied Merkle root/count; one provenance comment added, code unchanged |

Source: [official pinned tree](https://github.com/swap-dev/swap/tree/0e0cad7ed34420fb7132f1f100d0d42ddd6f1b6e).
License notices: [Swap BSD](licenses/Swap-BSD.txt),
[Tromp license alternatives](licenses/Tromp-LICENSE.txt), copied from reviewed
`tromp/cuckoo` commit `558528250f981e900e9d1b1d3fd87a741a54e6e5`.
These grants are compatible with the project's GPL-3.0-or-later contributions;
no fee condition is imposed on the GPL alternative.

The independent TST implementation uses the documented Swap/Tromp algorithm and
preserves its attribution. Its byte loads and arithmetic are portable standard
C++20. The original test oracle retains upstream aliasing/native-endian behavior;
its hashing-blob adapter requires a little-endian test host. The production
library and CLI do not include those helpers or depend on that adapter.

No GGM, GrinPro, micropool, Node/NAN, wallet, pool or generated solver
binary has been imported. Their Phase 0 licensing gates remain unresolved.
The later CUDA algorithm admission is recorded below.
No system package installation was performed. A temporary portable CMake 3.31.6
wheel from PyPI supplied the build tool on the development host; it is not a
repository dependency or redistributed artifact.

## Phase 1B solver admission

The incremental half-link adjacency and depth-limited simple-cycle DFS algorithm
in `src/solver/cpu_reference.cpp` is adapted from John Tromp's
[`src/cuckaroo/simple.cpp`](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/src/cuckaroo/simple.cpp)
and [`src/cuckaroo/graph.hpp`](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/src/cuckaroo/graph.hpp),
revision `558528250f981e900e9d1b1d3fd87a741a54e6e5`. Their root license explicitly
offers GPL-2.0-or-later; that alternative is selected and compatible with the
project's GPL-3.0-or-later additions. Original copyright attribution (John Tromp,
2013–2020) is retained in the adapted source; the complete upstream license text
is already in `licenses/Tromp-LICENSE.txt`.

This is a standard C++20 port of the algorithm, not a copied upstream miner:
owned arrays, explicit original edge IDs, deterministic jobs, bounded resource
accounting, cooperative cancellation and partial-result status replace the old
host/application code. Swap's big-endian appended uint32 nonce and 32-edge cycles
are used; generic Grin nonce serialization and 42-edge assumptions are not copied.
No upstream networking, thread launcher, mean/SIMD solver or GPU source is imported.

`c29s::sipblock64` exposes the complete chained 64-output block already defined
by the admitted Swap/Tromp algorithm. The selected-edge API uses that same block
and is checked against the unchanged official 29-bit implementation.

Tests generate two **modified, reduced-only** copies of the admitted official
`cuckaroo29s.cpp` in the build directory: `#define EDGEBITS 29` becomes 10 or 12.
Class/key symbols are renamed by preprocessor definitions to avoid collisions.
The algorithm, 32-cycle rule and original attribution remain intact. These copies
check reduced cycle membership only; upstream's 29-bit proof hash packing remains
unchanged and is not used as a reduced difficulty/hash oracle. They are explicitly
not official mainnet consensus implementations. The untouched 29-bit oracle
remains a separate target, and the historical mainnet fixture gate stays open.

## Phase 1C JSON parser admission

`yyjson/yyjson.c`, `yyjson/yyjson.h` and `yyjson/LICENSE` are exact upstream files
from **yyjson 0.10.0**, annotated tag object
`a963bbe338fb0a1e862637d1fc1389e357a07629`, commit
`9ddba001a4ea88e93b46932e5c5b87b222e19a5f`:
[official source](https://github.com/ibireme/yyjson/tree/9ddba001a4ea88e93b46932e5c5b87b222e19a5f).
Copyright (c) 2020 YaoYuan. Its explicit [MIT grant](yyjson/LICENSE) is compatible
with the project's GPLv3 terms; original attribution/license remains intact.
No source modifications. CMake disables unused writer/utilities, non-standard
JSON and fast floating-point conversion; UTF-8 validation remains enabled.

The client uses the reader's raw-number mode to preserve integer lexemes and a
fixed 256 KiB parsing arena. TST separately enforces frame, nesting, field and
request bounds. No dependencies are fetched during configure/build/test. A native
C parser avoids a heavyweight C++ JSON template dependency on the low-memory host.

Swap Stratum encoding/state handling and the Python mock are independently
implemented from the protocol behavior already reviewed in Phase 0. No code from
the license-gated micropool/public-pool/reference-miner controllers is imported.
Their fee, wallet, network-hosting and accounting machinery remains excluded.

## Phase 2A CUDA solver algorithm admission

Pinned source: Tromp/cuckoo
`558528250f981e900e9d1b1d3fd87a741a54e6e5`, already reviewed in Phase 0.
[Root license](licenses/Tromp-LICENSE.txt) explicitly offers GPL version 2 or later
as an alternative to FAIR MINING; we select GPL-2.0-or-later. It is compatible
with this project's GPL-3.0-or-later additions; no fee obligation is imported.

| Adapted project files | Upstream foundation and attribution | Scope |
| --- | --- | --- |
| `include/tst/detail/cuda_algorithm.hpp` | `src/cuckaroo/mean.cu`, `src/crypto/siphash.cuh`, `src/cuckaroo/cuckaroo.hpp`; John Tromp (2013–2020), Jiri Vadura/photon and John Tromp (2018–2020 CUDA mean) | Portable chained block arithmetic; Swap rotation/nonce/32-edge behavior from the already admitted official verifier. No assembly copied |
| `src/cuda/kernels.cu` | `src/cuckaroo/mean.cu`, Jiri Vadura/photon and John Tromp (2018–2020) | Alternating leaf peeling adapted to exact dense degree arrays and ID-preserving compaction. No bounded bucket code or zero-edge sentinel copied |
| `src/cuda/solver.cpp` | `src/cuckaroo/mean.cu` + `src/cuckaroo/graph.hpp`, John Tromp (2013–2020), Jiri Vadura/photon and John Tromp (2018–2020 CUDA mean) | Host stage orchestration and incremental adjacency DFS adapted with exact endpoint compression, original IDs, bounds/cancellation and CPU verification |

These are documented algorithm adaptations, not unmodified upstream file copies.
Contributor notices are retained in each adapted file, with the full selected
license alternatives above. GGM3 was evaluated but no source is admitted: its
Cuckarood semantics and unresolved per-file grant mapping are not carried over.
All module/stream/CLI/build/test glue is original project code. NVIDIA API headers,
SDK libraries and PTX binaries are not vendored. Optional builds compile **our**
kernels into PTX locally and use the installed Driver API. Vendor toolchain/driver
and GPU binary distribution obligations remain a separate release review.

## Windows native validation adapter

The admitted official verifier files remain unmodified. On MSVC x64 only,
`tests/oracle/msvc/sys/param.h` supplies little-endian platform constants missing
from the SDK for upstream portable_endian.h. This original test-only shim is
GPL-3.0-or-later, rejects other platforms, and changes no hashing/cycle logic.
Both untouched 29-bit oracle and deliberately reduced oracle targets use it.
Native reduced proofs and CPU reference sets agree; mainnet fixture gate stays open.

Phase 2B.3: `src/cuda/kernels.cu` adds original global two-bit degree classification
inspired by the admitted Tromp counting technique, under the same selected GPL
alternative and retained attribution. No new source import or license grant is
required; the regressing experiment is opt-in. See `docs/CUDA-LOCALITY.md`.

## Phase 2B.5 bucket prototype

`src/cuda/kernels.cu` adapts the bucket-local shared degree counting/filtering
structure of `src/cuckaroo/mean.cu::Round` at the same admitted Tromp revision
`558528250f981e900e9d1b1d3fd87a741a54e6e5` (Jiri Vadura/photon and John Tromp,
2018–2020). The existing GPL-2.0-or-later alternative and contributor notices
remain applicable and compatible with GPL-3.0-or-later. No new upstream file or
binary is imported. Original project histogram, prefix scan, bounds checking and
ID scatter replace upstream padded buckets and clamped writes; exact shared
counters replace its two-bit table. Original IDs/endpoints and zero-valued edges
remain valid. Executor/layout/test glue is project code. See
[CUDA-BUCKETED.md](../docs/CUDA-BUCKETED.md) for the bounded experiment.

## Phase 2B.6 direct endpoint layout

The new endpoint-plane bucket kernel in `src/cuda/kernels.cu` continues the
admitted Tromp `mean.cu::Round` high/low endpoint partition and shared degree
table adaptation (same pinned revision, GPL-2.0-or-later alternative, retained
Vadura/Tromp notices). Separate uint32 original IDs and uint16 local endpoint
records, exact prefix capacities and diagnostic decomposition are original project
code. No new upstream files, source grant or binary is imported. Two-bit degree
classification is not used. See [CUDA-ENDPOINT-LOCALITY.md](../docs/CUDA-ENDPOINT-LOCALITY.md).

## Phase 2D V2 feasibility admission

`src/cuda/v2_kernels.cuh` adapts `SeedA`, `Round`, `Increase2bCounter`,
`Read2bCounter` and endpoint recovery concepts from Tromp `src/cuckaroo/mean.cu`
at the already admitted `558528250f981e900e9d1b1d3fd87a741a54e6e5`.
Header copyright: Jiri Vadura/photon and John Tromp, 2018–2020. The pinned root
license explicitly covers the software with a GPL-2.0-or-later alternative;
that option is selected under the project's GPL-3.0-or-later distribution.
Original notices and full alternative license text remain. This is an algorithm
adaptation, with original checked capacities, full endpoint keys, no sentinel
edges, exact duplicate multiplicities and independent CPU verification.
`src/cuda/v2_executor.cpp` and layout/API/CLI/test glue are project code.
No additional upstream file, binary, PTX or fee/network controller is imported.

GGM3 `src/Cudacka/kernel.cu` at
`d850e0c83ba36070ed3414f9dd3b13aca47c5d68` was inspected: its file header
names FAIR MINING, while the root LICENSE is GPLv3. Per-file grant mapping
remains unresolved; no GGM3 source was copied. Its Cuckarood rotation/masks
are incompatible with Swap Cuckaroo29s and are not used.

## Phase 3B AMD OpenCL solver admission

| Adapted project file | Admitted upstream foundation | Selected terms and scope |
| --- | --- | --- |
| `src/opencl/kernels.cl` | Tromp/cuckoo `558528250f981e900e9d1b1d3fd87a741a54e6e5`, `src/cuckaroo/mean.cu`, `src/crypto/siphash.cuh`, via the project's admitted CUDA V2 adaptation | GPL-2.0-or-later alternative, distributed with project GPL-3.0-or-later additions. John Tromp (2013–2020); Jiri Vadura/photon and John Tromp (2018–2020). Chained blocks, bucket-local two-plane leaf peeling and deferred endpoint recovery; original checked appends, portable LDS reduction and 32-bit index hash. Swap rotation 21 and last-output semantics preserved. |
| `src/opencl/solver.cpp` | Same pinned `mean.cu` and `src/cuckaroo/graph.hpp`, via admitted project host recovery | Same GPL alternative and retained notices. Exact endpoint compression and incremental 32-cycle DFS, bounded work/cancellation and independent CPU proof verification. |

The [complete upstream alternative license](licenses/Tromp-LICENSE.txt) remains.
No new upstream source, controller, binary or dependency is imported. OpenCL C
source is embedded at configure time and compiled by the installed driver;
headers/runtime are user-installed, not bundled. Native backend/CLI/build/test
code is original project code. No NicolasFlamel1, GGM3 or license-gated source is
admitted by the earlier AMD research notes.

## Phase 3C.1 AMD execution batching

`src/opencl/solver.cpp` adds original event profiling and host dispatch/completion
orchestration around the already admitted kernels and CPU recovery. No upstream
source, dependency, binary or license election changes; Phase 3B's per-file grant
and notices remain. `src/opencl/kernels.cl` is unchanged. The CLI, profiling API,
tests and `tools/opencl_compare.py` are original project glue. See
[AMD execution receipt](../docs/AMD-OPENCL-BATCHING.md).

## Phase 3C.2 AMD early trimming

`src/opencl/kernels.cl` retains its admitted Tromp mean.cu foundation and notices.
Diagnostic classification/filter separation is an adaptation of existing project
code. The opt-in early layout uses original, checked odd bucket strides to reduce
GCN5 scatter aliasing; no new upstream implementation is copied. Existing
GPL-2.0-or-later election and full notices remain applicable. The historical Grin
OpenCL source was inspected as research only; its FAIR MINING file header is not
cleared and no code is imported. Fan-controller, service, test and orchestration
additions are original GPL-3.0-or-later project code.

## Phase 3C.3 AMD hash dispatch batching

`src/opencl/solver.cpp` changes original host scheduling around the already
admitted kernels. The retained implementation does not modify
`src/opencl/kernels.cl`, hash arithmetic or CPU recovery. API, CLI, test and
comparison additions are original GPL-3.0-or-later project code. No new upstream
file or dependency is imported; the Phase 3B per-file GPL election and notices
remain. [Execution receipt](../docs/AMD-HASH-BATCHING.md).

## Phase 3C.4 AMD kernel efficiency

The retained `src/opencl/solver.cpp` change is original host scheduling code
around the already admitted kernels. Kernel-level experiments were rejected and
removed; `src/opencl/kernels.cl` is unchanged from `7f1aaea`. API, CLI, focused
test and read-only telemetry additions are original GPL-3.0-or-later project
code. No new upstream file or dependency is admitted or imported; existing
license elections and notices remain. [Execution receipt](../docs/AMD-KERNEL-EFFICIENCY.md).

## Phase 3C.5 AMD pipeline utilization

`src/opencl/solver.cpp`, API/CLI diagnostics, tests and benchmark glue add original
GPL-3.0-or-later host scheduling and profiling code. Bounded device-side status
copies use existing buffers and standard OpenCL APIs; no upstream source,
dependency or binary is imported. Kernel source and the admitted GPL alternative
remain unchanged. [Pipeline receipt](../docs/AMD-PIPELINE.md).

## Phase 3D.1 AMD shard indexing

`src/opencl/kernels.cl` adds original power-of-two address helpers around the
already admitted endpoint load/append operations. Existing Tromp/Swap derivative
notices and GPL-3.0-or-later project licensing remain; no upstream source or
binary was newly imported. The original division/remainder path remains control.
`include/tst/opencl.hpp`, `src/opencl/solver.cpp`, `src/cli/opencl_solve.cpp`,
`tests/opencl_solver_tests.cpp`, `tests/check_opencl_solver_cli.py` and
`tools/opencl_compare.py` receive original option, validation and comparison
changes under their existing GPL-3.0-or-later notices. The retained experiment
and unchanged verification obligations are recorded in
[Phase 3D.1 evidence](../docs/AMD-SHARD-INDEXING.md).

## Phase 3E.2 AMD deferred proof-edge recovery

No new upstream source, binary or dependency is imported. `src/opencl/solver.cpp`
adds original host-side endpoint cycle search, bounded target-pair recovery and
ambiguous-mapping fallback around the already admitted Tromp `mean.cu` recovery
concept and `graph.hpp` incremental DFS. `src/opencl/kernels.cl` is unchanged
from the accepted Phase 3D.1 solver. API/CLI, tests, population/throughput harness
and documentation are original GPL-3.0-or-later project code. The existing Phase
3B per-file GPL-2.0-or-later election, notices and full alternative license text
remain applicable. See [deferred-recovery evidence](../docs/AMD-DEFERRED-RECOVERY.md).

## Phase 3E.3 AMD split-plane compact records

No new upstream source, binary or dependency is admitted or imported.
`src/opencl/kernels.cl` adds original compact generation/trim/gather kernels around
the already admitted Tromp/Swap bucket and SipHash derivative notices, retaining
the GPL-2.0-or-later alternative and existing per-file scope. `src/opencl/solver.cpp`,
API/CLI, tests, comparison/population harness and documentation are original
GPL-3.0-or-later project code. The compact path is opt-in; the accepted deferred
control is unchanged. See [compact-edge evidence](../docs/AMD-COMPACT-EDGES.md).
