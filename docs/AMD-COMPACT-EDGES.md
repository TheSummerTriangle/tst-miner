# AMD split-plane 48-bit bucket records — Phase 3E.3

Base `c48db01` (Phase 3E.2 `2cb6437` plus the fan-readback correction), branch
`phase3e/opencl-compact-edges`. The accepted deferred-recovery solver remains the
default control. **`--compact-edges`** opts into an experimental memory-saving
layout that stores each bucket record in 6 bytes instead of 8. It is exact and
stable, saves **1,946,025,984 bytes (1.812 GiB)**, but is **28–30% slower** than
control, so it is **not** an accepted default optimization. The historical mainnet
fixture gate remains **OPEN**.

## Architecture

A bucket is keyed by the current-side endpoint's high bits. The existing record is
a 64-bit `uint2` even though one endpoint's high bits are already implied by the
bucket index. The compact layout splits each endpoint plane into two naturally
aligned arrays per shard:

- `ushort local[capacity]`: `current_endpoint & ((1<<bits)-1)` (14 bits at 29-bit
  graphs, fewer at reduced sizes);
- `uint other[capacity]`: the full opposite endpoint (29 bits).

The full current endpoint is reconstructed exactly as `(bucket << bits) | local`.
At 29 bits the stored 14+29=43 endpoint bits fit in 48 without loss. The mapping
`(bucket, local, other) <-> (u,v)` is bijective.

Generation appends the hashed `(u,v)` pair into the bucket `u >> bits` using one
atomic reservation. `local = u & mask`; `other = v`. Trim alternates sides as
before. Classification reads only the 16-bit `local` plane; the filter reads
`other` only when an edge survives, then appends the swapped pair
`(other, bucketed)` to the opposite bucket. The next pass reconstructs the full
edge from its new bucket and planes. Gather reconstructs both endpoints and writes
the unchanged `uint2` survivor tail. Hash-table probing, ID recovery, CPU cycle
search, deferred recovery and the official verifier are untouched.

Capacities, bucket counts, odd strides, atomic reservations, checked overflow,
sticky errors, cancellation, resource reuse and the existing 4-shard allocation
split are unchanged. Zero endpoints, parallel edges and repeated endpoint pairs
remain distinct records. No sentinel, clamping, hash collision or silent edge loss
is introduced.

Device payload at 29 bits with `--max-solutions 64` and `--deferred-recovery`:

| Bytes | Control | Compact | Change |
| --- | ---: | ---: | ---: |
| Endpoint planes A+B | 7,784,103,936 | 5,838,077,952 | −1,946,025,984 |
| Device payload | 7,791,722,504 | 5,845,696,520 | **−1,946,025,984 (−1.8124 GiB)** |
| Host payload | 12,068,368 | 12,068,368 | 0 |
| Sampled peak VRAM (population) | 7,891,910,656 | 5,945,909,248 | −1.81 GiB |

## Bounded single-pass prototype

Before using the layout for a complete graph, a test-only prototype ran the dense
first trim pass and compared exact endpoint multisets.

- Reduced 15/16-bit graphs, one and two passes: exact compact/control/CPU survivor
  multiset equality at 20,911, 9,905, 41,427 and 19,133 survivors.
- Full 29-bit nonce-41 first pass: **339,360,477** survivors in both layouts.

| Full single pass | Pair 1 control / compact | Pair 2 compact / control |
| --- | ---: | ---: |
| Generation s | 0.277333 / 0.403260 | 0.270369 / 0.404806 |
| Densest trim pass s | 0.126302 / 0.207740 | 0.125415 / 0.210992 |

The split-store path already regressed the first pass by 64–68%. The proposal's
own stop rule was therefore triggered before the complete solver was integrated;
the full path was still completed behind the opt-in flag to obtain end-to-end
correctness and cost data.

## Complete-graph measurement

Same binary, dedicated Vega 64, Rusticl/radeonsi, stock hardware controls, the
independent fan controller and the established supervisor. Each arm warms nonce 40
and measures 41/42 with persistent resources; event profiling is off. Timing
includes CPU recovery and proof verification. All 18 attempts completed.

| Pair order | Control graphs/s | Compact graphs/s | Paired change |
| --- | ---: | ---: | ---: |
| control / compact | 1.175870 | 0.833462 | −29.12% |
| compact / control | 1.174531 | 0.830674 | −29.28% |
| control / compact | 1.169057 | 0.840632 | −28.09% |

