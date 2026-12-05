# Phase 2H.2 — CUDA V3 staged seeding: falsified performance, correctness preserved

2026-12-05. Base **478be1c** (the accepted solver tree plus the accepted
architectural research proposal), branch `phase2h/cuda-staged-seeding`,
prototype commit **194e7fe**. The default tree is unchanged: V1 and the V2
default remain exactly as accepted; `--v3` is an opt-in staged-generation path
over the otherwise identical V2 pipeline. This receipt implements the
proposal's Concept 1 generation experiment and reports its falsification.

## What was built

`src/cuda/v3_seed.cuh` adapts the `SeedA`/`SeedB` staged-magazine structure
from Tromp's pinned mean.cu (GPL-2.0-or-later, admitted per
`third_party/README.md`): **source-partitioned** generation — every block
hashes only its own chain range, each edge hashed exactly once per two-pass
chain (the already-admitted `generate_block` arithmetic) — staging records
into per-row shared magazines keyed by the top row bits, flushed as
warp-collective coalesced bursts with one **grouped reservation** per flush
(no per-edge global tickets), then a second stage refining coarse row-groups
into the exact V2 fine buckets (split into 32-block spans per group) feeding
the byte-identical V2 trim/hash/recover kernels. 128 row-groups at 29 bits;
coarse capacity = mean + 12.5% + 8σ, fail-closed.

Documented divergences from upstream, all preserving exact multisets: upstream
clamps magazine slots and group tickets and zero-pads tail flushes (silently
losing records); this implementation sends burst overflow through a direct
per-record reservation to the same destination, reserves exactly the records it
copies, keeps zero endpoints as ordinary records, and never skips null
records. True capacity overflow, a repeated generation on released storage, or
an oversized tail all set a sticky error and the graph is discarded — no
clamping, no silent loss. The coarse stage is a transient allocation that
replaces the deferred trim buffer during generation (the two never coexist);
`validate_staged` runs staged and direct generation on the same keys and
compares populations, an order-independent XOR fingerprint and (≤2^20 edges)
exact sorted multisets.

## Correctness (final binary, SHA-256 reg `9ab4274c…0b6f`)

Native CUDA 13.5 / VS BuildTools 2026, RTX 3080 12 GB (SM 8.6), driver 621.01:

- 1,282 host/emulation assertions (was 1,278; +4 staged plan geometry/peak
  checks), all 13 host CTests, 44 offline CLI assertions pass. A pre-existing
  CPU-only `tst-cuda-solve` link failure (missing disabled-build `v2_executor`
  stub) was found on the unmodified base and fixed with the established stub
  pattern.
- 403 native V2 assertions pass on the experiment binary's untouched V2 path;
  **406 native staged assertions** pass: exact CPU-peeling differentials at
  10/12/14 bits with both chunk widths, forced destination/hash/coarse
  capacity/tail overflows, repeated-generation fail-closed, cancellation and
  stale-reuse coverage, and an 18-bit exact multiset/population/fingerprint
  equality between staged and direct generation.
- Full-size seed-0 nonce-41 on both paths: identical 132,054 survivors, 128
  trim passes, identical work steps and the retained 32-edge proof; the
  independent official Swap oracle accepts (`--native-full`, 10 assertions).
  Full-size staged/direct bucket populations and XOR fingerprints are equal.
- Focused sanitizers over the staged suite (10-bit differentials plus every
  forced-failure and cancellation path, inside a bounded env-selectable native
  deadline): **memcheck, racecheck, synccheck, initcheck each exit 0 with zero
  findings.**

The historical mainnet fixture gate remains **OPEN**. No consensus or release
qualification is claimed.

## Measurement

Same RTX 3080 12 GB, stock clocks, unchanged 350 W limit and fan policy,
idle-GPU guard, 120 s watchdog, 80 °C thermal stop; telemetry identical to the
standing method. Control `--v2` (SHA `e1de1da3…39fb`, 8 GiB budget) versus
`--v3` (10 GiB budget for the transient coarse stage).

