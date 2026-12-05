# Phase 2H.4 CUDA early graph research

The native prototype eliminated the initial U-bucket materialization and matched
all **339,360,477** first-pass endpoint records on the full-size synthetic
nonce-41 graph, including multiplicities. It reduced sampled stage VRAM from
**7,876 to 5,316 MiB** and increased median generation-plus-first-trim time from
**159.784 to 258.503 ms**. The result stays a standalone experiment. The packed
workspace also has a narrower bucket bound that can reject an otherwise
admissible graph. [Measurement receipt](../benchmarks/phase2h4-cuda-early-graph.json)

## Scope and baseline

The accepted Phase 2H.3 pipeline at `de1cd4f` recorded **3.531 steady** and
**3.319 batch graphs/s**, with a 283.22 ms steady graph, 159.09 ms trimming and
19.40 ms GPU recovery. The first eight side passes took 116.728 ms in the
existing nonce-41 curve, roughly 73% of the accepted trim time across those two
receipts. A 10% steady improvement at unchanged downstream cost requires
saving **25.75 ms per graph**. The ceiling from removing all eight passes for
free while holding other stages fixed is 6.01 steady graphs/s. These are stage
budget calculations. [Pipeline receipt](CUDA-PIPELINED-TAIL.md),
[Eight-pass curve](CUDA-V2-REG-TRIM.md)

The analysis uses `N = 2^29` edges and `N` labels on each side. The full-size
plan uses 32,768 buckets with 18,431 and 12,287 eight-byte slots per row. Its
default budgeted device payload is 8,060,141,576 bytes, or 7.51 GiB. The
independent-uniform endpoint model uses `q[0]=1`,
`q[k+1]=1-exp(-q[k])` and `M[k]=N*q[k-1]*q[k]` for the expected live count
after side pass `k`. It estimates 1.297 billion edge visits over the first
eight passes and 21.27 million records at the pass-eight boundary. The input
distribution informs the cost estimates and does not set any capacity or
correctness guarantee. [CUDA V2 layout](CUDA-V2.md)

## Ranked architectures

### 1. First-incidence witness during SipBlock generation

Give each U label one 32-bit word. A new edge tries `CAS(0, v+2)` and returns
without emission on success. An arrival that observes a witness exchanges it
for the permanent value `1`. Only the exchange that returns a witness emits
that earlier edge. Every arrival past the first emits its own edge directly
into the V buckets. Thus a degree-one row emits nothing, and a degree-two or
higher row emits one record per occurrence. The witness stores an exact
endpoint, with room for both sentinel values at 29 bits. Equal endpoint pairs
from distinct nonces are distinct occurrences. Ordered stream completion
publishes all records before the consumer reads them. The algorithm needs a
single traversal of the nonce domain using the accepted generator's chained
SipBlock computation. It eliminates initial edge bucketing and a standalone
first trim.

At full size the witness array uses 2 GiB and the V destination nearly 3 GiB.
The witness allocation can then host 8,191 U slots per row with an odd stride.
The measured stage payload is 5,368,709,128 bytes. With the accepted hash and
survivor buffers added, the projected device payload is 5,376,049,160 bytes,
2.50 GiB below the accepted plan. Retained writes fit about 63.2% of edges in
the independent-uniform model. Every reservation is checked against its row's
capacity. For a counterexample to equal workspace coverage, put one 32-cycle
and 4,081 pairs of parallel edges in one U row. Spread their V labels
across V rows and fill the remaining edge domain with singleton U labels.
That U row can contain 8,194 retained records after pass two, within the
accepted row bound and beyond the witness allocation's 8,191. This is a
multigraph capacity counterexample independent of whether a synthetic seed
produces it. Preserving the accepted domain would require extra storage or a
same-job fallback with the accepted checks and memory budget.

