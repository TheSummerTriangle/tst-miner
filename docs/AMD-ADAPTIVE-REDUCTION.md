# AMD adaptive reduction — Phase 3F.1

Base `cdcc2d3` (Phase 3E.4 checkpoint), branch
`phase3f/opencl-adaptive-reduction`. This phase asked whether exact graph
reduction or cycle search can replace part of the 128-pass trimming pipeline
with a substantial complete-graph speedup or memory saving. It is a research
phase: **no kernel, solver, capacity or default changed**. The accepted
deferred-recovery control is unchanged and the historical mainnet fixture gate
remains **OPEN**.

## Question

Trimming is half of a complete graph (0.409 s of 0.809 s mean) but the last 120
of 128 passes move only ~14% of the edge touches. Can an exact graph-reduction
or cycle-search change recover a meaningful fraction of that time without
moving work to a slower engine or risking the 32-cycle proof?

The answer is bounded but positive: the late passes are **fixed-overhead bound**,
and a locality-preserving active-tail reducer is the only architecture with a
credible double-digit ceiling. Two tempting alternatives — host-CPU completion
and a naïve random-gather CSR worklist — are falsified by measurement. Early
trim-stop plus GPU cycle search is not a primary lever.

## Fixed baseline

Accepted control: `--batched --early-trim --hash-batch --kernel-efficiency
--pipeline --shard-indexing --deferred-recovery`, ~1.1745 graphs/s in Phase 3E.2.
The plan is 2^29 edges, 14 bucket-node bits, 32,768 buckets, four shards,
17,407 first-plane capacity with early trim and 3·2^29/4 second-plane capacity.
Static device payload is 7,791,722,504 B (7.257 GiB); sampled peak VRAM was
7,891,910,656 B.

## Measured survivor depth and traffic

From the nonce-41 per-pass profile (`/tmp/opencode/profile_control.out`) and the
Phase 3C.3/3C.4 receipts. Pass *d* counts the surviving edges after the first
*d*+1 alternating peel passes.

| After pass | Survivors | % of 2^29 | 8 B/edge | Trim device (cumulative) |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 339,360,477 | 63.2% | 2.528 GiB | 0.127 s |
| 4 | 44,934,738 | 8.4% | 0.335 GiB | ~0.217 s (p0–3) |
| 8 | 17,660,159 | 3.3% | 0.132 GiB | 0.248 s (p0–7) |
| 16 | 5,798,021 | 1.1% | 0.043 GiB | 0.290 s |
| 32 | 1,710,809 | 0.32% | 0.013 GiB | 0.332 s |
| 64 | 474,367 | 0.09% | 0.0035 GiB | 0.364 s |
| 127 | 132,054 | 0.025% | 0.0010 GiB | 0.409 s |

Trim device time by depth (nonce 41): passes 0–7 **0.248097 s (60.7%)**;
8–15 0.041729 s; 16–31 0.042506 s; 32–63 0.031602 s; 64–127 0.044794 s; total
**0.408728 s**. Passes 8–127 are **0.161 s (39.3% of trim, 19.9% of a complete
graph)** yet touch only ~0.206 G of the 1.503 G edge visits (2.80×E total).

At ~0.7 ms/pass the sparse tail is overhead-bound: 64 empty or near-empty
launches of 32,768 workgroups cost 0.0448 s while the live set falls from 0.47 M
to 0.13 M edges. Removing that fixed cost is worth roughly **0.08 s**; the
remaining ~0.077 s tracks real edges.

Stage medians (nonce 41): generation 0.2809 s, trimming 0.4283 s, recovery
0.148 s, CPU recovery 0.082 s, elapsed 0.939 s. Solution-free means: generation
0.274 s, trimming 0.422 s, recovery 0.0074 s, complete graph 0.809 s. A
standalone one-dispatch generation probe measured 0.177 s versus the shipped
0.264 s device generation, pointing at ~0.09 s of dispatch/occupancy/plan
overhead worth a separate look.

## Falsified hypotheses

These are recorded so the next phase does not repeat them.

1. **Atomic or hierarchically staged generation** — Phase 3E.4. Atomic
   reservation is 0.00536 s (3.03% of generation, 0.66% of a complete graph); one
   extra full hash stage is 0.08805 s, 16.4× the atomic budget. No-go.
2. **Host-CPU completion of early-trimmed survivors** — standalone 2-core probe
   (`benchmarks/phase3f1-adaptive-reduction-probes.json`): 3.3–4.1 M edges/s peel
   and 3.6–4.6 M edges/s CSR build on the GPU host CPU. The 17.7 M-edge pass-8
   tail would cost ~5–6 s peel plus ~4–5 s build, versus 0.161 s to finish on
   the GPU. Falsified by ~2 orders of magnitude.
3. **Naïve random-gather CSR/worklist as a bandwidth win** — probe: sequential
   8-byte read 290.4 GB/s, random 8-byte gather **21.8 GB/s** (1 GiB array,
   67.1 M gathers, median of five). Pointer-chasing is ~13× slower than
   sequential and ~2.5× slower than the bucket pass's effective throughput, so a
   worklist must stay bucket-local to pay off.
