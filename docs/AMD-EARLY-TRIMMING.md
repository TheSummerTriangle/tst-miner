# AMD early trimming — Phase 3C.2

One retained optimization from accepted `137d7ac`: odd endpoint-bucket strides
for the Vega 64 (GCN5, 56 CU, 8 GiB). **`--batched --early-trim`** opts in;
`--batched` alone retains the accepted control. Swap hashing, 32-edge proofs,
leaf-peeling rules, 128 endpoint passes and CPU verification are unchanged.
The historical mainnet fixture gate remains **OPEN**.

## Safety and coordination first

Before any GPU work, read-only checks verified the dedicated GPU's PCI identity
and vendor thermal thresholds. The existing independent fan service covered only
the Frontier Edition, so this phase completed a separate, explicitly authorized
Vega 64 controller. Fan response, automatic-mode restoration and restart were
verified before GPU execution. [Controller operation and restoration](AMD-FAN-CONTROL.md).

Every diagnostic and benchmark required the independent controller's live health
status, tachometer and manual-mode readback, in addition to the thermal and
duration supervisor. Frontier inference retained its original process; no
Frontier kernels, existing service restart, clock/voltage/power-limit changes,
remote internet access, live mining, main merge or NVIDIA modifications occurred.
The only system additions were the requested independent fan script/service.

Central MCP availability and task ownership were checked. Workers/adapters were
reported offline/unreachable with queued assignments already owned. A unique
supervisor/task reserved this AMD scope; no unverified or already-owned worker
was dispatched. Research and source transfers used the laptop; the target stayed
offline. No MCP infrastructure was changed.

## Evidence for the bottleneck

