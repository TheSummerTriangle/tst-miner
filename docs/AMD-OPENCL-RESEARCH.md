# AMD OpenCL Cuckaroo29s solver — Phase 3B

The first functional AMD solver targets the dedicated **Vega 64, 56 CU, 8 GiB**.
The Frontier Edition remains dedicated to inference and must never run this solver.
Phase 3B authorizes bounded provisional offline synthetic execution only. No live
mining, main merge, hardware controls or NVIDIA worktree changes are authorized.
The historical mainnet fixture acceptance gate remains **OPEN**.

The earlier Phase 3A notes were a preliminary sketch, not a license admission or
an algorithm specification. Cuckatoo/Grin C29 variants are not Swap Cuckaroo29s.
No NicolasFlamel1 or uncleared reference-miner code was imported. The actual
foundation is the already admitted Tromp-derived project CUDA V2 architecture;
[per-file provenance](../third_party/README.md#phase-3b-amd-opencl-solver-admission)
and [upstream decision](UPSTREAM.md#phase-3b-amd-opencl-admission) record the scope.

## Implementation

`src/opencl/kernels.cl` compiles at runtime as OpenCL C 1.2. Swap's chained
64-output SipHash blocks use rotation 21, preserve the last output without
self-XOR, and use CPU-derived keys with Swap nonce serialization. Graphs preserve
zero endpoints and duplicate endpoint-pair multiplicity. No fee or network code
is present.

Generation writes compact `uint2` endpoint records directly into high-endpoint
buckets. Alternating U/V leaf peeling uses bucket-local seen-once/seen-twice
bitplanes: 4 KiB maximum degree state plus 1 KiB reduction LDS. Workgroups contain
256 work items (four GCN5 wavefronts); barriers and LDS reductions make no CUDA
warp-32 assumptions. One trim round means two endpoint passes. Multiple buckets
share each dispatch; up to eight dispatches are queued before a status/cancel
check. Buffers, program and queue persist across graphs; a cancelled graph drains
before reuse. Partial initialization is never published as reusable state.

At 29 bits there are 32,768 buckets of 16,384 endpoint labels. Initial capacity
is 17,408 edges per bucket, second-plane capacity 12,288. Every append is checked;
any overflow rejects the entire graph. These statistical capacities do not claim
that every possible graph fits. No clamping or silent edge loss is permitted.
Each endpoint plane is sharded into four allocations because Rusticl reports a
2,147,483,647-byte maximum buffer object. Full-size device payload is
**7,792,230,408 bytes** (7.257 GiB); host payload bound with 64 solution slots is
12,068,352 bytes. The plan includes both domains; driver/JIT overhead is separate.
A 512 MiB free-VRAM reserve is enforced using a supported AMD query or the
PCI-matched Linux VRAM counters; missing reliable free-memory data fails closed.

The surviving endpoint tail enters a checked 32-bit index hash. A second chained
SipHash sweep restores every original edge ID, including duplicate endpoint
pairs. CPU recovery sorts IDs, compresses endpoint labels exactly, and performs
bounded incremental 32-cycle DFS. Every candidate passes independent CPU
verification, including the production Swap verifier for 29-bit graphs. There is
no GPU-to-submission shortcut. Work limits cover both generation sweeps, dispatched
trim/gather groups, survivor validation and DFS visits.

## Build and explicit execution

The default build and CTest suite never execute GPU kernels. Configure the native
backend with an existing OpenCL SDK/runtime:

```sh
cmake -S . -B build -DTST_ENABLE_OPENCL=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target tst-opencl-info tst-opencl-solve tst-opencl-solver-tests
ctest --test-dir build -R opencl --output-on-failure
RUSTICL_ENABLE=radeonsi build/tst-opencl-info --list
```

Discovery prints PCI identity and maximum allocation size without creating a
context. Native solver execution requires an exact `--pci-bus` match; ordinal
alone is insufficient, and Frontier Edition devices are rejected. Cross-check
the selected address with PCI/sysfs model and memory before execution. Do not
assume that device 1 always identifies the development GPU.

Native Rusticl installation initially lacked Clang's `opencl-c-base.h`. Matching
Ubuntu `libclang-common-21-dev` **1:21.1.8-6ubuntu1** was downloaded on the laptop,
SHA-256 checked and extracted into the isolated validation directory. No system
package was installed and no remote network access was used. If headers are
similarly missing, point CMake at the extracted `usr/lib/llvm-21/lib/clang/21/include`
with `-DTST_OPENCL_COMPILER_INCLUDE_DIR=<header-directory>`. This is an optional
local toolchain path; headers are not vendored or redistributed by the project.
Package SHA-256: `c7188f593d77017a4ebb6fea76bb4b5180a3e5a1e7b9f0e3dbd5f5abf7e7183e`.

Planning does not load a driver, even when OpenCL is disabled:

```sh
build/tst-opencl-solve --plan --edge-bits 29 --allow-full-size --memory-bytes 8589934592
```

For explicitly authorized reduced validation, substitute the verified development
GPU PCI address below. The supervisor permits only AMD device ID `687f`, requires
temperature sensors, stops at the lower of 85 C or critical-minus-5 C, samples at
200 ms, and enforces a 300-second maximum. It reads sensors without changing fans,
clocks, voltages or power limits. CLI cancellation also handles SIGINT/SIGTERM.

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_supervise.py \
  --pci-bus <verified-bdf> --seconds 60 -- \
  build/tst-opencl-solver-tests --native <verified-bdf>
```

The separate `--native <verified-bdf> --full` test runs only the full-size fixture
and host gates, after reduced validation has passed. Full CLI execution additionally
requires `--allow-full-size` and explicit sufficient memory/work/time budgets.
No installation, discovery, plan or ordinary CTest invocation starts mining.

## Essential native validation and first measurement

Platform: Linux 7.0.0-30-generic, Mesa Rusticl 26.0.3-1ubuntu1, LLVM/Clang 21.1.8,
GCC 15.2.0. Native compilation and execution took place in a separate AMD validation
snapshot. The inference service retained its original PID and remained active;
no Frontier kernels, hardware-control writes, service restarts or mining occurred.

- Five focused native-build CTest checks passed, including the CPU solver and
  synthetic proof regressions; the OpenCL backend retains 33 assertions.
- Explicit reduced native suite: **79 assertions**. Exact CPU/GPU survivors and
  proof sets agree at 10/12 bits; the known reduced seed-0 nonce-18 proof recovers.
  15/16-bit graphs exercise two/four shards and multiple 64-edge chunks. Cold and
  warm cancellation, reuse after cancellation, work limits and overflow rejection
  pass. Ordinary test invocation performs host checks only.
- Native CLI completes consecutive nonces 18/19 and reports resource reuse on
  the second graph; the disabled build passes five focused OpenCL CTest checks.
- One 29-bit synthetic seed-0 nonce-41 graph completed 128 passes, retained exactly
  **132,054 survivors**, and recovered the known 32-edge proof. The unchanged
  official Swap oracle accepted it. Full fixture invocation: **28 assertions**.
  This is synthetic validity, not historical mainnet acceptance or live shares.

| First full graph, including CPU recovery | Seconds |
| --- | ---: |
| Entire solve, including startup | 7.782739 |
| Generation | 1.478882 |
| Trimming | 5.478868 |
| Deferred ID recovery and readback | 0.533183 |
| CPU recovery | 0.102179 |
| Program/queue initialization | 0.047323 |
| Persistent allocation | 0.001285 |

Single-graph startup-inclusive throughput is **0.128489 graphs/s**; this is not a
steady-state campaign or a comparison to other miners. There were 777 explicit
synchronizations. Sampled peak target-device VRAM was **7,889,776,640 bytes**
(7.348 GiB), including runtime overhead. Maximum sampled temperature was 37 C.
VRAM returned to its 8,355,840-byte baseline after cleanup.

The available `power1_input` sensor is labelled **PPT**, not established board
power. Its 40 samples averaged 53.25 W; trapezoidal integration yielded 420.51 J
across the sampled test-process window. Readings are coarse, hardware update
cadence is unknown, and the final unsampled interval is omitted. These are raw
PPT observations only; **board power, wall energy and graphs/J are unavailable**.
No efficiency claim is made from this sensor. See the
[sanitized receipt](../benchmarks/phase3b-opencl-solver.json).

**Next measured bottleneck:** trimming (5.479 s, about 70% of solve time).
This receipt does not attribute that total to an individual kernel or memory
operation. Generation is next at 1.479 s. No additional optimization or broad
benchmark campaign was performed after functional qualification.

Phase 3C.1 retains this implementation as control and adds opt-in host execution
batching plus event profiling. See [matched execution measurements](AMD-OPENCL-BATCHING.md).

Phase 3C.2 adds opt-in [odd-stride early trimming](AMD-EARLY-TRIMMING.md) and the
explicitly authorized [independent Vega64 fan controller](AMD-FAN-CONTROL.md).
The batched control and historical mainnet fixture gate are preserved.

Phase 3C.3 profiles generation/recovery and adds opt-in
[hash dispatch batching](AMD-HASH-BATCHING.md), using `--batched --early-trim` as
control. Hash kernels, trim semantics and device payload remain unchanged.

Phase 3C.4 evaluates wave utilization, compiler resources, workgroup sizes,
memory layouts and actual clocks. The retained
[kernel-efficiency change](AMD-KERNEL-EFFICIENCY.md) changes trim dispatch geometry
rather than kernel arithmetic, with an explicitly enlarged cancellation work
window and the existing independent thermal protection.

Phase 3C.5 profiles queue gaps, status/record transfer payloads and CPU recovery.
The opt-in [paired status pipeline](AMD-PIPELINE.md) retains all accepted control
flags, reuses idle storage, and validates queued overflow/cancellation before
publishing output. Kernel source and device allocations remain unchanged.

Phase 3D.1 retains [power-of-two shard addressing](AMD-SHARD-INDEXING.md).
Phase 3E.2 retains opt-in [deferred proof-edge recovery](AMD-DEFERRED-RECOVERY.md).
Phase 3E.3 evaluated [split-plane 48-bit bucket records](AMD-COMPACT-EDGES.md):
the layout is exact and saves 1.812 GiB but regresses complete-graph throughput
29%, so it remains an opt-in experimental memory path while deferred recovery
stays the accepted control. Phase 3E.4 measured the [generation decomposition](AMD-GENERATION-DECOMPOSITION.md)
and recorded hierarchical LDS staged generation and atomic-reservation
optimisation as no-go: atomics are 3.03% of generation, exact-bucket staging
cannot coalesce, and a coarse rebucket pass costs at least 0.164194 s, 9.3x the
10% target. The historical mainnet fixture gate remains open.
