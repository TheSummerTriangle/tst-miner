# AMD deferred proof-edge recovery — Phase 3E.2

Base `4df2faf`, branch `phase3e/opencl-deferred-recovery`. The accepted eager
recovery path remains the default control. **`--deferred-recovery`** opts into an
experimental endpoint-only cycle search followed by conditional targeted edge-ID
recovery. Three alternating paired screens improved median complete-graph
throughput **0.989531 → 1.165697 graphs/s (+17.78%)**, with unchanged solution
yield. The historical mainnet fixture gate remains **OPEN**.

## Architecture

The current solver regenerates all 537M SipHash edges after trimming to attach
original IDs to every one of the ~132K survivors (`src/opencl/solver.cpp`,
`src/opencl/kernels.cl::recover`). Endpoint topology does not need those IDs. A
32-cycle exists in a random 29-bit graph with probability `1-e^{-1/32} ≈ 3.1%`;
the eager sweep is therefore mostly unproductive.

The experimental path:

1. Gathers survivor endpoint pairs exactly as control and reads the pair multiset
   to the host.
2. Canonicalizes the pairs and runs the accepted incremental adjacency/DFS on the
   **bipartite endpoint multigraph**, without IDs. Zero endpoints, parallel edges
   and repeated pairs remain distinct records. The search stops with no GPU sweep
   when no 32-cycle exists.
3. If one or more cycles survive, builds the union of their endpoint pairs and
   runs one targeted regeneration sweep. The existing hash-table/probe kernels
   are reused with a small target list; only matching generated edges are
   retained.
4. Maps each candidate pair to exactly one ID. If any target pair has multiple
   IDs, is missing, a candidate repeats a pair, more cycles are found than the
   caller's solution bound, or final validation fails, the graph **falls back to
   the unchanged eager path**. It never publishes an unverified candidate. The
   eager fallback resumes from the already gathered survivor tail, so no edges
   are lost.

The endpoint search is original project code around the already admitted
Tromp-derived `graph.hpp` incremental DFS and `mean.cu` recovery concept. No new
upstream source, binary or dependency was imported.

## Validation

- Host-only OpenCL tests: **38 assertions**, including deferred option
  dependencies and target-pair memory planning.
- Reduced native suite with the new flag: **174 assertions** at bits 10/12 and
  the 15/16/17 shard/cancellation cases. Deferred proofs match both the eager
  control and the CPU reference; work limits, pre-cancellation and reuse pass.
  A test-only duplicated target forces the incomplete-mapping fallback and
  reproduces the eager proof set.
- Full-size deferred suite: **47 assertions**. Seed 0 nonce 41 retained the
  exact 132,054 survivors and the known 32-edge proof; the official Swap verifier
  accepted it. Nonces 40 and 42 completed with zero candidates and performed no
  targeted sweep.
- Full-size eager control suite: **42 assertions**, unchanged proof and survivor
  checksum behavior.
- An additional solution-bearing graph, seed 0 nonce 43, produced one valid
  candidate in both modes under separate supervised runs. The 8-nonce population
  below found the same solution set `{41, 43}` in both modes.

Ambiguity and incompleteness are fail-closed: target multiplicity greater than
one, missing targets, duplicate IDs/pairs, over-bound cycle counts or failed
proof validation select the eager path. The fallback path has the same overflow,
cancellation and work accounting as control. Resource reuse invalidates if the
target-buffer capacity changes with `max_solutions`.

## Paired measurement

Same final binary, dedicated RX Vega 56/64 (`<verified-bdf>`, 56 CU, 8 GiB),
Rusticl/radeonsi, stock hardware controls and the independent fan protection.
Each arm warms nonce 40 and measures 41/42 with persistent resources; event
profiling is disabled. Complete-graph timing includes CPU recovery and proof
verification. All 18 attempts completed.

| Pair order | Control graphs/s | Deferred graphs/s | Paired change |
| --- | ---: | ---: | ---: |
| control / deferred | 0.989531 | 1.165446 | +17.78% |
| deferred / control | 1.165697 | 0.995890 | +17.05% |
| control / deferred | 0.982220 | 1.175406 | +19.67% |

