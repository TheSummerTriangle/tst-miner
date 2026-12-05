# Phase 2G.2 — CUDA V2 warp-per-bucket tail trimming

Base **db65fe3**, with odd strides (a98c914) accepted. Only the opt-in `--v2` path
changes; V1 remains the default.

## Baseline housekeeping

- The uncommitted `src/cuda/solver.cpp` change in this worktree was compared
  with 619e458. It is byte-identical to that commit's file, i.e. the even
  V2.2 capacities. It is preserved on the local branch
  `wip/v22-control-capacity` (9a2c0b6), and the worktree was restored to the
  accepted odd-stride code.
- In Phase 2G.1, the control build checked out **619e458** directly; the build
  script records this together with the control binary hash. Pair 1 was a
  separate screening run of one control/odd pair, done before the three-pair
  script. Phase 2G.1 aggregates cover only pairs 2–4. Pair 1 also improved
  (+3.68%), so leaving it out does not change that decision.

## Bottleneck evidence

The accepted odd binary was run as a single cold graph with the existing
`--trim-rounds` option. Live populations come from the existing
`TST_CUDA_POPULATION` diagnostic (nonce 41).

| Trim passes | 2 | 4 | 8 | 16 | 32 | 64 | 128 (steady) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Trimming s | 0.0776 | 0.0979 | 0.1177 | 0.1342 | 0.1413 | 0.1483 | 0.1640 |
| Live edges after pass | 159.0M | 62.7M | 21.3M | 6.4M | 1.8M | 0.49M | 0.13M |

Trimming (0.164 s) is the largest stage, ahead of generation (0.104 s) and
recovery (0.081 s). Passes 17–128 still cost about 0.03 s, roughly 0.2 ms per
pass, even though buckets then hold only about 16–160 edges on average. Each
pass launches 32,768 blocks of 256 threads, one bucket per block. With so few
edges, each block's time is mostly a chain of global-memory waits: loading the
count, loading the edges, then the append atomics and stores. Only six buckets
per SM are in flight to hide those waits. The first round (0.078 s) is larger
but bandwidth-bound. No profiler is installed on Atlas, so this per-kernel
attribution is inferred from the pass curve.

## Change

`tst_v2_trim_warp` processes one bucket per warp, eight buckets per block, and
gives each warp its own 2×512-word shared classification state (32 KiB per
block). The exact classification and checked `v2_append` logic is unchanged.
The executor selects it only when `live ≤ 256 × buckets` (from about round 7);
earlier passes keep `tst_v2_trim`. Capacity, error and overflow handling are
identical: `n > in_cap` sets the error flag, and so do `slot ≥ cap` and
`removed`. Survivor sets do not depend on append order.

## Validation

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01:

- The tests ran four times; all 403 native V2 reduced assertions passed each
  time. Reduced graphs use one bucket, so the warp kernel ends their trimming.
  The assertions cover forced overflows, cancellation, and reuse with a stale
  job identity.
- `--native-full` also ran four times; each run passed all 9 assertions. V1 and
  V2 agree on all **132,054 exact survivor IDs/endpoints**, the retained
  nonce-41 proof is recovered, and the official Swap verifier accepts it.
- All four benchmark pairs give identical per-graph survivors, with every graph
  complete and zero capacity failures. The historical mainnet gate remains
  **OPEN**.

## Measurements

Control: odd-stride binary `8b90b351…0da9`. Experiment: `00f97b4b…4202`. The
method is unchanged from Phase 2G.1: 28 graphs per process, with 23 measured
graphs; window boundaries are uncertain by about ±3% from polling. Pair s1
was the screening run. Pairs m1–m3 ran in the order warp/odd, odd/warp,
warp/odd.

| Pair | Mode | Graphs/s | Solver steady GPS | Mean W | Graphs/J | Trim s |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| s1 | odd | 2.8476 | 2.8644 | 256.18 | 0.011115 | 0.1635 |
| s1 | warp | 2.8805 | 2.9224 | 256.30 | 0.011239 | 0.1571 |
| m1 | warp | 2.9801 | 2.9311 | 259.21 | 0.011497 | 0.1565 |
| m1 | odd | 2.8848 | 2.8655 | 259.00 | 0.011138 | 0.1636 |
| m2 | odd | 2.8940 | 2.8733 | 260.13 | 0.011125 | 0.1640 |
| m2 | warp | 2.8826 | 2.8945 | 259.29 | 0.011117 | 0.1585 |
| m3 | warp | 2.8928 | 2.9041 | 260.70 | 0.011096 | 0.1587 |
| m3 | odd | 2.8766 | 2.8594 | 261.71 | 0.010991 | 0.1639 |
| **m1–m3** | **odd** | **2.8851** | 2.8661 | **260.28** | **0.011084** | **0.1638** |
| **m1–m3** | **warp** | **2.9179** | 2.9099 | **259.74** | **0.011234** | **0.1579** |

Over m1–m3, against the odd-stride control:

- trimming **−3.60%**, faster in every pair;
- solver steady throughput **+1.53%**, higher in every pair;
- polled throughput **+1.14%**, though m2 reads −0.39%, which is inside the
  polling uncertainty;
- graphs/J **+1.35%**, with board power −0.55 W.

Sampled peak VRAM is unchanged at 7,886 MiB and the payload is unchanged.
Maximum temperature was 48.5 °C.

## Decision

Accept the change as a small gain for `--v2`. The 256-edge threshold was chosen
once and not tuned. No further optimization was attempted. There was no live
mining, merge, AMD work, hardware tuning, or system or Vega change.
