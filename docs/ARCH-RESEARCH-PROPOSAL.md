# Architectural research proposal — staged two-level bucketing, pipelined tails

2026-12-04, tree **5a91c9b** (`phase2h/cuda-memory-efficiency`), documentation only.
This file proposes and ranks architectural research; it authorizes no implementation.
The accepted solver remains the stable reference; every experiment below belongs on an
isolated research branch with its own authorization. All product, license, fail-closed
and fixture-gate rules in `AGENTS.md`/`docs/UPSTREAM.md` apply unchanged.

## Measured baseline and the binding constraint

Latest accepted control (`--v2` with batching + magazines; reg-trim/reset-sync/tiny-bucket
receipts): steady **~2.92–2.95 graphs/s**, mean **~248–253 W**, **~0.0117–0.0119 graphs/J**,
device payload bound **8.06 GB** (7,886 MiB sampled), **275 syncs/graph**.

| Stage, seconds/graph | Current | Evidence |
| --- | ---: | --- |
| Generation | 0.103 | magazines receipt; 537M scattered appends |
| Trimming (128 passes) | 0.156 | passes 1–8 hold ~0.118 s (2H.1 receipt) |
| Recovery incl. CPU | 0.080 | CPU cycle-search subset ~0.062–0.066 |

Constraint chain, each measured, not assumed:

1. **SipHash is nearly free**: `tst_v2_recover` regenerates all 2^29 edges without
   scattered appends in ~0.02 s GPU. Compute is not a bottleneck.
2. **Read side is non-binding**: 2H.1 register-cached single-read trim was flat at every
   round count; bucket rows stay L2-resident, reads coalesced.
3. **The append path binds**: per-edge `atomicAdd` ticket plus scattered 8-byte store into
   32,768 uniform destination buckets — ~4× sector amplification, **~43% DRAM
   utilization, ~388–390 GB/s effective** (magazines + 2H.1 receipts) — dominates
   generation and passes 1–8.
4. **Staging is impossible at 15-bit destinations**: a block's ~11.6k retained pass-1
   edges spread over 32,768 buckets (~0.35/destination); a full magazine table would need
   4 MiB shared/SM. The 2F gen2d dedicated-sweep variant (full SipHash sweep per
   destination, 3.6× slower) falsified that *shape*, not staging itself.
5. **Launch/sync overhead is solved**: 2,343 → 275 syncs (batching receipt); remainder is
   not material. Late micro-kernels (2G.3/2G.4) are falsified; passes 9–128 total ~40 ms.

## Concept ranking

| Rank | Concept | Expected effect | Feasibility |
| --- | --- | --- | --- |
| 1 | Two-level staged bucket layout (mean.cu structure at the admitted pinned revision) | +30–40% GPS, −25% VRAM, foundation for rank 2 | High: GPL-2.0+ source already admitted, same 2^29 scale, production lineage |
| 2 | CPU-tail parallelization, then cross-graph pipelining | +12–15% standalone; up to ~+20% overlapped | High: 2a is host-only code |
| 3 | Fully staged two-leg trim rebucket evaluation | +4–8% GPS; decides the 2H.1 open question | Medium: mechanism sound, payoff bounded |

## Concept 1 — Two-level staged bucket layout (generation first, then trim granularity)

1. **Limitation.** V2's single-level 32,768-bucket layout forces every produced and every
   retained edge through a random-slot scatter with a global ticket (`v2_append`,
   `src/cuda/v2_kernels.cuh:14`), capping DRAM at ~43% and VRAM at 8.06 GB. No block-local
   staging can form (fact 4 above).
2. **Alternative.** Adopt the admitted Tromp `mean.cu` decomposition (pinned **5585282**,
   GPL-2.0-or-later, per-file admission already recorded in `third_party/README.md`):
   node = X:Y:Z (6:6:17 bits); **4,096 destination groups** keyed by the top 12 bits of the
   current-side endpoint; 17-bit shared two-bit degree planes (32 KB) per group.
   - *Generation*: `SeedA` — source-partitioned blocks each hash **only their own edge
     range** (SipHash total unchanged) and stage into 64 shared magazine rows keyed by
     X(u), flushed as 16-record, 128-byte-aligned coalesced bursts into coarse slabs;
     `SeedB` re-buckets by Y(u) with 64 magazines per block. Zero per-edge tickets,
     near-streaming writes.
   - *Trimming*: the `Round` structure classifies exactly within a group via the 17-bit
     two-bit planes, appends into 4,096 large slabs (~1.09 MB each; 8× fewer, larger
     destination regions than today), with shrinking slab capacities in later rounds.
   - Upstream clamps/writes-and-loses overflow edges; we keep the existing checked
     append, sticky error and fail-closed graph rejection. Recorded divergence, same
     precedent as `kernels.cu`.