| Cold nonce-41, final binary | Control V2 | Staged V3 |
| --- | ---: | ---: |
| Generation | 0.10312 | **0.28323** |
| Trimming | 0.15524 | 0.22859 |
| Recovery incl. CPU | 0.08182 | 0.08647 |
| Whole graph | 0.71497 | 0.87408 |
| Survivors / passes | 132,054 / 128 | 132,054 / 128 |

Stage split (env-gated timing, cold nonce-41): **seed_a 0.2183 s,
seed_b 0.0467 s** — the coarse staging stage alone costs ~2.1× the control's
entire generation.

| Screen pair s1, 28 graphs, steady mean of 24 | Control V2 | Staged V3 |
| --- | ---: | ---: |
| Generation s/graph | 0.10426 | **0.76278** |
| Trimming s/graph | 0.15961 | 0.16474 |
| Whole graph s/graph | 0.34384 | 1.02059 |
| Graphs/s | 2.9083 | 0.9798 |
| Mean W | 249.79 | 177.11 |
| Sampled peak MiB | 7,886 | 12,000 |
| Syncs/graph | 275 | 276 |

Resources per full-size graph: hash evaluations identical to the control
(1,073,741,824 chained-SipHash advances; no destination-dependent sweeps);
global atomic reservations ≈ **100.7 M** grouped flush tickets
(≈536.9 M/16 coarse + ≈536.9 M/8 fine) versus the control's 536.9 M per-edge
tickets (−81%); plan transient peak 9,687,809,032 device bytes, sampled
8,974–12,000 MiB across runs.

## Falsification and precise limitations

The gate was **generation below 0.085 s under matched conditions**. Measured:
0.283 s cold, 0.763 s steady, against the 0.103 s control. The concept is
falsified on this hardware in its faithful upstream form:

1. **Per-edge block-barrier rounds.** Upstream's SeedA structure (which we
   ported faithfully) syncs the whole block after every single edge append.
   With the 32 KB magazine table limiting residency to 3 blocks/SM, those
   barriers align all resident warps into lockstep rounds and destroy the
   latency hiding that makes the control's barrier-free two-pass streaming
   cheap. seed_a alone (0.218 s) costs more than twice the control's entire
   generation.
2. **The scatter-attribution model was wrong.** The control's generation is
   not dominated by its scattered append: the two-pass SipHash floor is shared
   by any staged variant, leaving only ~15–30 ms of append cost to eliminate.
   The proposal's 50–60 ms projection assumed the ~70 ms scatter figure from
   the magazines receipt; the correct Amdahl projection for a perfect staged
   generation is ≈14–18% complete-graph improvement, and the faithful
   structure cannot reach it.
3. **Transient VRAM does not fit the 12 GB card.** Persistent 8.06 GB plus the
   4.51 GB coarse stage demand 12.57 GB; steady per-graph alloc/free cycles
   trip the WDDM sysmem fallback (sampled 12,000 MiB peak, 177 W mean,
   PCIe-bound 0.763 s generation). A 16 GB+ card removes the fallback but not
   limitation 1.

Per the accepted proposal's gate (generation ≥ 0.085 s ⇒ reject), the
prototype is **rejected as the V3 foundation**. No trimming benefit is claimed
or measured (trim 0.165 vs 0.160 s is within noise; the staged output feeds the
identical V2 trim). The correctness-validated prototype is **preserved on this
research branch** (opt-in `--v3`, all fail-closed gates, sanitizers clean) for
the record; any retry must first eliminate per-edge barriers (warp-synchronous
magazines or multi-edge rounds) and solve the transient VRAM fit (≥16 GB card
or a layout that avoids a full-population coarse stage). The scatter-dominance
premise in the magazines receipt and the proposal should be revised; the
binding costs of generation are the two-pass SipHash and the barrier
structure, not the reservation tickets.

## Scope and safety

Atlas remained internet-offline; no live mining, third-party miner execution,
tuning, AMD work, system or Vega infrastructure changes. GPU identity, idle
state, temperature and power supervised every run; VRAM returned to 0 MiB after
each process. The historical mainnet fixture gate remains OPEN. No further
work is authorized by this receipt; the default tree is unchanged and no merge
occurred.
