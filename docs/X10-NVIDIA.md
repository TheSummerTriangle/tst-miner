# X10.1 NVIDIA competitive architecture

The fastest source-built complete comparator measured on the RTX 3080 was
JustAResearcher's TARI.Miner at **6.576 graphs/s**. The extended fork measured
**6.461 graphs/s**. Both used the same 42-edge Tari job, 50 trim passes and
one solver slot. They returned the same two proofs in each 96-graph batch.
The published **13.791 graphs/s** came from a 16 GiB RTX 4080, two slots and an
SM 8.9 build with the C32 SeedA schedule. The RTX 3080 results are for Tari
Cuckaroo29. TST's accepted **3.531 steady / 3.319 batch graphs/s** run used 128
passes, a 32-edge Swap proof and different graph keys. The 10+ target remains
unmet on the RTX 3080. The historical 15–15.5 G/s Swap reports lack raw graph
counters, proof yield and a reproducible measurement boundary.
[Earlier competitive baseline](COMPETITIVE-BASELINE.md) ·
[Accepted TST run](CUDA-PIPELINED-TAIL.md) ·
[Published RTX 4080 results](https://github.com/ket4min-susan/TARI.Miner/blob/5c46f20dcc85ecd60a3e4187773373504f3e2ed3/docs/sm89_results_2026-10-06.md)

## RTX 3080 measurement

Windows, RTX 3080 12 GiB, driver 621.01, CUDA 13.5.37, MSVC Build Tools 18.12.1.
Both revisions were built first from their unmodified sources using
`build_solver.bat sm_86 release`. The extended flags file is empty for SM 8.6.
Both builds use `XBITS=7`, `IDXSHIFT=9`, `SEEDA_REHASH=1`,
`GRAPH_UNION_SKIP=1`, `RECOVERY_SMALL_OUTPUT=1`, register cap 96, `-flcm=cg`,
and per-thread default streams. Only standalone solvers ran. Atlas stayed
internet-offline and clocks, power and fan settings remained at their existing
values. See the [pins and license record](UPSTREAM.md#x101-standalone-nvidia-solver-source).

Each build warmed up for 24 graphs starting at nonce 2000. The three
alternating pairs reused synthetic Tari mining hash bytes `00..1f` and
nonces 0–95, with no pool. The solver's timed wall window starts after
workspace initialization and includes graph generation, trimming, host cycle
search, any GPU recovery, host proof checks and recall output. The reported
rates use that window. The supervisor used a 45 s process deadline and an
80 °C sensor stop with a 200 ms sleep between queries. The six release
batches peaked at 48.69 °C and 5,862 MiB, with memory returning to 0 MiB.
This campaign reports no energy comparison.

| Batch graphs/s | Pair 1 | Pair 2 | Pair 3 | Median |
| --- | ---: | ---: | ---: | ---: |
| Extended | 6.494 | 6.461 | 6.337 | 6.461 |
| Parent | 6.610 | 6.470 | 6.576 | 6.576 |

The parent leads by 1.8% across these medians. This is a small difference
between closely related versions with the same SM 8.6 fast path. The larger
architectural difference is against the accepted TST pipeline. The explicit
`--pipeline 2` test fell back to one slot after the free-VRAM check and ran
6.433 graphs/s. An explicit one-slot control ran 6.418 graphs/s. One workspace
contains a 5,939,134,464-byte overlapping edge arena plus counters and small
allocations. The two-arena payload alone is 11.0625 GiB. The fallback measures
the upstream free-memory policy under WDDM, so it does not establish that two
slots are impossible under every allocator and driver arrangement.

A separate extended reference profile ran 4.038 graphs/s and returned the same
two verified proofs. The median release batch's host search averaged roughly
46 ms per graph, compared with 137 ms in the reference batch. The reference
changes several switches together. Its slower host solver is consistent with
the absence of union-find pruning, but this run does not isolate the individual
flag effects. The GPU geometry, 50 passes, fixed capacities and graph keys are
shared. Both profiles recovered candidates at nonces 32 and 48. The explicit
two-slot request differed by ten edges in the reported max and p99 tail counts
despite running with one slot. Proof sets still matched. Tail count differences
warrant a survivor-multiset check and do not identify the source of the difference.

## What makes the CUDA pipeline faster

- **Generation.** Every logical edge index is covered once across fixed
  64-index SipBlocks. SeedA rehashes each block after finding its last
  word to avoid storing a 64-word local array. It stages emitted endpoint
  pairs by the high bits of U and partitions staging across a producer
  group column. SeedB redistributes the other seven bucket bits within
  a row. Shared batches flush as 32-byte writes into 4,096 buckets.
  The checkpoint schedule saves the state partway through a block and
  keeps the early hashes in registers. C32 reduces the rehash schedule
  from 127 to 95 hash steps per block. The published Ada gain was 1.28%,
  and the SM 8.6 runs use rehash throughout. The architecture already
  achieves most of the published rate before that schedule change.
- **Trim and memory.** Each bucket has a 17-bit local endpoint domain.
  Two shared bitmaps track seen-once and seen-at-least-twice. Count and
  rebucket happen in one kernel and use a group reservation for matching
  warp destinations on the early rounds. The second seed pass walks
  four disjoint slices in overlap-safe order. Round 0 executes two halves in
  reverse order while output occupies the vacated upper region, so the first
  arenas need `A + B/2` rather than separate full A and B allocations.
  Further passes alternate shorter prefixes of the arena. This avoids
  global extra histogram/prefix/scatter steps and stores no edge IDs
  alongside the endpoint pairs.
- **Early CPU handoff and deferred recovery.** At pass 50 the extended solver
  handed roughly 775,000 pairs to pinned host memory. The host compresses U
  and V independently using a sparse-reset hash table. The release graph
  uses union-find to skip cycle DFS when a new edge connects different
  components. Only candidate cycles trigger a whole-domain GPU walk to
  recover edge indices. It reads back just the proof slots and the host
  checks the cycle and Tari difficulty. Atlas release batches spent about
  20 ms per graph with a candidate on recovery.
- **Slots.** Each slot owns the full trimmer, device arena and pinned host
  buffer. A persistent host thread submits one slot on its per-thread
  CUDA stream. The main thread owns cycle search and serializes recovery,
  including writes to the shared CUDA constant recovery array. With two
  slots a different graph's trim can overlap main-thread work. These slots
  share the CUDA primary context and duplicate the allocation.

Separate stage timing with `-DTRIM_STAGE_TIMING=1`, 32 graphs at one slot,
discarding 10 warm graphs, gave these mean GPU event times. These events
synchronize between stages, so use the release measurements for throughput.

| SeedA | SeedB | R0 | R1 | R2 | R3 | Late | Tail | Subtotal |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 19.332 ms | 17.373 ms | 31.944 ms | 10.347 ms | 5.153 ms | 3.448 ms | 19.003 ms | 0.366 ms | 106.965 ms |

Generation is the largest measured difference against the roughly 103 ms TST
generation stage. The related A/B layout, fused local filters and earlier host
handoff explain where to look for the trim difference. Pass 50 to pass 128,
different graph keys and different cycle search boundaries confound individual
attribution. At the isolated 106.965 ms GPU subtotal, a single serialized GPU
stream would already exceed a 100 ms end-to-end budget before host search.
The published RTX 4080 timing and multi-slot rate establish a stronger
throughput result on that hardware. They provide no RTX 3080 forecast.
[TST early-stage timing](CUDA-EARLY-GRAPH.md)

## Other complete implementations

| Source | What transfers |
| --- | --- |
| JustAResearcher TARI.Miner | Best measured full comparator in this campaign. The same overlapping two-stage seed and bucket-local solver are available at a simpler pin. The extended fork supplies superior stage and recall instrumentation and is the adaptation base. |
| MoneroOcean mo-miner | Complete SYCL CUDA-capable C29 stack, derived in part from the Swap reference/OpenCL family. It pairs/coalesces writes on eligible CUDA devices, alternates local two-bit counters and copies a bounded tail to a host finder before deferred recovery. Its portable CUDA default is 80 trim **pairs** with a much smaller host cap in the non-Intel build. Its documented bucket/handoff truncation already admits missed proofs. The published README example uses an Intel B580. Local CUDA nvcc cannot build the SYCL stack. |
| SwapReferenceMiner | Native CUDA two-stage producer, fixed buckets, asynchronous trim/tail copy, CPU finder and GPU recovery. Retain its 32-edge and recovery handoff as evidence. The controller loads generated PTX and includes the excluded legacy paths. Fresh source rebuild would require a standalone host driver and explicit provenance resolution for its specific GGM kernels. |
| tromp/cuckoo | Complete native Cuckaroo CUDA ancestry, including the overlapping arena, divided Round 0, graph compressor and CPU cycle search. Its native target defaults to old SM 3.5 and a 42-edge proof. The TARI pair measures the portable updated lineage on the actual GPU. |

See the [source admission record](UPSTREAM.md#x101-standalone-nvidia-solver-source)
for commit IDs and file-level boundaries. Vega and Altair reviewed the benchmark
comparison and capacity failure modes independently from public code summaries.
Source and measurements above take precedence over their suggested inferences.

## Swap semantics, edge loss, and recall

Tari derives key words with BLAKE2b-256 of `nonce_be64 || mining_hash[32]`.
Swap derives them from `pre_pow || nonce_be32` and reads four little-endian
words. Preserve the versioned Swap blob and its allocated nonce8. For equal keys,
the CUDA device path uses the same chained 64-step SipHash-2-4, final-word XOR
except for the last output, rotation 21 and low/high 32-bit endpoint extraction
masked to 29 bits. Neither algorithm reduces or repartitions the 29-bit edge
index domain. The different key schedule gives different graphs from the jobs.
Swap requires one full cycle of 32 strictly increasing distinct indices,
116-byte proof hash input and the official target arithmetic. The adapter
links TST's existing verifier for that interface and independently cross-checks
returned proofs against the pinned official Swap CPU code. It emits text locally.

The original CUDA source has several different loss mechanisms:

| Path | Failure mode and required gate |
| --- | --- |
| SeedA/SeedB shared staging | Threads clamp to the last staging slot. A skewed batch can cause two edges to overwrite each other even when the global bucket fits. The assertions use workgroup size divided by number of buckets, which bounds an average rather than occupancy in a particular row. Count exceeding reservations and reject the graph or take an exact fallback. |
| Global seed and trim buckets | Bulk reservations clamp to the last vector region. Round rebuckets clamp to the last record. Those writes can overwrite live edges, and reading `min(counter, capacity)` hides the excess. Capture per-pass reservation overflow and compare endpoint **multisets**, keeping multiplicity. |
| Zero sentinels | Seed padding consumes the representable `(0,0)` endpoint pair. Recovery initializes to edge index zero and only publishes a local result greater than zero. A genuine zero and missing recovery can therefore be conflated, or a zero can be overwritten by an unrelated match. Use out-of-range sentinels and explicitly check unresolved IDs. |
| Final tail and compressor | Original tail uses raw source counts and host handoff caps at `MAXEDGES`. The compressor aliases a new node to dense ID zero when full. `OOPS` and `NODE OVERFLOW` only count those specific host limits. Rejected graphs need distinct accounting. |
| Proof cap and duplicate endpoint pairs | The CPU graph keeps up to four candidates. Endpoint-only recovery cannot distinguish parallel edges unless it preserves or enumerates matching IDs. A valid returned proof proves soundness for that proof. It gives no bound on missed cycles or alternative edge-ID proofs. |

Upstream's 4,200-graph 110-proof recall and this campaign's release/reference
agreement compare solvers with the same bucket geometry and capacities. Exact
recall requires independent differential checks at generation, after the first
rounds, and at host handoff, forced overflow and sentinel cases, and comparison
of all candidate proofs against the exact solver on identical Swap jobs.

## Standalone Swap experiment

The experimental driver builds separately from TST. It runs only the fixed
seed-0 synthetic job, one CUDA slot, and at most 128 nonce attempts per
invocation. It uses TST's key derivation and proof verifier and preserves the
upstream 50-pass handoff and deferred recovery. The small patch keeps the
eight-edge flush threshold but grows each shared staging row from 16 to 32
slots. It uses an out-of-range padding pair and a separate out-of-range recovery
sentinel. Recovery selects the lowest matching original index deterministically.
A sticky device word reports staging, bucket and tail overflow. The driver
fails the run at the first fault or host capacity limit. It retains a bounded
workspace and does not adopt TARI's clamped graph as a completed result.

The original 16-slot guarded trial rejected the retained Swap nonce-41 fixture
with mask 5, flagging shared overflow in both seed stages. At 32 slots the
solver found the exact retained 32-edge proof. The attempt at nonces 0–95
then rejected nonce 75 with mask 2, a SeedA global bucket overflow. This
separates the shared staging loss from the fixed global reservation problem.
A separate rerun of the completed prefix (0–74) measured **5.708 graphs/s**
with three proofs at nonces 41, 43 and 52. All three passed the pinned
official Swap verifier. The accepted TST binary completed all 96 graphs at
**3.512 steady / 3.413 batch graphs/s** and found the same three proofs.
The 50-pass adapter and the 128-pass control have different tail sizes and
timing boundaries. The prefix excludes the known failure in the wider sample,
so its rate does not establish throughput across all 96 graphs.
The standalone adaptation is a candidate-generating research foundation.
Duplicate endpoint pairs, exact survivor parity and a bounded retry/fallback
are still open before production consideration. The historical mainnet fixture
gate remains open.

### Reproduce

Use an existing CUDA/MSVC build environment. Check out both exact pins from
the [source record](UPSTREAM.md#x101-standalone-nvidia-solver-source).
The native builds and explicit slot screen use unmodified source:

```bat
build_solver.bat sm_86 release
bin\tari_c29_solver_sm_86.exe --count 96 --nonce 0 --recall-jsonl release.jsonl
bin\tari_c29_solver_sm_86.exe --count 96 --nonce 0 --pipeline 2 --recall-jsonl slot2.jsonl
build_solver.bat sm_86 reference
bin\validation\tari_c29_solver_sm_86_reference.exe --count 96 --nonce 0 --pipeline 1 --recall-jsonl reference.jsonl
```

The following commands reproduce X10.1 at TST commit `de4348e`. For the
current experimental solver and same-job V2 fallback, see [X10.2](X10-EXACT.md).
Use a separate extended checkout for the X10.1 adapter and set `TARI_SOURCE`
to that checkout.

```bat
git -C "%TARI_SOURCE%" apply "%CD%\research\x10\x10-guards.patch"
call research\x10\build_sm86.cmd "%TARI_SOURCE%"
"%TARI_SOURCE%\bin\tst_x10_swap.exe" 41 1
```

Execute the finite workloads in a supervised session with the stated sensor
and time bounds. Keep the original license and third-party notices alongside
the pinned source. The [result receipt](../benchmarks/x10-nvidia.json) records
this campaign without private host details.