The pinned [Tromp mean solver](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/src/cuckaroo/mean.cu)
provides the already admitted bucket-local two-bit counting and staged seeding
foundation. Its pinned tree has CUDA mean kernels, not an OpenCL solver. The
historical [Grin OpenCL implementation](https://github.com/mimblewimble/grin-miner/blob/58ed70be89c10149634372799d28a3fbaf43b925/ocl_cuckaroo/src/trimmer.rs)
credits Vadura/Tromp and illustrates specialized rounds, local counting and
bucketed scatter. Its embedded kernel has a FAIR MINING header: it was studied
but no code was imported. Grin's cycle/variant and null-edge/clamped-write behavior
are not Swap semantics. Existing NVIDIA batching lessons were reused as control;
no NVIDIA worktree was changed. [Per-file provenance](../third_party/README.md#phase-3c2-amd-early-trimming).

OpenCL events profiled the first passes. A diagnostic split of the first eight
passes reuses the otherwise idle recovery hash buffer for intermediate degree
state and uses smaller dispatches. Results were:

| First eight passes, diagnostic split | Device time |
| --- | ---: |
| Classify/count plus scratch materialization | 0.068679 s |
| Filter/rebucket plus scratch reload | 2.117169 s |

These are **not additive attribution of the fused kernel**: the split changes
scheduling and materializes state. They strongly locate cost in filtering and
rebucketing rather than LDS classification. The complete diagnostic graph still
recovered the known proof with 132,054 survivors.

Compiler diagnostics (`AMD_DEBUG=cs,asm,stats`, separate from performance runs)
showed the baseline fused trim kernel at **16 VGPRs, 64 SGPRs, 5,120 bytes LDS,
zero spills and zero scratch**, with a compiler-reported maximum of ten wave64s.
That resource limit is not measured runtime occupancy. Register pressure and LDS
capacity did not explain the multi-second filtering stage. Input loads are
contiguous `uint2`; output destinations are scattered. Each retained edge still
requires one checked global slot reservation and a scattered store. Random
four-shard output selection also leaves masked lanes; instruction-level probes
of pointer selection and four-edge software pipelining made no useful difference
and were removed. No hardware contention/occupancy counters were available.

The original A/B strides were **139,264 / 98,304 bytes**: large multiples of
powers of two. Concurrent bucket fronts repeat low address bits. The retained
change uses **139,256 / 98,296 bytes**, breaking that repetition. Measured stride
sensitivity supports cache/partition aliasing in the memory path; it does not
identify a specific hardware cache set or bank hash.

## Retained implementation

For graphs with multiple buckets, subtract one slot from each planned bucket
capacity: **17,408 / 12,288 → 17,407 / 12,287** at 29 bits. This creates odd
`uint2` strides without allocating padding. It saves **524,288 device bytes**.
Single-bucket development graphs retain their original capacities.

The same fused kernel consumes the planned capacities for allocation, indexing
and checks. Every atomic reservation remains bounded; an over-capacity graph is
rejected in full. One fewer slot marginally reduces headroom and is explicitly
part of the opt-in layout; no universal capacity guarantee or silent edge loss
is claimed. This allocation stride persists through all passes and also benefits
generation writes. No additional device buffer, workgroup-size change, altered
hash arithmetic or extra trim pass is introduced. Persistent allocation and the
8,192-bucket/eight-generation-chunk cancellation work bounds remain.

Profiled nonce-41 fused trim execution fell **3.877795 → 0.429109 s**; the first
eight passes fell **2.200339 → 0.270553 s**. Classification/filter diagnostics can
be reproduced with `--batched --profile --trim-split`, which is separate from and
cannot be combined with `--early-trim`. Diagnostics never run implicitly.

## Three matched alternating pairs

| Pair order | Batched control graphs/s | Odd stride graphs/s | Gain | Control trim s | Odd trim s |
| --- | ---: | ---: | ---: | ---: | ---: |
| control / odd | 0.181442 | 0.492053 | +171.19% | 4.270997 | 0.935188 |
| odd / control | 0.181871 | 0.506717 | +178.61% | 4.274733 | 0.884794 |
| control / odd | 0.181209 | 0.497673 | +174.64% | 4.276340 | 0.917305 |

Median rates: **0.181442 → 0.497673 graphs/s (+174.29%, 2.74×)**. The median
paired gain is +174.64%; every pair improves (+171.19% to +178.61%). Median graph
time falls **5.511402 → 2.009350 s**, trimming **4.274733 → 0.917306 s**.

| Metric | Batched control | Odd stride |
| --- | ---: | ---: |
| Device payload, bytes | 7,792,230,408 | 7,791,706,120 |
| Peak used VRAM, bytes | 7,891,877,888 | 7,891,386,368 |
| Kernel dispatches / full graph | 1,541 | 1,541 |
| Blocking reads / full graph | 646 | 646 |
| Per-graph `clFinish` | 0 | 0 |
| Largest measured checkpoint wait | 0.433187 s | 0.033225 s |
| Maximum edge / junction / memory | 40 / 47 / 40 C | 41 / 49 / 43 C |
| Whole-arm mean PPT range | 81.15–83.96 W | 57.52–59.84 W |

Peak VRAM decreases slightly, about 480 KiB in these samples (7.350 → 7.349 GiB).
All arms observed PWM 102/255 (40%) and 2,360–2,380 RPM. PPT is **not total board
power**; the power sensor's update cadence is unknown and its averaging window
includes warmup/teardown. No wall-energy or board-level graphs/J claim is made.


Both paths use the newly verified fan policy. Each arm warms nonce 40 and measures
41/42 using persistent resources. Order is control/optimized, optimized/control,
control/optimized. Events are disabled in both performance arms because profiling
perturbs Rusticl. Times include CPU recovery and proof verification, exclude
warmup/startup, and are short warm samples rather than stability qualification.

Run the same explicit offline comparison with a verified development PCI address:

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --early-trim \
  --pci-bus <verified-bdf> --output <new-result.json>
```

The harness enforces fan health, read-only thermal checks, a 90-second process
watchdog and 80-second CLI deadline per arm. VRAM reclamation is awaited without
relaxing the reserve. It does not change hardware controls.

## Correctness and limits

- **81 reduced native assertions**: exact CPU survivor/proof parity, two/four
  shards, small chunks, cold/warm cancellation, survivor overflow, a new forced
  bucket overflow, work limits and reuse. A test-only capacity limit exercises
  actual guarded bucket appends; it defaults off and has no CLI option.
- **32 batched-control capture assertions**, then **41 optimized assertions**:
  exact equality of all **132,054 nonce-41 survivor triples**, known 32-edge proof
  recovery and unchanged official Swap oracle acceptance. Saved control records
  retain SHA-256 `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
- A warm trim cancellation returned in **0.000405 s**, with a **0.047655 s** maximum
  wait observed during that cancelled run. Subsequent persistent reuse reproduced
  exact survivors/proofs. This sample is not a worst-case latency guarantee.
- Four focused native-build checks and six disabled-build checks pass, including
  the six fan-policy unit tests. Ordinary CTest runs no GPU kernels or fan writes.

Next measured GPU costs are the SipHash generation and deferred recovery sweeps
(0.583316 / 0.547781 profiled kernel seconds, versus 0.429109 trim seconds).
Trimming remains the largest individual unprofiled wall stage at 0.917306 s,
including 128 pass boundaries and completion overhead. No further optimization
was performed. The historical mainnet fixture and live interoperability gates
remain open. [Sanitized receipt](../benchmarks/phase3c2-opencl-trimming.json).
