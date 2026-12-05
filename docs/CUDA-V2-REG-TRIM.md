# Phase 2H.1 — CUDA V2 register-cached single-read trim: rejected

Base **890bcf6** (solver tree equal to accepted **07c6fbd**; the 2G.3/2G.4 negative
receipts are part of history). Prototype commit **34f349b**, removed again by
**e6cbd53**; both stay on `phase2h/cuda-memory-efficiency`. The default tree is
unchanged. V1, generation, recovery and the warp tail kernel are untouched.

## Opportunity screening

Late-pass micro-optimizations were rejected in 2G.3/2G.4, so this phase screened
the five higher-impact areas before implementation:

- **Global memory traffic per graph** — the only candidate with a quantified,
  mechanism-backed path, selected below.
- **Compact edge representations** — a 6-byte record (14 bucket-local bits +
  29 remote bits, v's high bit implied) cuts *logical read* traffic ~25% but
  leaves the scattered append write path unchanged and adds unaligned 48-bit
  access overhead. Reads are measured below as non-binding, so no credible ≥5%
  path; not implemented.
- **Redundant endpoint computations** — the filter loop recomputes one masked
  endpoint per edge; a handful of ALU ops against a 0.343 s graph. Not material.
- **Global atomic contention without domain sweeps** — warp-aggregated ticket
  reduction has ~1.5% same-destination collision per warp at 32,768 buckets
  (magazines receipt); sequential sweep staging was measured 3.6× slower in the
  2F gen2d experiment. No bounded gain available.
- **Early-pass trimming efficiency** — addressed through the traffic candidate.

Tromp's mean.cu (pinned **5585282**, GPL-2.0-or-later, admitted per
`third_party/README.md`) was consulted for structure: its `Round` kernel also
re-reads every edge twice per pass. No new upstream source, PTX or binary was
imported.

## Pre-implementation quantification

Every `tst_v2_trim` pass reads each live edge twice: once to classify, once to
filter/append. Passes 1–8 hold ~118 ms of the 0.158 s trim stage at the ~390 GB/s
effective DRAM rate established by the magazines receipt. Eliminating the second
read removes ~10 GB of ~30 GB early-pass traffic; predicted trim −15–20%,
complete-graph **+6–9%**. Coverage is provable: memory-plan construction bounds
`in_cap ≤ 18432` (`local_bits ≤ 14`), so a 1024-thread block with an 18-edge
per-thread register cache covers every planned capacity, with an in-kernel legacy
two-read fallback so no configuration gains a new failure mode.

## Change

`tst_v2_trim` loads its edges once into an unrolled 18-entry register cache
(warp-coalesced, `__launch_bounds__(1024)`, 50 registers, **zero spills**),
classifies, then filters from the cache. The executor launches it with 1024
threads. Classification, checked `v2_append`, overflow errors and `removed`
accounting are exact; append order inside destination buckets changes, which the
order-independent hash recovery and CPU verification absorb.

## Correctness (prototype binary)

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01:

- 403 native V2 reduced assertions pass, including forced generation,
  destination and hash overflow, cancellation and stale/reused job identity.
- Standalone nonce-41: 132,054 survivors and the identical retained 32-edge
  proof on both binaries; identical work steps; sampled peak 7,886 MiB,
  returning to 0 MiB.
- Screen pair: 28/28 graphs per process, every graph identical between modes
  (nonce, status, survivors). The historical mainnet fixture gate remains
  **OPEN**. Compute Sanitizer was not run: the prototype was rejected.

## Measurements

Control `9fae0f22…3eec0`, experiment `67133c12…99782`. Screen pair s1
(ctrl first), method unchanged from 2G.4. The decisive instrument is the
`--trim-rounds` curve on nonce 41 (single cold graphs, solver stage clock,
survivors identical at every point):

| Rounds | 2 | 4 | 8 | 16 | 128 |
| --- | ---: | ---: | ---: | ---: | ---: |
| ctrl trim s | 0.097814 | 0.116728 | 0.130867 | 0.141299 | 0.159090 |
| reg trim s | 0.096813 | 0.115643 | 0.130593 | 0.141263 | 0.159160 |
| Δ | −1.0% | −0.9% | −0.2% | −0.0% | +0.04% |

| Pair s1 | GPS polled | Steady GPS | Trim s | Gen s | Rec s | Mean W | Peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| ctrl | 2.9108 | 2.9471 | 0.15619 | 0.10327 | 0.07987 | 247.84 | 7,886 |
| reg | 2.9984 | 2.9579 | 0.15488 | 0.10373 | 0.07942 | 244.34 | 7,886 |

Machine-readable [receipt](../benchmarks/phase2h-cuda-v2-reg-trim.json).

## Decision and architectural limitation

**Reject and remove.** The kernel does exactly what it was designed to do, but
trimming improves only −0.8% and the curve is flat at every round count; steady
GPS +0.37% is inside noise. The model was falsified: the second read was already
effectively free — bucket rows stay L2-resident within a block's lifetime and
reads are perfectly coalesced — so read-side work (including compact records)
has no credible ≥5% path. The binding constraint is the **per-edge append
path**: one global atomicAdd ticket plus a scattered 8-byte store into 32,768
uniform destination buckets (~4× sector amplification, ~43% DRAM utilization,
the same pattern the magazines receipt measured at ~388 GB/s effective in
generation). Magazine-style staging needs block-local destination partitions;
at 32,768 uniform destinations a pass-1 block holds ~0.3 retained edges per
destination, so staging requires either a second full re-bucketing pass (adds at
least the traffic it saves) or a two-level counting-sort redesign of layout,
executor, capacity model and validation harness — a separately authorized
architecture task, not a bounded kernel experiment. The prototype stays
reachable at 34f349b in branch history.

No further optimization was attempted. Atlas remained internet-offline. No
live mining, third-party miner execution, merge, daemon restart, AMD work,
hardware tuning, or system or Vega changes.
