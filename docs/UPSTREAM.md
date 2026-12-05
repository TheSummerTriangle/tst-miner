# Upstream investigation

Research date: **2026-12-03**. Findings distinguish source inspection, upstream
claims and TST validation. No upstream miner or node was executed. Immutable
revisions are in [upstream-sources.json](upstream-sources.json); links below pin
reviewed source. Repository metadata alone was not used to establish licensing.
Phase 0 incorporated no source. Phase 1A now admits the specifically listed
Swap v3.4.1 verifier/oracle and BLAKE2 files in
[third_party/README.md](../third_party/README.md). Phase 1B further adapts Tromp's incremental CPU graph-search algorithm under its
explicit GPL alternative and uses reduced-only test builds of the admitted Swap
verifier; see the same admission record. Other reuse gates below remain in force. This does not establish positive-proof consensus compatibility.

## Current Swap consensus and encoding

The official latest release at review is **v3.4.1**, published 2026-05-28, commit
`0e0cad7ed34420fb7132f1f100d0d42ddd6f1b6e`. Reviewed master is
`32dd8f1755cb4a602909f4979ebd5a5caf637855`. A targeted diff found no differences
between those revisions in the verifier directory, block/header serialization,
longhash dispatch, hardfork table and template/submission RPC files cited below.
This establishes the published source contract; no live chain/node qualification
was performed. [Official release](https://github.com/swap-dev/swap/releases/tag/v3.4.1).

| Requirement | Finding from the pinned source |
| --- | --- |
| Graph | Cuckaroo29s: `EDGEBITS=29`, `2^29` edge indices, 29-bit endpoints in each bipartition |
| Proof | Exactly 32 strictly ascending, distinct indices, each in `[0, 2^29-1]`, forming one complete 32-edge cycle; reject branches, dead ends and shorter/disconnected cycles |
| Graph key | BLAKE2b configured for a 32-byte digest of the hashing blob plus the miner nonce; digest decoded into four little-endian 64-bit SipHash state words |
| Edge generation | Chained SipHash-2-4 state across a block of 64 indices; each of the first 63 outputs XORs the last output; low/high 32-bit halves masked to 29 bits produce endpoints |
| Proof hash | Pack each sorted edge into 29 bits, least significant bit first, concatenate into exactly `32*29/8 = 116` bytes; BLAKE2b-256 of this packing |
| Difficulty | Node reverses the cycle digest for its little-endian integer hash convention; positive-difficulty acceptance requires integer product at most `2^256-1`. The 64-bit path also rejects the all-ones sentinel. `FORCE_FULL_128_BITS` enables the full-width 128-bit path |
| Nonces | Header stores `nonce8` (64-bit extranonce, since version 11) and `nonce` (32-bit search nonce) separately; graph hashing appends the search nonce **big-endian**, whereas the serialized block stores it little-endian |
| Activation | Mainnet Cuckaroo activates at height 555555/version 10; the table lists version 11 at height 750000. Later symbolic version constants are not proof of activation |
| Cadence | Source target block interval is 15 seconds; cancellation/stale work matters |

Authoritative paths: [node verifier](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/crypto/cuckaroo/cuckaroo29s.cpp), [block header](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/cryptonote_basic/cryptonote_basic.h), [hashing blob](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/cryptonote_basic/cryptonote_format_utils.cpp), [PoW dispatch](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/cryptonote_core/cryptonote_tx_utils.cpp), [difficulty comparison](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/cryptonote_basic/difficulty.cpp),
[hardfork table](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/hardforks/hardforks.cpp), [network constants](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/cryptonote_config.h). The hashing blob is a protocol-specific construction; it
is not interchangeable with the serialized block header or Grin's header.
Its version-11 suffix includes `nonce8`. Use explicit byte encoding and fixtures
rather than host-endian struct copies or assumptions about fixed offsets.

The [Swap mining developer wiki](https://github.com/swap-dev/swap/wiki/Develop-for-Swap-Mining)
identifies the 32-edge change, pool-side nonce allocation through the Grin
NiceHash extension and the required proof-bitpacking change. It is historical
integration guidance, not a replacement for the current node verifier. Grin
Cuckaroo29/42-edge, Cuckarood29, Cuckaroom29, Cuckatoo and Tari variants must not
be treated as interchangeable merely because a miner calls an algorithm C29.

## Pool protocol and job contract

[micropool implementation](https://github.com/swap-dev/micropool-gui/blob/3988c3ed5fed52f3b07dbd3b5bdfc7f774bb5500/main.js), [public pool implementation](https://github.com/swap-dev/cryptonote-swap-pool/blob/4733293df81a76ed74c5f71a89346e5d5ca19ec8/lib/pool.js) and [reference messages and proof hash](https://github.com/swap-dev/SwapReferenceMiner/blob/bb215d694d45a4312e5420b2acae0c020429f8d7/src/SharedSerialization/Comm.cs) establish the actual Swap dialects:

- Newline-delimited JSON-RPC over TCP, with methods `login`, `getjobtemplate`,
  `submit` and (where implemented) `keepalive`. Public TLS is adapter/endpoint
  dependent; certificate checking must stay enabled when TLS is used.
- Login uses `login`, `pass`, `agent`. Personal micropool's login identifies a
  worker; its globally configured receiving address determines coinbase rewards.
  Public pools generally use an address plus their own worker/difficulty syntax.
- Job fields include `algo: "cuckaroo"`, `edgebits: 29`, `proofsize: 32`,
  `noncebytes: 4`, `difficulty`, `height`, `job_id`, and hex `pre_pow`. Older clients
  omit some descriptors. Micropool sends both requested jobs and pushed
  `getjobtemplate` updates using `result`; other clients may expect `params`.
- Submission carries `height`, `job_id`, numeric 32-bit `nonce`, `pow` as 32 edge
  integers, and optionally `edge_bits` according to the dialect. Retain the job
  identity on asynchronous replies; never submit a new job's proof as an old one.
- In micropool, the template hashing blob loses its 8-byte nonce8 suffix and gets
  a worker/job-specific nonce8 before the miner appends its 4-byte search nonce.
  The newer adapter must allocate disjoint nonce spaces across workers/devices,
  handle exhaustion/reconnects and preserve the exact supplied `pre_pow` bytes.
- Represent difficulty, job IDs and heights without JavaScript double rounding.
  The current node exposes wide-difficulty fields; public adapters must preserve
  exact integers or reject unrepresentable values explicitly.

The old public pool and micropool differ in field types and state handling. Build
separate captured/synthetic dialect fixtures; do not promise universal Stratum
compatibility. Public pool liveness, authentication syntax and acceptance against
current services remain untested. Reject unknown graph/proof parameters safely.

## Node RPC and submission

Use the local official daemon's HTTP JSON-RPC `/json_rpc` interface. The reviewed
source's mainnet RPC default is **19950**, but configuration must supply the
actual endpoint. [RPC definitions](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/rpc/core_rpc_server_commands_defs.h) and [RPC handlers](https://github.com/swap-dev/swap/blob/32dd8f1755cb4a602909f4979ebd5a5caf637855/src/rpc/core_rpc_server.cpp) define:

- `getblocktemplate` with a public `wallet_address`, `reserve_size` (at most 255),
  and optional `prev_block` or `extra_nonce`. Nonempty `extra_nonce` and nonzero
  `reserve_size` cannot be combined. Mining to subaddresses is explicitly rejected.
- Response: `blocktemplate_blob`, `blockhashing_blob`, `height`, `prev_hash`,
  `reserved_offset`, `expected_reward`, `difficulty`, `wide_difficulty` and
  `difficulty_top64`, plus status. Treat irrelevant inherited fields as opaque;
  do not interpret them as evidence that Swap uses another PoW algorithm.
- A valid graph cycle alone is insufficient: check the network target, insert
  nonce8, search nonce and cycle into the correct full template serialization,
  then `submitblock` with a one-element array containing that full block as hex.
  Preserve all transactions and coinbase data. The node validates size, proof,
  difficulty and chain state; report RPC errors and non-OK status explicitly.
- Sync/readiness gates precede mining. Monitor tip changes through bounded RPC
  polling initially; optional notifications can reduce latency later. Handle
  reorgs, same-height template replacements and reconnects explicitly.

The historical micropool writes fixed block offsets 39/47/51, retains only a
current and previous job, polls/accepts local block notifications and estimates
graph rate from shares. These are observations, not safe new serialization or
measurement specifications. Use parsed templates and job records instead.

## Wallet integration

The [official site](https://getswap.eu/) links official wallet/node downloads.
Use external official wallet software to create and manage funds. TST Miner
accepts only the public receiving address and validates network/checksum/type
against admitted official address code or the node. For solo/LAN, require a
standard mainnet address initially; node template RPC rejects subaddresses.
Do not assume integrated-address payment-ID behavior is valid without a fixture.

No wallet RPC, signing, balance scanning, wallet file import, private view key,
seed or spend key is needed to generate coinbase rewards. Opening an official
wallet or copying its public address is sufficient integration for the wizard.
Automated distribution to many recipients would require wallet spending authority;
it is deliberately excluded from the personal pool design.

## Solver and project inventory

| Upstream | Available implementation and intended use | License/provenance finding and admission decision |
| --- | --- | --- |
| [swap-dev/swap](https://github.com/swap-dev/swap/tree/32dd8f1755cb4a602909f4979ebd5a5caf637855) | C++ consensus verifier, built-in CPU solver, daemon and CLI wallet. Primary correctness oracle; reuse the official daemon as an external process | Root Monero BSD-style 3-clause with additional notices; Cuckaroo code credits Tromp. Audit selected files and their derivation, not a blanket root-license assumption |
| [swap-dev/SwapReferenceMiner](https://github.com/swap-dev/SwapReferenceMiner/tree/bb215d694d45a4312e5420b2acae0c020429f8d7) | C#/.NET controller, CUDA sources (`Cudacka`, `Cudacka10`), OpenCL kernel, CPU cycle finding, Swap proof packing and protocol adaptation. Useful baseline and porting guide | Root GPLv3 text; GPU files specifically name FAIR MINING and README links Tromp's license. Candidate only after per-file grant mapping; controller contains legacy fee connections/scheduling and must not be imported |
| [mozkomor/GrinGoldMiner](https://github.com/mozkomor/GrinGoldMiner/tree/d850e0c83ba36070ed3414f9dd3b13aca47c5d68) | Open-source GGM3 C#/CUDA/OpenCL miner with released speed improvements; discontinued and targets Cuckarood29. Candidate optimization ideas/adaptation, not Swap-ready | GPLv3 root plus file-specific FAIR MINING notices. Restore Swap semantics and resolve exact file licensing before reuse; no precompiled PTX imports |
| [mozkomor/GrinProMiner](https://github.com/mozkomor/GrinProMiner/tree/095a3d5cfc3dc07b7249d982fd301b1757bea9e3) | Release/documentation repository; Swap 2.2 Windows asset exists. Historical binary comparator only | No source license at repository root; do not copy/disassemble binaries into this project. Optimized code release question is answered separately below |
| [tromp/cuckoo](https://github.com/tromp/cuckoo/tree/558528250f981e900e9d1b1d3fd87a741a54e6e5) | Native C++ CPU `simple`/`mean`, SIMD `mean29x8`, CUDA `mean.cu`; reference algorithms, CPU solver and CUDA starting point | [explicit license alternatives](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/LICENSE.txt) explicitly offers FAIR MINING **or GPL version 2 or later**. Select the GPL alternative for covered code and preserve notices; suitable reuse candidate for GPLv3 project |
| [mimblewimble/grin-miner](https://github.com/mimblewimble/grin-miner/tree/58ed70be89c10149634372799d28a3fbaf43b925) | Rust miner/plugin ABI, CPU/CUDA wrappers and OpenCL modules. Useful scheduling/protocol and kernel reference; native host integration would be rewritten/adapted | Root Apache-2.0; embedded OpenCL source in `ocl_cuckaroo/src/trimmer.rs` has its own FAIR MINING notice. Submodule `tromp/cuckoo` has its own license. Root Apache badge does not clear the full solver |
| [swap-dev/micropool-gui](https://github.com/swap-dev/micropool-gui/tree/3988c3ed5fed52f3b07dbd3b5bdfc7f774bb5500) | Electron GUI with inline Node TCP pool, daemon RPC client and generated JS verifier. Best small personal-pool modernization candidate | `package.json` declares lowercase `0bsd`, but no standalone license grant/text; generated verifier carries third-party notices. Hold imports pending grant and provenance clarification |
| [swap-dev/cryptonote-swap-pool](https://github.com/swap-dev/cryptonote-swap-pool/tree/4733293df81a76ed74c5f71a89346e5d5ca19ec8) | Node.js public pool with Redis accounting, payouts, API/website and native hash/blob extensions. Protocol reference; too much custodial machinery for personal LAN mode | README says GPLv2; package says GPL-2.0. No clear project-wide later-version election established. Treat as GPLv2-only for planning; do not combine code into a GPLv3 derivative |
| [swap-dev/swap-micropool](https://github.com/swap-dev/swap-micropool/tree/1bd3163f8b1526ed350a937b98a985978faed3f2) | Earlier dependency-light Node micropool, C verifier source and Emscripten build recipe; useful for tracing generated artifacts | Metadata declares 0BSD; no complete top-level license/provenance resolution. Source availability helps trace GUI verifier but does not itself clear permission |
| [swap-dev/node-cuckaroo29s-hashing](https://github.com/swap-dev/node-cuckaroo29s-hashing/tree/da646706e3e269e843e3b65871f8cb7d3c548947) | Native Node/NAN verifier and cycle-hash/target bindings used by the public pool | Metadata declares `0bsd`; no complete root license text. Mixed Tromp/BLAKE2/helper sources require per-file admission. Research only for now |
| [swap-dev/node-cryptoforknote-util](https://github.com/swap-dev/node-cryptoforknote-util/tree/f3cc70cc0171e861e31028a9e62cd799516cfea8) | Swap-specific CryptoNote blob utility fork | No top-level license identified. Public pool actually points to the MoneroOcean fork in its package manifest; do not silently substitute this fork. Research only |
| [swap-dev/cuckoo](https://github.com/swap-dev/cuckoo/tree/4020070318d944caca7b8e66adb9daf25a3c9992) | Older Swap fork of Tromp's project; predates the Swap Cuckaroo transition | Dual FAIR MINING/GPL-2.0-or-later text present. No advantage established over directly pinning relevant Tromp Cuckaroo sources |
| [swap-dev/swap-gui](https://github.com/swap-dev/swap-gui/tree/5d7c23675d45b288320463c3dd20205cf21d0042) | Official external wallet GUI reference; not a miner dependency | BSD-style root with Qt and other separate dependency obligations; use official wallet externally rather than embed it |

### Was optimized GrinProMiner source ever released?

**Yes, its authors state the GrinPro2 speed improvements were released as GGM3.**
The [GrinPro 3.0 release](https://github.com/mozkomor/GrinProMiner/releases/tag/3.0)
redirects to GrinGoldMiner and explicitly says Swap is not supported by GGM3.
The [GGM 3.0 release](https://github.com/mozkomor/GrinGoldMiner/releases/tag/3.0)
says it integrates all GrinPro2 speed improvements for the July 2019 Cuckarood29
fork. The reviewed GGM tree contains actual CUDA/OpenCL/C# source. Conversely,
the reviewed GrinPro repository has only a README, and its branch/tag history and
six listed commits expose no standalone optimized Swap source release. GitHub's
auto-generated source archives for those tags do not change that distinction.

Therefore porting GGM3 ideas is plausible; assuming a licensed, drop-in GrinPro
Swap solver exists is not justified. Current GGM kernels change graph semantics;
replacing only 42 with 32 is insufficient.

### CUDA, OpenCL and Vulkan findings

Concrete CUDA and OpenCL solver sources exist in the repositories above. The
reference OpenCL kernel uses local/global atomic operations, 64-bit exchange,
large bucket buffers and local-memory barriers; it declares
`cl_khr_int64_base_atomics` and `cl_khr_int64_extended_atomics`.
[reference CUDA kernel](https://github.com/swap-dev/SwapReferenceMiner/blob/bb215d694d45a4312e5420b2acae0c020429f8d7/src/Cudacka/kernel.cu) and [reference OpenCL kernel](https://github.com/swap-dev/SwapReferenceMiner/blob/bb215d694d45a4312e5420b2acae0c020429f8d7/src/OclSolver/kernel.cl) are direct evidence, independent of product marketing.

No Swap Cuckaroo29s Vulkan solver was identified in the reviewed sources or the
bounded GitHub/web search. This is a search result, not proof that none exists.
A Vulkan port would require an independently validated compute pipeline,
64-bit integer operations/atomics as actually needed, subgroup-aware behavior,
buffer synchronization and memory-budget management. See the
[backend decision](ARCHITECTURE.md). No CUDA/OpenCL/Vulkan performance ranking
has been measured by TST Miner.

## Performance references, not TST results

| Source | Published reference | Limits |
| --- | --- | --- |
| [GrinPro README](https://github.com/mozkomor/GrinProMiner/blob/095a3d5cfc3dc07b7249d982fd301b1757bea9e3/README.md) | GrinPro 2.1 claims Polaris 2.2–2.8 GPS and Vega 4.5–5.1 GPS | Grin C29 claim, not a validated XWP/32-edge benchmark; clocks, power and exact cards unspecified |
| [GGM README](https://github.com/mozkomor/GrinGoldMiner/blob/d850e0c83ba36070ed3414f9dd3b13aca47c5d68/README.md) | GGM3 claims up to 60% faster than GGM2 | Different release/PoW; not a same-condition Swap comparison |
| [Swap site miner list](https://getswap.eu/) | Reference miner described as inefficient; lists GMiner 2.58 and NBMiner 35.2 as last C29s versions, plus lolMiner `CR29-32` | Historical availability/VRAM guidance, not current-driver validation or reproducible speed results |
| [Tromp GPU notes](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/GPU.md) | Historical CUDA development timings and memory/power discussion | Document itself flags obsolescence and covers a different Cuckoo configuration; useful methodology context only |

GMiner, NBMiner, lolMiner and GrinPro binaries may be optional, user-authorized
external comparison tools where their own terms permit. They are not source
reuse or bundled dependencies and may contain developer fees. Verify algorithm
support in the exact binary, record fee intervals and effective user work, and
never present their results as a zero-fee implementation. No defensible Ampere
12 GB or Vega FE Swap baseline was established in Phase 0. Do not turn unrelated
Cuckaroo/Cuckarood online calculators into performance targets.

## License and dependency decisions

Original TST contributions use **GPL-3.0-or-later**. This accommodates Tromp's
explicit GPL-2.0-or-later alternative, suitably licensed GPLv3 adaptations and
compatible permissive code when notices are preserved. Do not silently convert
FAIR MINING into MIT or assume that charging zero fees automatically resolves
all GPL compatibility questions. File-level grants control.

| Component family | Findings / required decision before adoption |
| --- | --- |
| Tromp solvers | Explicit GPL alternative is available at the pinned root. Verify coverage of each imported file, retain attribution and provide corresponding source |
| GGM/reference kernels | README links the FAIR license with a GPL alternative, but files and authorship must be mapped to that grant. If ambiguous, obtain explicit permission or implement independently |
| BLAKE2 reference | Headers offer CC0, OpenSSL or Apache-2.0 alternatives. Prefer an explicitly selected compatible alternative and retain the original notices; avoid copying unrelated helpers without checking them |
| Legacy .NET stack | .NET Core 2.2, ManagedCuda, OpenCL.NET and JSON packages occur in old manifests. No reason to ship that runtime/controller in the native design; transitive licenses would still need pinned review if reused |
| Micropool | Electron 4.2.12, electron-json-storage and electron-context-menu ranges; no lockfile found. The CLI ancestor includes C verifier build inputs. Complete 0BSD grant/provenance and generated-code notices before modernization; regenerate from admitted source, never ship opaque generated blobs |
| Public pool | Redis, Node, NAN/native hash/blob modules, floating dependency ranges, git:// references and wallet-RPC payment processing. Dependency and GPL-version issues reinforce using it as a protocol reference, not bundling it |
| Official node/wallet | BSD-style project plus separately licensed cryptography, database and build dependencies. Use official external artifacts; redistribution still needs notices and artifact provenance, not just a download URL |
| Future native dependencies | Choose minimal, pinned, GPLv3-compatible libraries. Qt 6 is a GUI candidate, not an adopted dependency. Record module-specific LGPL/GPL obligations before packaging |
| GPU toolchain/runtime | CUDA compiler/runtime and vendor drivers have their own terms. Prefer user-installed drivers and evaluate CUDA Driver API loading versus runtime bundling; establish GPL/runtime distribution compatibility before binaries ship. Dynamic loading alone is not a licensing exemption |

License compatibility references: the [GNU license list](https://www.gnu.org/licenses/license-list.html)
and [GPL compatibility FAQ](https://www.gnu.org/licenses/gpl-faq.html#AllCompatibility).

This is a component admission assessment, not a claim that every upstream
transitive dependency has been cleared. No incompatible or unclear code was
imported to complete Phase 0. The Phase 1A admission record is scoped separately.

## Micropool recommendation and remaining gates

**Modernize the small micropool service if its permissions can be clarified.**
Extract the headless TCP/RPC work from Electron; replace generated verifier code
with the same admitted native verifier used by the engine; update/pin its minimal
runtime dependencies; add bounded messages, exact integers, reliable per-job
state, structured errors, loopback defaults and explicit LAN access. The legacy
all-interface listen behavior must not carry over. The existing micropool already
avoids Redis, balances and wallet signing, making it much closer to the required
personal pool than cryptonote-swap-pool.

Reuse is conditional, not a reason to block the CPU correctness milestone. If
permissions cannot be established, implement the small protocol service
independently around the admitted verifier, using documented behavior and clean
fixtures; do not copy the blocked implementation. Do not modernize the old
Electron UI when the intended product has a separate wizard.

Open implementation gates: definitive licenses for micropool/generated verifier
and any selected Photon/GGM files; attributable known-good full-size proof and
RPC/dialect fixtures; live interoperability with selected current pools/nodes;
actual OS/driver/VRAM behavior; and distributable GPU dependencies. These block
specific later reuse, support claims or binary releases, not this foundation.

## Phase 1C implementation boundary

The reviewed Swap JSON-RPC wire behavior above now informs the independent
[client/offline mock implementation](STRATUM.md). This admits no micropool,
public-pool or reference-controller source. The added yyjson reader is separately
pinned and licensed in [third_party/README.md](../third_party/README.md). Simulation
jobs carry explicit reduced-only extensions; no live public-pool validation or
mainnet fixture acceptance is inferred from the offline lifecycle tests.

## Phase 2A preparation boundary (129746a)

CUDA host discovery/resource management is original project code using the
published NVIDIA Driver API; no Tromp/Swap miner GPU source, vendor header,
library, binary or kernel is incorporated. The default build and tests require no
SDK. Optional host compilation links the user-installed `CUDA::cuda_driver`
CMake target. This is a dependency choice, not clearance to redistribute NVIDIA
components or GPU binaries; the vendor toolchain/driver distribution question
above remains open. See [CUDA.md](CUDA.md) for API references and validation limits.
The Phase 0 CUDA-first direction is reused without repeating solver research.

## Phase 2A CUDA solver admission

The selected foundation is pinned Tromp Cuckaroo `mean.cu` (chained block
seeding, alternating leaf peeling and recovery) plus `graph.hpp` (incremental
cycle DFS), not GGM3. The implementation is a dense algorithm adaptation with
exact degrees/IDs, bounded allocations and independent CPU verification; it does
not copy optimized bucket/assembly kernels or import GPU binaries. The explicit
GPL-2.0-or-later alternative and contributor notices are recorded per adapted
file in [third_party/README.md](../third_party/README.md).

The relevant GGM3 `src/Cudacka/kernel.cu` was evaluated against those algorithms:
it uses Cuckarood rotation 25, directed/partition rules and 42 recovery slots,
where Swap requires rotation 21, its undirected Cuckaroo graph and 32 edges.
Its file-specific FAIR MINING mapping is still not cleared; none is imported.
Proven upstream algorithm structure does not validate this adaptation's GPU code.
Native CUDA compilation and reduced offline differential checks are the next gate;
the separate mainnet fixture gate remains open. See [CUDA.md](CUDA.md).

## Phase 2B.3 locality experiment

`src/cuda/kernels.cu` also implements original two-bit seen-once/seen-twice global
classification, inspired by the already admitted Tromp two-bit counting technique.
No bucket/shared-memory implementation or new upstream source is copied. Existing
GPL-2.0-or-later election and notices apply. The measured regression is opt-in
only; see [CUDA-LOCALITY.md](CUDA-LOCALITY.md).

Phase 2B.5 further adapts the admitted Tromp `mean.cu::Round` bucket-local shared
degree table and alternating leaf filter, retaining its GPL-2.0-or-later option
and notices. Histogram/prefix/ID layout and fail-closed bounds checks are original
project code; no padded/clamped upstream writes or additional dependency imported.
The per-file decision is in [third_party/README.md](../third_party/README.md).

Phase 2B.6 stores local endpoint bits beside original IDs in exact buckets, using
the same admitted Tromp high/low node partition and shared degree-table foundation.
The compact SoA layout, capacity checks and split diagnostics are project code;
no additional dependency/source import. GPL alternative and notices remain intact.

## Phase 2D architecture investigation

The earlier competitive/mean-solver research is retained, not requalified.
Re-inspected pinned Tromp `src/cuckaroo/mean.cu` (header Vadura/Tromp 2018–2020)
and the full root `LICENSE.txt` GPL-2.0-or-later alternative before adapting
its bucket-oriented trimming and compact shared degree state. Per-file scope
and GPL choice are in [dependency admission](../third_party/README.md#phase-2d-v2-feasibility-admission).
Original checked generation/rebucketing and hash-based deferred reconstruction
replace upstream's clamping, null endpoint sentinel and lossy compression.

GGM3 `src/Cudacka/kernel.cu` at the existing pinned revision was inspected
from source: shared 64-bit magazines batch endpoint writes, specialized shrinking
rounds use compact degree state, and source shards avoid large global degree
arrays. The file's FAIR MINING header versus root GPLv3 remains an unresolved
per-file admission issue. No GGM3 code is admitted or imported. Its rotation 25,
directed Cuckarood semantics and 42-edge recovery cannot replace Swap's rotation
21, undirected Cuckaroo29s and 32-edge proofs. No opaque binary was run.

[Architecture and measured feasibility receipt](CUDA-V2.md) records the selected
Tromp-derived endpoint pipeline, memory/bandwidth bounds and actual outcome.

## Phase 3B AMD OpenCL admission

The first AMD solver ports the already admitted Tromp-derived CUDA V2 bucket
architecture and CPU recovery to OpenCL C 1.2. Per-file notices, pinned foundation,
GPL-2.0-or-later election and adaptation scope are recorded in
[third_party/README.md](../third_party/README.md#phase-3b-amd-opencl-solver-admission).
No reference-miner controller, unclear NicolasFlamel1 file, opaque kernel or new
upstream dependency is imported. Runtime compilation uses the installed OpenCL
driver. Detection alone does not establish native support; the historical mainnet
fixture gate stays open.

Phase 3C.1 changes only original AMD host execution/profiling glue around the
existing admitted algorithm; no additional upstream source or dependency is
imported. The [batching receipt](AMD-OPENCL-BATCHING.md) separates event diagnostics
from matched performance measurements. Existing per-file grants/notices and the
historical mainnet fixture gate remain unchanged.

## Phase 3C.2 early trimming

Pinned Tromp mean.cu and the historical Grin OpenCL implementation were inspected
for bucket-local counting, scatter and specialized-round techniques. The latter's
embedded FAIR MINING header remains uncleared; no code imported. The retained
odd-stride allocation choice, diagnostic decomposition and independent fan-control
implementation are original project additions around the existing admitted
algorithm. Per-file scope is in [dependency admission](../third_party/README.md#phase-3c2-amd-early-trimming).
[Measured analysis and limitations](AMD-EARLY-TRIMMING.md) distinguish source/ISA
evidence from hardware-counter claims. No new dependency or opaque binary adopted.

## Phase 3C.3 non-trimming dispatch overhead

The retained change merges each existing eight-chunk generation/recovery work
window into one host dispatch. `src/opencl/kernels.cl` is unchanged from Phase
3C.2. API, CLI, test and comparison-harness additions are original project code;
no source, binary or dependency was imported and existing grants/notices remain.
[Profile, validation and matched measurements](AMD-HASH-BATCHING.md).

## Phase 3C.4 kernel-efficiency investigation

Workgroup sizing, packed sparse trimming, subgroup reduction and tiled endpoint
layouts were evaluated as original project experiments; none is retained. The
selected optimization changes host launch geometry to one bounded trim pass per
dispatch. `src/opencl/kernels.cl` remains byte-identical to accepted `7f1aaea`.
No new source, opaque binary or dependency is imported; existing per-file grants
and notices remain. [Measured evidence and limits](AMD-KERNEL-EFFICIENCY.md).

## Phase 3C.5 pipeline utilization

The retained change queues two bounded status checkpoints using original host
orchestration and OpenCL buffer-copy/read APIs. Sixteen bytes of otherwise idle
endpoint/tail storage hold status snapshots; no new device allocation or upstream
implementation is imported. `src/opencl/kernels.cl` stays unchanged from accepted
`6beffb1`. Existing per-file grants and notices remain. The event-driven prototype
and retained staging choice are recorded in [pipeline evidence](AMD-PIPELINE.md).

## Phase 3D.1 power-of-two shard addressing

Original shift/mask helpers strength-reduce endpoint shard division/remainder in
`src/opencl/kernels.cl`, retaining its admitted derivative notices and license.
No upstream files, dependencies or opaque binaries were imported. Host option,
CLI, tests and benchmark harness changes are original project work under their
existing notices. Per-file decisions are in
[third_party/README.md](../third_party/README.md#phase-3d1-amd-shard-indexing);
[measurements](AMD-SHARD-INDEXING.md) retain all three matched outcomes and the
first-trim diagnostic regression. Official Swap verifier source is unchanged.

## Phase 3E.2 deferred proof-edge recovery

The new path applies the already admitted Tromp `mean.cu` idea of recovering IDs
only for the proof edges after topology search. It uses the admitted project CPU
graph construction/incremental DFS and existing OpenCL hash/probe kernels; no new
upstream file, binary, dependency or license election is introduced.
`src/opencl/kernels.cl` remains unchanged from accepted Phase 3D.1. The
`--deferred-recovery` option is opt-in; eager recovery remains the default control.
Ambiguous or incomplete target-ID mappings fall back to the eager path. Measured
behavior, validation and safety limits are recorded in
[AMD deferred recovery](AMD-DEFERRED-RECOVERY.md) and the sanitized benchmark
summary. The historical mainnet fixture gate remains open.

## Phase 3E.3 split-plane compact records

The compact layout is original project code derived from the already admitted
Tromp/Swap endpoint/append structure: it adds 16-bit local and 32-bit opposite
planes around the existing bucket index and shared trim/recovery semantics. No
new upstream source, binary or dependency is imported. `src/opencl/kernels.cl`
retains its admitted derivative notices and GPL-2.0-or-later alternative; host,
CLI, test and harness changes are original GPL-3.0-or-later project work. The
memory-saving path is opt-in and exact but slower than the accepted control, as
recorded in [AMD compact edges](AMD-COMPACT-EDGES.md) and the sanitized receipt.
The historical mainnet fixture gate remains open.