Median throughput falls **1.174531 -> 0.833462 graphs/s (−29.12%)**; the median
paired change is −29.12% and every pair regresses. Median stage times:

| Stage, measured nonces | Control | Compact |
| --- | ---: | ---: |
| Generation s | 0.2517–0.2809 | 0.3812–0.4031 |
| Trimming s | 0.4264–0.4283 | 0.6483–0.6581 |
| GPU recovery s, nonce 41 | 0.1480 | 0.1499 |
| GPU recovery s, nonce 42 | 0.0079 | 0.0083 |
| CPU recovery s | 0.0790–0.0820 | 0.0767–0.0799 |
| Complete graph s, nonce 41 | 0.9391 | 1.2894 |
| Complete graph s, nonce 42 | 0.7677 | 1.1161 |

Kernel diagnostics on nonce 41:

| Kernel | Control s | Compact s | Change |
| --- | ---: | ---: | ---: |
| Generation | 0.264092 | 0.359922 | +36.3% |
| All trimming | 0.352121 | 0.585237 | +66.2% |
| First trim dispatch | 0.126551 | 0.209273 | +65.4% |
| Recovery | 0.210224 | 0.194473 | within noise |

Early-pass device time (passes 0–7, milliseconds):

| Pass | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Control | 126.9 | 48.6 | 25.2 | 15.9 | 10.6 | 8.4 | 5.9 | 5.3 |
| Compact | 209.7 | 73.7 | 41.7 | 28.0 | 19.4 | 15.1 | 11.4 | 9.8 |

The first eight passes rise from about **0.247 s to 0.409 s (+65.6%)**. Every
pass regresses, including late passes with few survivors, so the cost is not only
the first-pass survivor write volume.

### Memory transaction efficiency

At the measured 63.2% first-pass retention, logical trim bytes per source edge
fall from about **21.06** (two 8-byte reads plus an 8-byte survivor write) to
**10.32** (two 2-byte reads, a 4-byte survivor read and a 6-byte split write), a
**51% logical reduction**. Despite that, device time rises. The compact path uses
two scattered stores and one extra load per survivor, and performs more memory
instructions per source edge; with no hardware transaction/sector counters this
experiment can only establish that the logical-traffic reduction does not translate
into device-time improvement. Generation similarly issues two stores instead of
one and regresses 36–50%.

## Population and stability

A supervised 32-nonce population over **40–71** completed in both modes:

| Metric | Control | Compact |
| --- | ---: | ---: |
| Solution nonces | 41, 43, 52 | 41, 43, 52 |
| Yield equal | yes | yes |
| Steady graphs/s | 1.226129 | 0.854585 |
| Mean generation s | 0.274013 | 0.399683 |
| Mean trimming s | 0.421939 | 0.650953 |
| Mean free-graph recovery s | 0.007385 | 0.007826 |
| Mean bearing-graph recovery s | 0.148480 | 0.149532 |
| Mean CPU recovery s | 0.078189 | 0.077196 |
| Sampled peak VRAM bytes | 7,891,910,656 | 5,945,909,248 |
| Whole-chunk mean PPT W | 94.6–97.8 | 106.6–107.0 |
| Maximum edge/junction/memory C | 38/45/41 | 45/53/48 |

The window is selected around known solution nonces and is not a base-rate
estimate. The compact arm ran longer per graph, so its PPT and temperature samples
are not an energy-per-graph comparison. The independent fan controller raised PWM
from 102 to 120 (40% to 47%) and RPM to 2737 as the compact arm warmed; no
readback mismatch, service restart, thermal stop or duration abort occurred.
VRAM returned to the 8,355,840-byte idle baseline after each arm.

## Correctness

- **44 host assertions** and 48 disabled CLI assertions pass, including compact
  option dependencies, the exact 1,946,025,984-byte saving and the 29-bit payload
  boundary.
- **134 reduced compact assertions** and **180 reduced compact+deferred
  assertions** pass at 10/12/15/16/17 bits: exact CPU survivor/proof parity,
  one/two/four shards, small chunks, work limits, cancellation, reuse, survivor
  overflow and forced bucket overflow.
