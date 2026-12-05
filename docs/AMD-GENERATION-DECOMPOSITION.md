# AMD generation decomposition — Phase 3E.4

Base `d4fc962` (Phase 3E.3 compact-edge checkpoint), branch
`phase3e/opencl-staged-generation`. This phase decided whether hierarchical
staged generation or atomic-reservation optimisation should be pursued. **The
answer is no-go**: the measured atomic headroom is too small to fund either
change. The accepted deferred-recovery solver is unchanged. The historical
mainnet fixture gate remains **OPEN**.

## Question

Generation had been treated as one opaque stage (~0.26–0.31 s device). Before
spending effort on a two-level staged seed or on replacing atomic bucket
reservations, measure how much of generation is actually atomic reservation.

## Method

A temporary standalone probe appended diagnostic kernels to the **unmodified**
`src/opencl/kernels.cl` (`1dc9ed9e…`). It ran on the dedicated development Vega
64 at the verified development BDF under Rusticl/radeonsi, one warm-up plus seven measured
alternating passes. Times are OpenCL event medians; the source and binary hashes
are in `benchmarks/phase3e4-opencl-generation-decomposition.json`. The Frontier
inference GPU on the separate dedicated GPU was not touched.

Graph shape: 2^29 edges, 14 bucket-node bits, 32,768 buckets, four shards, the
production 17,407 first-plane capacity and 8,388,608 work items.

| Variant | Median s | Min s | Max s |
| --- | ---: | ---: | ---: |
| `generate` (production kernel) | 0.177098 | 0.176924 | 0.179864 |
| hash only | 0.088050 | 0.087808 | 0.088532 |
| hash + atomic reservation | 0.093410 | 0.093115 | 0.093665 |
| hash + scattered store (diagnostic slot) | 0.231199 | 0.231139 | 0.231271 |
| PRNG + atomic only | 0.027015 | 0.026996 | 0.027167 |
| PRNG + store only | 0.164194 | 0.164126 | 0.164370 |

The store rows use a different slot formula from the production `append`, so they
separate cost sources rather than forming an additive model.

## Result

- Hashing is **0.088050 s**, 49.7% of production generation.
- Atomic reservation adds **0.005360 s** over hashing: **6.09%** of hash and
  **3.03%** of generation.
- The remaining append/store path is **0.089048 s** (50.3% of generation) and is
  the dominant single component.
- Against a measured complete graph (0.808978 s solution-free mean), the whole
  atomic budget is **0.66%** of throughput; against trim device time (0.408728 s)
  it is **1.31%**.

A hierarchical staged scheme must add at least one extra full hash/stage pass
over 2^29 edges. That pass alone costs 0.088050 s — **16.4×** the entire atomic
budget — before any staging, capacity or bookkeeping overhead. A perfect removal
of atomic reservations cannot repay it.

## Decision

- **No-go** for hierarchical staged generation.
- **No-go** for atomic-reservation optimisation.
- Keep the accepted control: `--batched --early-trim --hash-batch
  --kernel-efficiency --pipeline --shard-indexing --deferred-recovery`.
- Redirect effort to removing redundant full-edge write/read traffic and to exact
  graph reduction, recorded in `docs/AMD-ADAPTIVE-REDUCTION.md` (Phase 3F.1).

No kernel, solver, capacity or default changed. The probe allocated no solver
buffers, started no mining, changed no clocks, voltages, fan curve or power limit,
and no thermal stop occurred (19 °C before, 31 °C after).
