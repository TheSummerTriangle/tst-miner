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

No GGM, GrinPro, micropool, Node/NAN, GPU kernel, wallet, pool or generated solver
binary has been imported. Those Phase 0 licensing gates remain unresolved.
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
