# CUDA preparation (Phase 2A)

This branch provides host integration and a resource boundary, **no mining
kernels**. It does not establish NVIDIA support or change the outstanding
historical mainnet proof gate. RTX 3080 12 GB is the first planned hardware
validation target, not a verified device. No GPU performance or solver VRAM
requirement has been measured.

## Build and discovery

The default build uses no CUDA headers, libraries, driver or GPU. It builds the
`Solver` skeleton, resource manager, disabled native adapter, CLI and fake-driver
tests. It does not download anything or initialize CUDA during configuration,
build or tests.

```sh
cmake -S . -B build -DTST_ENABLE_CUDA=OFF -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 1 --target tst-cuda-tests tst-cuda-info
ctest --test-dir build -R '^cuda-' --output-on-failure
```

On a separately authorized validation machine with an existing NVIDIA toolkit:

```sh
cmake -S . -B build -DTST_ENABLE_CUDA=ON -DCUDAToolkit_ROOT=/path/to/toolkit
cmake --build build --parallel 1
./build/tst-cuda-info --list
# Optional context creation, only to obtain a free-VRAM snapshot:
./build/tst-cuda-info --list --memory
```

These are future instructions; the toolkit build and these hardware queries were
not executed on the development laptop. `--help` or no arguments queries nothing.
The CLI has no allocation or mining command. A disabled build reports `not-built`
for `--list`; it never silently substitutes a simulated device.

CMake's [FindCUDAToolkit](https://cmake.org/cmake/help/latest/module/FindCUDAToolkit.html)
supports host C++ without enabling the CUDA language. We use its
`CUDA::cuda_driver` imported target. There are no `.cu` files, nvcc compilation,
architecture flags, runtime-library bundles or precompiled kernels. An explicit
ON configuration requires the installed toolkit and fails if it is absent.
Enabled executables also require a functioning vendor driver/library at runtime;
the OS loader may fail before application error handling if it is missing.

This follows the established CUDA-first NVIDIA decision in
[ARCHITECTURE.md](ARCHITECTURE.md). The Driver API avoids bundling the CUDA runtime
and gives explicit context management. This choice does not settle vendor SDK /
GPL binary distribution questions: review them before shipping GPU binaries.
No vendor headers/libraries or upstream GPU code are copied into this repository.

## Interfaces and ownership

`include/tst/cuda.hpp` exposes CUDA-independent C++20 types:

- `Driver`: injectable enumeration, capability, context and memory operations.
  Native calls use the official Driver API; tests inject `FakeDriver`.
- `detect`: name, ordinal, PCI identifier, compute capability, multiprocessor
  count, warp size, thread limit and installed VRAM. It initializes the driver
  but does not retain a context or allocate memory. CUDA-visible device ordinals
  are local to the process. Marketing names never enable a solver automatically.
- `Session`: explicitly retains a selected device's primary context, validates
  the ordinal and manages a cumulative allocation budget. Operations push and
  pop the context, preserving the calling thread's previous context on success.
  It does not reset a device, change context flags, clocks, power, or protections.
- `Buffer`: move-only allocation owner. It holds a reference to the session state
  so buffers may outlive the `Session` handle. Destruction frees its allocation;
  the last state reference releases the retained primary context.
- `CleanupStatus`: shared, nonthrowing teardown error record. Keep it through
  destruction to inspect failures and the last native status. Subsequent session
  queries/allocations fail closed after any recorded cleanup failure; destruction
  still attempts cleanup. A failed free stays charged to the session budget;
  there is no forced reset or unbounded retry.
- `CudaSolver`: implements the existing `solver::Solver` contract without changing
  CPU, protocol, `Job`, `Candidate`, `Limits`, or `Result` interfaces.

The NVIDIA [primary context contract](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__PRIMARY__CTX.html)
requires balanced retain/release and separate push/pop handling. Contexts can be
shared with other CUDA clients; we release only our reference, never forcibly
reset another owner's state. There are no streams, events, worker threads or
asynchronous operations yet. Use a session and its buffers from one worker at a
time; concurrent access is not supported.

`CudaSolver::memory_required` and uncancelled `solve` throw typed
`Error(kernels_unavailable)` for **every** graph size. A pre-cancelled solve returns
`Status::cancelled`, no candidates and zero work counters. It never reports a
completed graph, guesses a CUDA memory plan, invokes the CPU solver as a hidden
fallback or opens a driver context. Future kernels must use the same job identity,
nonce, limits and stop token; all candidates must pass independent CPU verification
before submission. `tst-session` remains CPU/reduced/loopback-only.

## Memory, cancellation and errors

`Session::memory` queries current free/total bytes via `cuMemGetInfo`. Its context
may itself consume VRAM. Installed capacity and free VRAM are distinct; neither
proves the future solver will fit. Allocation checks are explicit library calls,
never part of discovery or CLI startup. The default allocation policy caps total
outstanding payload at 8 MiB and leaves 256 MiB free according to the snapshot.
These are conservative development policies, **not** a mining memory estimate.
Context/driver overhead is outside the payload budget; no pinned host memory is
allocated. Future authorized workloads must supply a measured memory plan.

Before `cuMemAlloc`, reject zero/host-unrepresentable sizes, cumulative budget
exhaustion, inconsistent free/total reports and insufficient free VRAM after the
reserve. Checks use subtraction to avoid unsigned overflow. The
[allocation API](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__MEM.html)
may still fail after preflight if availability changes; propagate that error and
retain native status. Allocation failures do not consume the budget. Resources
are not reused after teardown failure.

Stop tokens are checked before driver initialization/queries/allocation and
between stages. Cancellation during retain unwinds the context; cancellation
during allocation immediately rolls back the returned buffer. Synchronous vendor
calls cannot be preempted by this stop token. Operational errors are typed and
throw; cleanup records errors without throwing. The CLI returns nonzero for
native/disabled-build/cleanup errors and invalid arguments. A failed cleanup
requires operator review, not an automatic restart loop.

## Essential validation and remaining gates

The `cuda-backend-interface` suite exercises detection, empty/unavailable drivers,
invalid ordinals, context preservation, ownership/moves, budget and reserve
boundaries, allocation races/failures, cancellation rollback and cleanup errors
through the actual resource manager with a fake driver. `cuda-info-help` and
`cuda-disabled-cli` exercise safe startup and unavailable/invalid requests.
Only tiny host objects are used; fake byte counts allocate no device/graph RAM.

These tests do **not** compile or execute the native CUDA adapter against a real
SDK, test a driver, validate Ampere, validate Windows, measure GPU memory use or
establish mainnet consensus compatibility. The authoritative positive fixture
CTest remains unchanged and open. Unmodified Phase 1A/B/C validation receipts are
retained rather than rerun for this isolated new library.

Next: a separately authorized toolkit build and read-only discovery on the
RTX 3080 12 GB, followed by a tiny explicit allocation/cancellation lifecycle
check under existing safety protections. Kernels, GPU benchmarks and live mining
need their own scoped assignment and correctness gates. OpenCL preparation can
reuse the host resource/error principles independently; it is outside Phase 2A.