3. **Mathematical correctness.** The X:Y:Z split is bijective; a group's slab contains
     every live record whose current-side endpoint matches its 12-bit key, so the shared
     two-bit seen/again planes compute the *identical* degree≥2 peeling predicate as
     today's 14-bit planes (parallel endpoint pairs included, zero endpoints valid).
     Magazine flushes change only within-bucket order, absorbed by the existing
     order-independent hash recovery. Tail, hash, 32-edge cycle search, CPU verification
     and the official Swap acceptance gates are untouched. Capacity: Poisson per-group mean
     131,072 (σ≈362); +6% fail-closed headroom ≈ 21σ for random graphs, with the
     existing fail-closed status for adversarial/atypical cases.
4. **Estimated benefit.** Generation: SipHash ~0.02 + staged SeedA ~0.01 + SeedB
     streaming ~0.015–0.02 ⇒ **0.05–0.06 s** (from 0.103). Trim: mechanism-plausible
     −15–30% from slab locality and shrinking footprints, *the weakest number in this
     proposal* (flagged also by an independent fleet-worker review); it is measured
     separately below. Total 0.34 → **~0.24–0.26 s ⇒ ~3.9–4.2 graphs/s (+30–40%)** at
     similar or lower board power (fewer atomics, coalesced bursts) ⇒ graphs/J +30–45%.
     VRAM: bufferA ≈ 4.55 GB (+6% headroom) with bufferB aliased inside ⇒ **~6.0–6.1 GB
     device payload (−25%)**; full size fits 8 GB cards and leaves the 12 GB card
     two-graph headroom. Estimates are mechanism-backed, not promises; the 10–15 graphs/s
     stretch likely needs a deeper breakthrough beyond all three concepts.
5. **Hardware compatibility.** ~48 KB shared/block (32 KB planes + 16 KB magazines),
     ≤1,024 threads/block, plain shared atomics — SM 7.0+; no tensor cores, async copies
     or vendor-specific paths; conceptually portable to the OpenCL/Vulkan boundary.
     Primary risk is capacity policy at 12-bit granularity, covered by fail-closed.
6. **Smallest practical experiment.** Research-branch port of the *generation path only*
     (SeedA+SeedB behind an opt-in flag feeding the existing V2 trim executor), with the
     reduced differential harness extended to templated two-level 10/12/14-bit fixtures
     and the full-size nonce-41 differential (132,054 survivors, retained proof, official
     Swap verifier). Measure the generation stage clock and one matched A/B pair.
     **Falsify if generation ≥ 0.085 s (<20% gain)** — reject like the 2F/2G series.
     Only if accepted, proceed to a trim-granularity A/B at 4,096 groups
     (**falsify if trim improves <10%**) before any default-change discussion.

## Concept 2 — CPU-tail parallelization and cross-graph pipelining

1. **Limitation.** ~0.062–0.066 s single-threaded CPU cycle search per graph (18–20% of
     graph time) serializes after GPU completion; the GPU idles. Two payloads cannot
     coexist in 12 GB at the current 8.06 GB footprint, blocking overlap.
2. **Alternative.** (a) Parallelize the host cycle search over the ~132k-edge survivor
     graph (component-split or worker pool over the existing incremental adjacency DFS).
     (b) Optionally later: a small GPU cycle finder on the survivor set, removing the
     host round-trip. (c) After Concept 1's ~6.1 GB payload, overlap graph N+1's
     generation/trimming on a second stream with graph N's CPU tail; needs a ≥16 GB card
     for two comfortable payloads, or a measured margin analysis on 12 GB.
3. **Mathematical correctness.** Cycle search is exact traversal on a fixed survivor
     set; any parallel decomposition must reproduce the identical 32-edge proof sets
     (dedup/sort as today) and CPU verification stays authoritative. No consensus
     surface changes.