Median rates: **0.989531 → 1.165697 graphs/s (+17.78%)**. Median paired change is
**+17.78%**. The nonce-41 proof set was unchanged; nonce 42 is solution-free.

| Median stage, measured nonces | Control | Deferred |
| --- | ---: | ---: |
| Generation s | 0.2780 | 0.2788 |
| Trimming s | 0.4319 | 0.4315 |
| GPU recovery s, nonce 41 | 0.2041 | 0.1498 |
| GPU recovery s, nonce 42 | 0.2078 | 0.0082 |
| CPU recovery s, nonce 41 | 0.1050 | 0.0801 |
| Complete graph s, nonce 41 | 1.0139 | 0.9341 |
| Complete graph s, nonce 42 | 1.0174 | 0.7790 |

The solution-free graph avoids essentially the entire GPU sweep. The
solution-bearing graph pays one targeted sweep; it is still faster because the
target table is tiny and the eager ID/hash pipeline is skipped.

### Bounded consecutive population

A supervised 8-nonce run over nonces **40–47** in both modes completed:

| Metric | Control | Deferred |
| --- | ---: | ---: |
| Solution nonces | 41, 43 | 41, 43 |
| Steady graphs/s (7 graphs) | 0.996681 | 1.240368 |
| Mean graph s, solution-free (6) | 1.041458 | 0.801396 |
| Mean graph s, solution-bearing (2) | 1.001334 | 0.915250 |
| Mean free-graph recovery s | 0.206635 | 0.007488 |
| Mean bearing-graph recovery s | 0.202867 | 0.144664 |
| Targeted recoveries / fallbacks / no-sweep | 0 / 0 / 8 | 2 / 0 / 6 |
| Mean sampled PPT W | 95.64 | 101.62 |

The window was deliberately selected around a known solution nonce and also
found nonce 43; it is **not** an estimate of the base solution rate. The
theoretical base rate is about 3.1%, and no broad frequency claim is made from
this sample. Yield equality is established for this population and the paired
screens.

## Memory and energy boundary

Deferred device payload is **7,791,722,504 bytes**, +16,384 bytes over control
for the bounded target-pair buffer. Sampled peak VRAM was **7,891,910,656** vs
**7,889,813,504** bytes (sampling lower bound). The mean sampled PPT values were
87.13/85.67/87.33 W (deferred) versus 81.78/81.94/83.06 W (control) across the
three arms. PPT is the reported sensor label, not established board power; these
samples include startup, warmup and teardown and are not a graphs/J or wall-energy
claim.

## Safety interruption

Longer 64/96-nonce chunked population attempts were stopped by repeated
pre-existing independent fan-controller **PWM readback mismatch** restarts. The
supervisor failed closed on the missing/stale fan status each time; no check was
bypassed. Short supervised arms completed with the fan at roughly 2359–2384 rpm,
sampled temperatures at or below 50 C, and VRAM returning to 8,355,840 bytes.
The fan controller remained active after its automatic restarts. No hardware
tuning, live mining, Frontier execution, NVIDIA change, main merge or historical
mainnet fixture claim is made.

## Reproduction

```sh
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --deferred-recovery \
  --pci-bus <verified-bdf> --output <new-result.json>
RUSTICL_ENABLE=radeonsi python3 tools/opencl_deferred_population.py --run \
  --pci-bus <verified-bdf> --nonce-start 40 --graphs 8 --chunk-graphs 8 \
  --output <new-population.json>
RUSTICL_ENABLE=radeonsi python3 tools/opencl_supervise.py --pci-bus <verified-bdf> \
  --seconds 150 --require-fan -- build/tst-opencl-solver-tests --native <verified-bdf> \
  --batched --early-trim --hash-batch --kernel-efficiency --pipeline --shard-indexing \
  --deferred-recovery --full
```

[Paired receipt](../benchmarks/phase3e2-opencl-deferred-recovery.json),
[population receipt](../benchmarks/phase3e2-deferred-population-40-47.json) and
[sanitized summary](../benchmarks/phase3e2-opencl-deferred-recovery-summary.json).
Historical mainnet fixture, live interoperability and release qualification
remain open.