- **53 full control-deferred and 53 full compact-deferred assertions** pass. Both
  retain exactly **132,054** nonce-41 survivors; nonces 40/42 are solution-free.
- Control capture and compact comparison retain SHA-256
  `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177` for all
  survivor records. The compact eager path passed **71 assertions**, including
  exact survivor equality, the known 32-edge proof and official Swap oracle
  acceptance.
- Trim cancellation returned in **0.211375 s** (paired **0.016733 s**); the
  maximum checkpoint wait was **0.211335 s**, under the existing one-second
  validation bound. Persistent reuse after cancellation reproduced exact
  survivors and proofs.

## Decision

- Target memory saving met: **1.812 GiB**, with exact topology, multiplicity,
  zero endpoints and bipartite identity.
- Throughput gate failed: **−29.1% median complete-graph throughput**, +65%
  first-pass trim, +36% generation. The split-store path was not integrated into
  the accepted default.
- `--compact-edges` remains an **opt-in experimental memory path** for bounded
  memory-constrained evaluation. It is not recommended for the 8 GiB Vega 64 and
  is not part of the accepted control flag set.
- The accepted control is unchanged: `--batched --early-trim --hash-batch
  --kernel-efficiency --pipeline --shard-indexing --deferred-recovery`.

## Fan-controller diagnosis

The long Phase 3E.2 arms were interrupted by the independent controller's strict
PWM-readback equality. Vega10 reports a correct write up to two counts lower
(110->109, 128->126, 179->177, 230->228); ten mismatch exits between 05:35 and
05:44 UTC each restored firmware mode. The correction accepts a readback within
three counts, publishes a fault and commands 100% while unconfirmed, restores
firmware mode after five consecutive mismatches, and bounds restarts with
`StartLimitBurst=10` per 600 s. The installed script/service hashes match the
repository. No mismatch exit occurred after installation; only safe hwmon
registration retries occurred at boot. All Phase 3E.3 runs exercised PWM above
40% without a restart. Thermal thresholds were not changed.

## Reproduction

```sh
# Payload boundary and plan
build/tst-opencl-solve --plan --edge-bits 29 --allow-full-size --batched \
  --early-trim --hash-batch --kernel-efficiency --pipeline --shard-indexing \
  --deferred-recovery --compact-edges --max-solutions 64

# Bounded prototype (reduced exactness plus one full single pass)
RUSTICL_ENABLE=radeonsi python3 tools/opencl_supervise.py --pci-bus <verified-bdf> \
  --seconds 220 --require-fan -- build/tst-opencl-solver-tests \
  --native <verified-bdf> --compact-probe

# Full exact survivor capture and comparison
RUSTICL_ENABLE=radeonsi python3 tools/opencl_supervise.py --pci-bus <verified-bdf> \
  --seconds 260 --require-fan -- build/tst-opencl-solver-tests --native <verified-bdf> \
  --batched --early-trim --hash-batch --kernel-efficiency --pipeline --shard-indexing \
  --capture-survivors /tmp/control.bin
RUSTICL_ENABLE=radeonsi python3 tools/opencl_supervise.py --pci-bus <verified-bdf> \
  --seconds 260 --require-fan -- build/tst-opencl-solver-tests --native <verified-bdf> \
  --batched --early-trim --hash-batch --kernel-efficiency --pipeline --shard-indexing \
  --compact-edges --compare-survivors /tmp/control.bin

# Three alternating complete-graph pairs
RUSTICL_ENABLE=radeonsi python3 tools/opencl_compare.py --run --compact-edges \
  --pci-bus <verified-bdf> --output <new-paired.json>

# 32-nonce yield differential
RUSTICL_ENABLE=radeonsi python3 tools/opencl_deferred_population.py --run \
  --compact-edges --pci-bus <verified-bdf> --nonce-start 40 --graphs 32 \
  --chunk-graphs 8 --output <new-population.json>
```

[Paired receipt](../benchmarks/phase3e3-opencl-compact-paired.json),
[population receipt](../benchmarks/phase3e3-compact-population-40-71.json),
[sanitized summary](../benchmarks/phase3e3-opencl-compact-summary.json) and
[fan diagnosis](../benchmarks/phase3e3-fan-pwm-diagnosis.json). Historical mainnet
fixture, live interoperability and release qualification remain open.