4. **Estimated benefit.** (a) alone: CPU subset 0.062 → ~0.010–0.020 s ⇒ **+12–15%**
     steady at unchanged power ⇒ graphs/J +12–15%. (c) hides the whole remaining tail
     ⇒ GPU-bound steady ≈ 1/GPU-only, compounding with Concept 1 toward **~4.5–5
     graphs/s** on ≥16 GB hardware.
5. **Hardware compatibility.** (a) needs only host cores; no kernel work, no VRAM change,
     works on every backend. (c) needs VRAM headroom plus the existing bounded-queue and
     cancellation model, which already supports stale-job classification.
6. **Smallest practical experiment.** (a) alone: thread-parallel the existing finder on a
     research branch; fixture-equivalence on reduced sets plus nonce-41 (identical proof
     sets), then one matched pair measuring the recovery CPU subset.
     **Falsify if the subset exceeds 0.035 s (<2×).** (c) is a separately authorized
     follow-up only after Concept 1 lands.

## Concept 3 — Fully staged two-leg trim rebucket evaluation

1. **Limitation.** Even at 4,096 destinations, `Round` retains per-edge tickets and
     scatter; the 2H.1 receipt demands a counting-sort redesign but shows naive staging
     cannot form at current granularity.
2. **Alternative.** Two-leg fully staged rounds inside Concept 1's layout: leg 1
     classifies and magazine-appends by X(v) (64 shared rows); leg 2 re-buckets by Y(v)
     SeedB-style. All writes are 128-byte bursts; per-edge tickets vanish.
3. **Mathematical correctness.** Same peeling predicate; leg order is again absorbed by
     order-independent recovery; per-leg capacities stay fail-closed.
4. **Estimated benefit.** Traffic per round: read W + write 0.63W + read 0.63W + write
     0.63W = **2.89W at ~90% efficiency vs ~3.5W effective today ⇒ only ~+10–20% of
     trim (~+4–8% GPS)**. Bounded by construction; its real value is a cheap decisive
     answer to the 2H.1 open question rather than a headline gain.
5. **Hardware compatibility.** Identical to Concept 1.
6. **Smallest practical experiment.** Reuse the `--trim-rounds` curve instrument at
     rounds {2,4,8,16,128} on the Concept-1 branch: two-leg vs direct 12-bit scatter,
     identical survivor sets at every point. **Falsify if trim gain ≤5%.**

## Hypotheses screened out (no experiment warranted)

| Hypothesis | One-line falsification |
| --- | --- |
| Read-side / compact (≤6-byte) records | Falsified by 2H.1: reads L2-resident, curve flat at all rounds |
| SipHash arithmetic optimization | Recover kernel proves full regeneration ≈ 0.02 s; compute non-binding |
| Dedicated-sweep staging (gen2d shape) | 2F measured 3.6× slower; do not conflate with source-partitioned SeedA |
| Per-block destination slab segments | Capacity = per-(block,destination) worst case ≈ 3–4× mean ⇒ VRAM blow-up |
| Global 2-bit node planes without bucketing | 128 MB/side random 4-byte atomics, ~8× amplification > record scatter |
| Radix-sort rounds | One 537M-key sort ≈ 0.15–0.3 s on SM 8.6 ≈ the entire trim budget |
| Warp run-coalescing of appends | Expected same-destination run length ≈ 1 + λ, λ≪1 at 4,096+ buckets |
| Late-pass micro-kernels | 2G.3/2G.4 falsified; passes 9–128 total ~40 ms, no double-digit potential |

## Proposed sequence and stop conditions

1. Concept 1 generation-only port (falsification bar 0.085 s) — the decisive, cheapest
   step; it alone answers whether staged writes break the 43% ceiling on this hardware.
2. If accepted: trim-granularity A/B at 4,096 groups (<10% ⇒ keep trim path as-is).
3. Concept 2a CPU-tail parallelization in parallel with step 2 (host-only, no coupling).
4. Concept 3 two-leg A/B on the new layout (≤5% ⇒ reject and close the 2H.1 question).
5. Optional, separate authorization: Concept 2c stream overlap on ≥16 GB cards.

Each step: isolated branch, existing native assertion/CTest/sanitizer suite, full-size
nonce-41 differential with official Swap verification, then the standing three matched
pairs. No default-tree change, no V1 change, no mining, no hardware tuning, no Atlas
operations. The historical mainnet fixture gate remains **OPEN**; nothing here claims
release qualification. This proposal expires if superseded by an accepted receipt.