The matched control spends about 56.8 ms in its first trim and 103.0 ms in
generation. A fused stage would need to finish within **134.04 ms** for a 10%
whole-graph gain. Keeping the measured generation time and making the first
trim free yields a conditional ceiling of 4.42 steady graphs/s. The new stage
issues `N` random CAS operations into a 2 GiB table. Under Poisson(1), at least
`(1-2/e)N = 142M` exchanges change a witness to the multi-edge state, with
additional exchanges possible after simultaneous observations. If each CAS
requests a separate 32-byte sector, the CAS stream alone requests 17.18 GB
of sectors before accounting for cache reuse, writeback or returned values.
That is an address-traffic model. The probe measures elapsed time rather than
attributing the slowdown to a particular hardware counter. [CUDA memory
coalescing guidance](https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/index.html#coalesced-access-to-global-memory)

### 2. Nonce-ordered edge arena with in-place live masks

Generate each `{u,v}` once into its original nonce slot. Treat the active graph
as a masked bipartite incidence matrix with one column per original edge.
Apply the equivalent of a saturated `B_side * live`, using two bit planes for
the states zero, one and at least two. At a kernel boundary, compute which
active columns touch a repeated endpoint and intersect the result into the
live bitmap. The edge columns retain multiplicity and original IDs. Warp-word
updates give each bitmap word one writer or use an atomic mask update, and
classification uses a complete pre-filter snapshot. Tile activity summaries
can skip empty regions. Eight passes retain the accepted side order and the
same exact endpoints. A one-time compact handoff can then feed the accepted
V2 late passes. Keeping the mask through the tail instead also permits direct
ID recovery from the original slots. This uses the structural mask and
input-sparsity ideas from GraphBLAS and frontier traversal. [GraphBLAST](https://arxiv.org/abs/1908.01407),
[Implementing Push-Pull in GraphBLAS](https://escholarship.org/uc/item/021076bn),
[Gunrock](https://arxiv.org/abs/1701.01170)

The arena, live bitmap and two reusable degree planes total **4.1875 GiB**.
A handoff buffer sized like V2 buffer B raises that to **7.1873 GiB** before
metadata and needs a checked bound for U rows. A buffer sized like V2 buffer A
would preserve the existing even-pass row capacity and take the peak over
8 GiB before the masked arena could be released. Even with ideal active-only
reads, two reads per active edge over the
first eight passes request 20.76 GB of endpoint payload. With independent
live slots and four records per aligned 32-byte sector, the read-sector model
is 37.56 GB. At the nominal 912 GB/s these two endpoints of the model take
22.76 and 41.18 ms respectively. Within the unchanged-rest stage model that
corresponds to ceilings of **5.28 and 4.82 steady graphs/s**, before bitmap
traffic and random classification. Global classification alone must handle
at least **14.26 billion marks/s** to stay within the 90.98 ms eight-pass
budget for a 10% gain. Cache residency, hot words and sparsity after pass one
make the sector model conditional. This design trades all intermediate
rebuckets for large global degree updates and scans of increasingly sparse
tiles. [RTX 3080 12 GB reference specifications](https://www.nvidia.com/en-us/geforce/graphics-cards/30-series/rtx-3080-3080ti/),
[912 GB/s board specification](https://www.gainward.com/main/product/vga/pro/p01152/p01152_datasheet_74261dbfcc6d72b9.pdf)

### 3. Exact degree-and-XOR leaf frontiers

Accumulate an exact degree and XOR of incident original edge IDs at each
vertex during generation. For degree one, the XOR is the exact original ID.
Regenerate that edge's endpoints, claim its removal once, decrement both
degrees and XOR it out of both vertices. Publish the degree and XOR together
so a concurrent reader cannot pair a new degree with a stale ID. Vertex queues
or bitmaps require stale-entry checks, and a claim bit arbitrates the case in
which both endpoints name the same edge. ID zero is valid. A pair of parallel
edges at a vertex has degree two even when another aggregate happens to
cancel, so only exact degree one triggers deletion. Frontiers in alternating
side order can reproduce the eight-pass live edge set. Asynchronous peeling to
convergence instead preserves every cycle but can leave a different survivor
set than the finite pass budget. Live edges can then be enumerated from their
ID bitmap, with a scan of bits and reconstruction of only the survivors.
This borrows count-and-XOR peeling from IBLTs and monotonic degree frontiers
from parallel k-core work. Vertex labels index exact cells here, so there is
no acceptance probability or probabilistic decoding. [Invertible Bloom
Lookup Tables](https://arxiv.org/abs/1101.2245), [Parallel k-Core Decomposition](https://arxiv.org/abs/2502.08042)

Counting up to `N` needs 30 degree bits and an ID needs 29 bits, so one
combined atomic word costs eight bytes. Two dense vertex states alone use
**8 GiB**. An edge-claim bitmap and two frontier bitmaps across `2N` vertices
raise the floor to **8.3125 GiB** before working storage. The model predicts
515.6 million deletions through pass eight, or about **2.105 billion** total
endpoint insertions and decrements. At one 32-byte sector per update, this
is ~67.4 GB or 73.9 ms of nominal transfer time at peak bandwidth, before
cache effects, retries or regeneration. With the rest of the graph held
fixed and all eight passes plus full-domain recovery removed for free, the
conditional whole-graph ceiling is **6.80 steady graphs/s**. Charging the
73.9 ms term separately against that zero-cost ceiling gives 4.53, still
excluding frontier and reconstruction work.

The current SipBlock construction also gives a concrete indexing limitation.
One randomly selected ID requires following the chained state to the end of
its aligned 64-edge block for the XOR correction. Computing a single
endpoint pair via two independent SipHash calls gives the wrong graph.
Per-edge regeneration for the modeled deletions would need about 33 billion
state advances. Grouping requests by block within each frontier can reuse the
chain but adds scheduling and repeated work across frontiers. The dense
version exceeds the V2 budget even before that tradeoff. [Chained generation](../include/tst/detail/cuda_algorithm.hpp)

## Independent challenge and native screen

Two Vega workers independently challenged the selected concept's concurrency,
hot-vertex behavior and workspace capacity. The duplicate-emission concern
reduces to testing the value returned by the exchange, rather than a possibly
stale CAS result. An exhaustive single-row interleaving check for one through
six labeled arrivals covered 194,085 paths. The native harness also exercised
1,024 identical occurrences across four blocks, a singleton, a nonparallel
pair and forced destination overflow. The contention and heavy-bucket concerns
remain even though the emission invariant held. The workspace and traffic
figures above were calculated directly from the allocations and sector size.

The matched screen used the existing stage kernels as control and the standalone
[probe](../tools/cuda_first_incidence_probe.cu) as trial. The comparison used
synthetic seed 0, nonce 41, 29 edge bits, an RTX 3080 12 GB (SM 8.6), Windows,
driver 621.01 and CUDA 13.5/MSVC Release. After warming both modes, it alternated
control/trial, trial/control, control/trial. CUDA events included resets,
generation with the accepted 1 Mi-edge launch chunks and 32-launch sync bound,
and the complete first trim. Host copies and sorting used for the exact
comparison ran outside the timed samples. An isolated trial used the lower
allocation for both stages. Each run started on an idle GPU. A watchdog and
an 80°C stop guarded the runs with about 200 ms sensor polling. Atlas remained
internet-offline.

| Pair | Control generation and first trim (ms) | Trial fused stage (ms) |
| --- | ---: | ---: |
| 1 | 159.784 | 258.503 |
| 2 | 159.720 | 258.008 |
| 3 | 160.214 | 258.598 |

The trial lost **98.4 ms** at the median paired difference. The isolated trial
repeated at 258.161–258.536 ms. It used 5,316 MiB sampled against 7,876 MiB for
the matched run containing the control. Both returned to 0 MiB. The maximum
observed temperature was 34.53°C during the matched screen. The 16-bit
fixture and forced-overflow cases passed Compute Sanitizer memcheck with zero
errors. For the full-size graph the per-bucket sorted first-pass multisets
matched exactly, including all repeated keys. Both arms produced 159,006,607
second-pass records with matching bucket counts, and the largest bucket used
5,211 slots. The probe ends after pass two. Phase 2H.3 remains the source for
full-solver proof, official-verifier, cancellation and job-identity acceptance.
The historical mainnet fixture gate remains open.

## Recovery audit at the accepted source revision

- V2 bucket records carry only endpoints. `V2Executor::compact` clears the
  table for any final population within capacity, including zero.
  `V2Executor::counter` builds the survivor endpoint hash and launches
  `tst_v2_recover` with `begin=0, count=p_.edges`. It regenerates all
  536,870,912 edges at full size. Pipelining changes the CPU phase after
  this step. [Executor](../src/cuda/v2_executor.cpp), [Kernels](../src/cuda/v2_kernels.cuh),
  [Tail handoff](../src/cuda/solver.cpp)
- An empty tail needs zero reconstruction. A checked empty fast path could
  skip the hash and full-domain launch and still return the usual zero count
  to the job-owned tail. The historical 19.40 ms GPU recovery number includes
  the existing kernel and host machinery, so it is an upper bound on the
  potential specific saving. An oversized tail already skips extraction.
- A nonempty tail needs exact original IDs while endpoint-only records remain
  in use. Hashing the compact endpoints alone does not recover IDs and a
  repeated pair can correspond to multiple original IDs. Adding a 32-bit ID
  to every current bucket record would add about 3.75 GiB of device payload.
  Even exploiting a bucket's implicit 15 high endpoint bits, the ordinary
  fixed-width fields for both endpoints and ID require 72 bits. An
  ID-preserving representation such as concept 2 can avoid the full sweep.

The experiment was kept outside the solver entry points. Exact early-stage
parity and the memory result justify retaining the research probe. The measured
throughput loss and the capacity counterexample rule out adoption of this
specific layout in the accepted solver.
