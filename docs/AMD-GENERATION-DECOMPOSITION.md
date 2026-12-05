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

A two-level staged scheme that reproduces the current exact bucket layout after a
coarse source-partitioned pass must add at least one extra full-edge pass. If that
pass re-hashes, it costs 0.088050 s — **16.4×** the entire atomic budget; if it
reads and rebuckets stored edges, its store-only lower bound is 0.164194 s (see
the GCN5 challenge below). A perfect removal of atomic reservations cannot repay
either pass.

## GCN5 staging challenge

The decomposition above removes atomic reservation as a credible target, but a
source-partitioned staged seed could in principle avoid re-hashing and attack the
50.3% store path instead. The following envelope checks whether any bounded
single-pass LDS design can reach the 10% generation gate without a trim-layout
redesign.

### Occupancy is not the decisive blocker

The control generate kernel uses 94 VGPR, 88 SGPR, 528 private bytes/thread and
no LDS (Phase 3E.1 static resources). With 256 VGPRs per SIMD, that permits at
most two wave64s per SIMD (eight per CU). Vega 10 exposes 64 KiB LDS per CU.

| Per-workgroup LDS budget | Workgroups resident by LDS | Wave64s | Binding limit |
| ---: | ---: | ---: | --- |
| 16 KiB | 4 | 16 | 8 waves by VGPR |
| 32 KiB | 2 | 8 | 8 waves by both |

Unlike the NVIDIA V3 experience, a bounded 16–32 KiB LDS stage does not by itself
reduce the VGPR-limited occupancy. The AMD failure mode is destination locality,
not merely LDS capacity or barriers.

### Exact-bucket staging cannot coalesce

A workgroup hashes 16,384 edges. Across 32,768 exact buckets the mean is 0.5
edges per bucket per workgroup; within a wave64 the expected duplicate pairs are
`C(64,2)/32768 = 0.0615`, so wave-native grouped reservations can remove at most
0.096% of atomics — about 0.003% of generation. Grouping all 16,384 workgroup
edges would need a 32K-entry histogram (128 KiB of counters alone) plus edge
storage, exceeding LDS.

A 16 KiB stage holds 2,048 edges; a 4,096-entry exact-bucket hash table needs
roughly 24 KiB of metadata, so 40 KiB/workgroup admits one workgroup per CU and
halves the VGPR-limited occupancy. More importantly, ~1,984 of those 2,048
destinations are unique, so flushing still writes almost every edge to a
different bucket: no run coalescing and no store-sector reduction.

### Coarse staging forces an extra pass

A 64-group coarse stage fits (256 bytes of counters plus 16 KiB of edges) and
would flush 64 coalesced runs. But trimming consumes 14-bit bucket-local planes
and 4 KiB of degree state per exact bucket. A coarse group of 512 buckets cannot
be consumed without either:

- an exact rebucket pass over all 2^29 edges, whose store-only lower bound is the
  measured `plain+store` 0.164194 s; a real pass also reads the staged edges and
  performs checked reservations, so it is larger; or
- replacing the trim layout with a two-level group design (Concept 1), which is a
  different capacity/trim architecture, not a bounded generation experiment.

The rebucket lower bound is **9.3×** the entire 0.0177 s 10% generation target and
is larger than the 0.088050 s hash stage. Even making the staged generation store
free would not repay it.

### Other alternatives screened

- **Atomic-free counting sort / prefix sum.** Needs one full hash+histogram pass
  (0.093410 s measured) and a second full-edge placement pass; the pair is already
  larger than the production generation kernel before any staging overhead.
- **Persist hashes or edges between passes.** A full 8-byte edge copy is 4.29 GB
  written and read again; it does not fit the remaining VRAM and adds more traffic
  than it removes.
- **Software-pipeline hash and store.** The 64-output block needs the final output
  before the XOR correction and appends, so overlap needs either a second hash
  pass or doubled private scratch. The no-scratch final-table variant was already
  measured at +2.63% complete-graph throughput in Phase 3E.1 and rejected; a
  doubled 528-byte private array risks the same fallback class as NVIDIA V3.
- **Larger workgroups or more blocks per workitem.** Destination locality is
  unchanged; the store sectors and total edge traffic are unchanged.

### The 8 GiB budget forbids a second edge copy

The accepted device payload is 7,791,722,504 bytes. Against the target's reported
8,573,157,376 bytes, after the enforced 512 MiB reserve only **244,563,960 bytes**
remain. A full linear edge copy (4,294,967,296 bytes) cannot coexist with the
current endpoint planes. Coarse slabs would have to replace, not accompany, the
existing layout, again requiring the trim redesign. The 1.812 GiB compact-edge
path is available, but it already costs 29% complete-graph throughput and cannot
fund a staging rewrite.

### NVIDIA V3 lessons applied

- Block barriers: GCN5 can use 16–32 KiB/workgroup without losing the current
  VGPR-limited occupancy, so this alone is not fatal; the extra rebucket pass is.
- Lower atomic counts: measured atomics are 3.03% of generation. Grouped
  reservations cannot yield 10% even if every atomic were removed.
- Extra allocations: a second full edge copy does not fit the 8 GiB budget, and
  system-memory fallback is prohibited by the existing memory policy.

### Conclusion

No bounded single-pass LDS staged generation has a credible path to the 10%
generation gate while preserving the exact 14-bit bucket layout and 8 GiB budget.
A staged prototype was therefore not implemented. The only credible version is a
two-level trim/layout redesign (Concept 1), which belongs to a separate phase
with its own capacity, trim and correctness gates.

## Decision

- **No-go** for hierarchical staged generation, confirmed by the GCN5
  occupancy/locality/extra-pass envelope above.
- **No-go** for atomic-reservation optimisation.
- Keep the accepted control: `--batched --early-trim --hash-batch
  --kernel-efficiency --pipeline --shard-indexing --deferred-recovery`.
- Redirect effort to removing redundant full-edge write/read traffic and to exact
  graph reduction, recorded in `docs/AMD-ADAPTIVE-REDUCTION.md` (Phase 3F.1).

No kernel, solver, capacity or default changed. The probe allocated no solver
buffers, started no mining, changed no clocks, voltages, fan curve or power limit,
and no thermal stop occurred (19 °C before, 31 °C after).