4. **Global 2-bit degree map fused into generation** — analytical. 2^29 random
   read-modify-writes over a 128 MiB bitmap each touch a 64 B line: ~34 GB of
   traffic at random-access rates, replacing only the ~8.6 GB first-plane
   write+read it would remove. The current per-bucket atomic counters fit in L2
   (128 KiB) precisely because they are bucket-local. Rejected without a probe.
5. **Early trim-stop plus GPU cycle search as the main lever** — marginal
   analysis. Trimming is a conservative 2-core peel: every cycle survives, so
   stopping early does **not** lose solutions. But recovery is already deferred
   and cheap on the majority of graphs (0.0074 s mean; only 3 of 32 nonces bear
   solutions), and a larger tail raises cycle-search cost on *every* graph far
   faster than the last 64 passes (0.045 s) can be saved.

## Ranked architectures

### A. Adaptive dense→sparse with a bucket-local active-tail reducer (rank 1)

Keep the proven bucketed passes through a measured crossover, then stop
re-bucketing the whole edge array. At the crossover (candidate: after pass 8,
17.7 M edges / 132 MiB) compact the live edges once, free the large ping-pong
buffer, and finish the 2-core peel with a persistent-grid kernel that iterates
only over **non-empty buckets** held in a compact active list. Because each
bucket's edges stay contiguous, accesses remain bucket-local; the probe says a
random CSR would not.

- Targets the 0.161 s overhead-bound tail and the 0.7 ms/pass fixed cost.
- Projected time saved per complete graph: 0.10–0.12 s (~12–15% of a complete graph) if 60–75% of the tail is
  recovered, before spending on the gather/compaction.
- Crossover table: after pass 4 the tail is 45 M (343 MiB) and 0.191 s remain;
  after pass 8, 17.7 M (132 MiB) and 0.161 s; after pass 16, 5.8 M (43 MiB) and
  0.119 s. Earlier crossovers save more trim but pay more gather/worklist work.
- Memory: the *active* set after crossover falls to 132–343 MiB, and one
  ping-pong buffer can be freed. This does **not** lower the pass-0 peak, which
  is dominated by holding both 8-byte planes during generation and pass 0.
- Biggest risk: exactness and ordering across the hand-off (rebucketing, node
  compression, survivor multiset). Medium-high risk.

### B. Dense-pass traffic/occupancy and generation-dispatch tuning (rank 2)

Passes 0–3 cost ~0.217 s (53% of trim) at an effective ~55 GB/s against 290 GB/s
sequential and 484 GB/s peak; generation shows a ~0.09 s gap between one-dispatch
and shipped timing. Options: split degree-count from the filter with an
in-cache second pass, one workgroup per bucket with cooperative loads, larger
per-workgroup record batches, and reducing per-graph dispatch/plan overhead.

- Projected: 0.05–0.10 s (6–12%), low algorithmic risk.
- Only credible route to cutting the pass-0 **peak** without the compact-record
  throughput penalty: generate and peel one bucket-shard at a time, trading
  ~3 extra hash passes (~0.26 s) for ~4–5 GiB lower peak. A memory mode, not a
  throughput win.
- Biggest risk: diminishing returns; the dense passes are already close to the
  achievable scatter rate.

### C. GPU-assisted cycle search / earlier trim stop (rank 3)

Keep deferred recovery. Do not trade trim passes for a larger cycle-search tail
as a general throughput lever. Revisit only if a future recovery implementation
becomes provably cheaper per edge than a trim pass.

## Correctness invariants for any accepted change

- The degree>=2 predicate, bucket partition, shard offset/number, byte order and
  32-edge proof format are unchanged.
- The survivor multiset after every pass must be byte-identical to control; gate
  on the nonce-41 SHA-256
  `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177` (132,054
  survivors) and the known 32-edge official Swap proof.
- Parallel edges, bipartite identity, zero endpoints and both eager and deferred
  recovery paths stay exact.
- No change may start mining, enable hardware control, or alter the thermal
  supervisor.

## Phase 3F.2 gate

Prototype only architecture A behind an opt-in flag. Keep the control path
untouched. Accept only if, in three matched paired runs on the dedicated
development GPU, median complete-graph throughput improves by **≥5%** with
identical survivor/proof results, no thermal stop and no new VRAM high-water
mark; otherwise record the negative result and stop. Architecture B is a
fallback only if A is rejected on complexity.

## Safety and provenance

Both probes are standalone: no solver buffers, no mining, no clock/voltage/fan/
power change. The Frontier inference GPU on the other device was not touched.
Temperatures were 19→31 °C (GPU probe) and 19→20 °C (CPU probe); no thermal stop
occurred. Sources, hashes, hardware and method are in
`benchmarks/phase3f1-adaptive-reduction-probes.json`. The Phase 3E.4 probe
remains in `benchmarks/phase3e4-opencl-generation-decomposition.json`.
