# Phase 2G.3 — CUDA V2 tiny-bucket register classification: rejected

Base **07c6fbd** (accepted 2G.2 warp-per-bucket tail trimming). Prototype commit
**f9c6eb9**, removed again by **1965371**; both stay on
`phase2g/cuda-glm-research` for provenance. The default tree is unchanged
from 07c6fbd. V1 and all other V2 kernels and executor code are untouched.

## Hypothesis

The 2G.2 receipt attributes the remaining late-pass cost (~0.024 s over the
~200 warp-kernel side passes, ~0.1 ms per pass at 4–195 edges per bucket) to a
per-bucket latency chain: count load, 1024-word shared clear, shared bitmap
atomics, a second global edge read, then appends. A bucket holding **n ≤ 32**
edges fits one edge per lane, so the exact degree≥2 classification reduces to
a single `__match_any_sync` over side endpoints — no shared state, no shared
atomics, one global read. `popc(peers)` counts every occurrence of the lane's
endpoint, the same predicate as the seen/degree planes; the checked
`v2_append`, capacity and error handling are unchanged, so survivor sets are
exact.

## Correctness (prototype binary)

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01:

- 403 native V2 reduced assertions pass (forced overflows, cancellation and
  stale reuse included). Reduced graphs end their trimming through the warp
  kernel, so the n ≤ 32 path is exercised.
- Standalone nonce-41 (29-bit, seed 0): 132,054 survivors, identical to
  control, and the identical 32-edge proof equal to the retained seed-0
  nonce-41 proof officially accepted in 2G.2. Sampled peak 7,886 MiB,
  returning to 0 MiB.
- All five benchmark pairs: 28/28 graphs per process, and every graph
  identical between modes (nonce, status, survivors, trim passes, work steps,
  candidates). The historical mainnet fixture gate remains **OPEN**.
- Compute Sanitizer was not run: the prototype was rejected and removed.

## Measurements

Control: 07c6fbd binary `4706360b…18d9`. Experiment: `f13e3c7b…52b4`.
Method unchanged from 2G.1/2G.2: 28 graphs per process, nonces 0–27, seed 0,
29 bits, 128 rounds, window = completion 4–27, ~0.2 s polling (±3% window
uncertainty), trapezoidal gross board energy, idle GPU before each process,
80 °C thermal stop, 120 s watchdog. Screen pair s1 ran control-first. Blocks
m1–m3 were launched with an oversized order argument and each executed three
back-to-back glm/ctrl pairs under one tag pair, so the retained telemetry is
the final pair of each block; m4 restored order balance with a ctrl-first
triple, likewise retaining its final pair. Five distinct matched pairs total;
all ten supervised processes completed.

| Pair | Order | d GPS polled | d steady GPS | d trim | d graphs/J |
| --- | --- | ---: | ---: | ---: | ---: |
| s1 | ctrl-first | +1.61% | +0.55% | −1.17% | +1.31% |
| m1 | glm-first | −0.81% | +0.09% | +0.46% | −0.37% |
| m2 | glm-first | +0.96% | +0.44% | −0.80% | +1.56% |
| m3 | glm-first | +0.55% | −0.09% | −0.16% | +1.20% |
| m4 | ctrl-first | +0.28% | −0.08% | −0.25% | +0.14% |
| **mean** | | **+0.52%** | **+0.18%** | **−0.38%** | **+0.77%** |

Aggregate control → tiny-bucket: polled 2.8950 → 2.9100 graphs/s; steady
2.9160 → 2.9213; trim 0.158132 → 0.157523 s; mean board power 253.46 →
252.83 W; graphs/J 0.011425 → 0.011513; generation and recovery unchanged
(0.10412/0.08071 vs 0.10413/0.08072 s). Peak VRAM identical at 7,886 MiB;
maximum temperature 50.9 °C.

## Decision

**Reject and remove.** The trim delta (−0.38%, 4/5 pairs, ~0.6 ms/graph)
confirms the classification chain is a real cost, but it does not convert:
steady GPS +0.18% (3/5 pairs) is inside the polling uncertainty and far below
the 2G.2 acceptance precedent (+1.53% steady, consistent in every pair).
Remaining late-pass cost is dominated by per-pass fixed overheads (launch,
sync, memset and count-read chain, ~224 passes) and by buckets in the
33–256 range that keep the two-plane path, not by the n ≤ 32 classification
chain. No further optimization was attempted. There was no live mining,
merge, AMD work, hardware tuning, or system or Vega change.
