# TST Miner

A community mining suite for **Swap (XWP), Cuckaroo29s**, from **The Summer Triangle**.

Our goal is the highest-performing, most energy-efficient and user-friendly
open-source Swap miner we can build and validate. TST Miner is completely free,
with **permanently zero developer fees**. There will be no fee mining, mandatory
accounts, telemetry, advertisements or required proprietary services.

**Status: Native reduced CUDA correctness checked on RTX 3080; four sanitizer checks pass.**
Phase 1A positive-mainnet-proof acceptance remains blocked.
The offline library and CLI build on Debian/GCC. Component/differential tests
pass, but no authoritative full-size positive proof fixture has been established.
**Consensus compatibility is not yet declared.** The new solver runs bounded,
synthetic jobs in offline CLIs, including a bounded loopback mock-pool
session. The optional CUDA source adds edge generation, exact trimming and bounded
CPU cycle recovery/verification. Native reduced proofs pass the CPU/reference oracles;
bounded full-size feasibility passes; mainnet qualification remains open. There is no live miner, pool service or GUI. No GPU
support or mainnet performance result is verified by TST Miner.
This project is independent of Vega.cpp and Vega Control Center.

## Planned capabilities

- Native NVIDIA and AMD engines; Windows and Linux; single, multiple and mixed
  vendor GPUs, with modern and legacy support where validated and practical.
- Public pools, integrated solo mining and an integrated personal LAN pool.
- Automatic official Swap node installation, synchronization and management.
- Official wallet handoff using **public receiving addresses only**. Never enter
  a private key, view key, wallet password or recovery seed into TST Miner.
- A graphical setup wizard and an independently usable headless CLI.
- GPU detection and consent-based tuning with Efficiency, Balanced and Maximum
  Performance profiles.
- Local temperature, board power, VRAM, throughput and efficiency monitoring.

Mining always requires an explicit user start. Installation, opening the GUI,
node synchronization and device discovery must never start mining.
Node RPC, local control and pool listeners bind to localhost by default. LAN pool
access requires an explicit interface selection and access configuration.

Solo and personal LAN modes use a local Swap node and pay its configured public
address directly. They require no external mining service. Internet access is
needed for blockchain synchronization and peers, optional downloads and public
pool connections; an isolated node cannot follow the public chain.
Public pool operator fees and blockchain transaction fees are external costs,
not TST Miner developer fees, and must be shown when known.

## Technical direction

A C++20 core, a CPU correctness reference, CUDA for the first NVIDIA backend and
OpenCL for the first AMD backend. Vulkan remains an evaluated future option.
The engine will be independent of GUI, node, wallet and pool services.
Ampere and Vega are initial priorities; extensibility is a design goal, not a
compatibility claim.

## Project documents

- [Roadmap](ROADMAP.md): staged milestones and acceptance gates.
- [Architecture](docs/ARCHITECTURE.md): module boundaries and backend decisions.
- [Upstream research](docs/UPSTREAM.md): consensus, protocols, reuse and licenses.
- [Benchmark methodology](docs/BENCHMARKS.md): correctness and reproducibility.
- [Compatibility](docs/COMPATIBILITY.md): targets versus verified support.
- [CPU solver](docs/CPU-SOLVER.md): reduced offline jobs, backend interface and measurements.
- [Stratum client](docs/STRATUM.md): offline protocol lifecycle and localhost mock.
- [CUDA preparation](docs/CUDA.md): optional solver, resource bounds and CPU/native validation controls.
- [Native CUDA validation](docs/CUDA-VALIDATION.md): scoped sanitizer and bounded full-size feasibility results.
- [Agent guidance](AGENTS.md): scope and development rules.

## Repository layout

`src/` holds the CPU verifier, reference solver, CUDA preparation and offline CLIs; `include/tst/`
contains their public source interfaces. `services/` and `apps/` remain future
service/GUI boundaries. `tests/fixtures/` holds correctness data and `benchmarks/`
retains explicitly scoped measurement receipts. Test-only official consensus code
and the BLAKE2 implementation are admitted with notices in `third_party/`.
No live miner or node binary is bundled.

## Offline verifier build

Requires a C++20 compiler and CMake 3.20+. Tests also require Python 3 (standard
library only). Configuration and tests perform no downloads or network access.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 1
ctest --test-dir build --output-on-failure
./build/tst-verify --help
```

The full CTest run currently **fails the authoritative-positive-fixtures gate**
because the required fixture is absent; the component/offline suites have passing receipts. This is an
explicit acceptance blocker, not a successful full qualification. See
[verifier interface and validation status](docs/VERIFIER.md). Windows executable
paths depend on the CMake generator; Windows has not been tested.

## Reduced offline solver

```sh
./build/tst-solve --help
./build/tst-solve --run --seed 0 --nonce 18 --edge-bits 10 --graphs 1
```

This explicitly computes a small synthetic graph, reports JSON measurements and
returns reduced cycles if present. Running without `--run` starts no work.
The CLI refuses 29-bit execution and network jobs. See
[CPU-SOLVER.md](docs/CPU-SOLVER.md) for limits, API and the test command that
explicitly excludes the still-open mainnet fixture gate. Reduced results do not
establish mainnet consensus compatibility or mining performance.

## Offline pool lifecycle

```sh
python3 tools/mock_pool.py --scenario accept --lifetime 10
# In another terminal, use the ephemeral port printed by the mock:
./build/tst-session --run --port PORT
```

The native client authenticates, receives deterministic reduced work, runs the CPU
reference solver and handles mock proof responses. It connects only to literal
loopback, enforces finite limits and supports cancellation. No node or public pool
connection is made. See [STRATUM.md](docs/STRATUM.md) for controls, supported wire
formats, test scenarios and remaining compatibility gates.

## Contributing and license

Start with the [next scoped milestone](ROADMAP.md). Contributions must preserve
zero fees, public-address-only wallet integration, explicit mining consent and
upstream notices. Publish evidence before making speed or compatibility claims.

Copyright (c) 2026 TST Miner contributors.

Original TST Miner contributions, including these documents, are licensed under
**GPL-3.0-or-later**; see [LICENSE](LICENSE). The zero-fee promise is project policy,
not an extra restriction on recipients' GPL rights. Upstream components retain
their own licenses. No research-only code is incorporated by this foundation.

## Optional CUDA preparation

The default build is independent of CUDA and GPUs. `tst-cuda-info --help` does
not initialize a driver; `--list` reports a disabled backend unless built with
`-DTST_ENABLE_CUDA=ON` against an existing toolkit. The optional Driver API
solver compiles project kernels to PTX and uses the Driver API; CUDA remains
optional. `tst-cuda-solve --plan` only calculates payload bounds. Offline GPU work
requires explicit `--run`; default execution is reduced and full-size execution
needs another explicit flag and larger budgets. See [CUDA.md](docs/CUDA.md) for
CPU/emulated checks, opt-in Atlas tests and remaining qualification gates.

CUDA V2 feasibility is opt-in (`tst-cuda-solve --v2`); V1 remains the default.
See [architecture, validation and measured results](docs/CUDA-V2.md).
