# Phase 2G.1 — CUDA V2 odd bucket strides: native validation

Base **619e458** (V2.2), code commit **a98c914** on
`phase2g/cuda-targeted-optimization`. The only code change is in `memory_plan`:
when there is more than one bucket, `capacity_a` drops from 18432 to 18431 and
`capacity_b` from 12288 to 12287 (in `uint2` edges). Bucket strides become
147,448 and 98,296 bytes. The V1 default and all other V2 kernels and executor
code are unchanged. `--v2` still selects this path.

## Alignment and capacity review

- Each slot is one 8-byte `Edge`. Kernels index
  `dst[b*cap+slot]` per element. There are no `uint4`/16-byte vector loads,
  `cp.async` or power-of-two stride assumptions on bucket rows, so every
  access stays naturally 8-byte aligned.
- `edge_bytes = 262144·18431` and `alive_bytes = 262144·12287` remain multiples
  of 256. Anything placed after these regions keeps the same alignment.
- Overflow checks (`slot<cap` and `n>in_cap`) use the runtime capacity value.
  The forced generation, destination, hash and tail overflow tests still fail
  closed. Removing one slot leaves about 2047 slots of headroom on `capacity_a`
  (mean 16384). Across 225 full-size odd-stride graphs (8×28 plus nonce 41),
  there were zero capacity failures and every graph completed.
- Reduced graphs below 15 bits use one bucket and keep even capacities. The odd
  stride is therefore covered only by the full-size runs below.

## Correctness

Native CUDA 13.5 / MSVC Release, RTX 3080 12 GB (SM 8.6), driver 621.01:

- 403 native V2 reduced assertions pass. These cover exact survivors, forced
  overflows, and cancellation of queued generation, trimming and reconstruction,
  plus stale/reused job identity.
- `--native-full`: 9 assertions pass. V1 and odd-stride V2 agree on all
  **132,054 exact survivor IDs/endpoints**, and the retained seed-0 nonce-41
  proof is recovered. The unmodified official Swap verifier accepts it.
- Standalone nonce-41 runs on the control and odd binaries give the same
  survivors and proof.
- All 112 benchmark graph pairs are identical between control and odd (nonce,
  status, survivors, passes, candidates, work steps).
- CTest: 11/12 pass. The historical mainnet fixture gate
  (`authoritative-positive-fixtures`) remains **OPEN**.

## Measurements

Binaries: control
`b483303785e7cdb0f25ac27f87bcab5732ae1088701afb5905008f3dc982d7ab`, odd
`8b90b3510a31b543add93e479f27faa249961d624f9efc90edc74d84eb870da9`.
Settings: dynamic stock clocks, unchanged 350 W limit and fan policy, and a GPU
confirmed idle before each process. Each process ran 28 graphs (nonces 0–27,
seed 0, 29 bits, 128 passes). The first four graphs are discarded, leaving 23
measured graphs (completion 4 to 27). Gross board energy is integrated by the
trapezoid rule.

Completion times come from polling stdout and sensors about every 0.25 s, so
each window boundary is uncertain by roughly ±3%. The solver's own steady
graphs/s is listed alongside as an independent check.

Pair 1 was a single control/odd screening pair. Pairs 2–4 ran in the order
control/odd, odd/control, control/odd.

| Pair | Mode | Graphs/s | Solver steady GPS | Mean W | Graphs/J | Trim s/graph |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | control | 2.6137 | 2.6780 | 246.52 | 0.010602 | 0.1786 |
| 1 | odd | 2.7099 | 2.7807 | 252.04 | 0.010752 | 0.1622 |
| 2 | control | 2.5634 | 2.6525 | 246.86 | 0.010384 | 0.1796 |
| 2 | odd | 2.7072 | 2.7620 | 253.41 | 0.010683 | 0.1633 |
| 3 | odd | 2.7720 | 2.8085 | 256.23 | 0.010818 | 0.1635 |
| 3 | control | 2.5448 | 2.6210 | 248.46 | 0.010242 | 0.1826 |
| 4 | control | 2.7115 | 2.7216 | 254.20 | 0.010667 | 0.1803 |
| 4 | odd | 2.7752 | 2.8364 | 260.42 | 0.010657 | 0.1651 |
| **2–4** | **control** | **2.6045** | 2.6650 | **249.76** | **0.010428** | **0.1808** |
| **2–4** | **odd** | **2.7511** | 2.8023 | **256.66** | **0.010719** | **0.1640** |

Compared with control over pairs 2–4, odd strides give:

- throughput **+5.63%** (solver steady +5.15%); every pair improves
  (+2.35% to +8.93%);
- trimming **−9.3%**, with generation unchanged (0.1039 vs 0.1041 s);
- board power **+6.9 W**;
- graphs/J **+2.79%**, though pair 4 is flat (−0.10%).

Both modes show the same sampled peak VRAM of 7,886 MiB. The 524 KiB payload
reduction (8,060,665,864 → 8,060,141,576 bytes) is below the resolution of the
MiB samples. Maximum temperature was 48.1 °C, and memory returned to 0 MiB after
each process.

## Interpretation

L2 slice aliasing remains a **hypothesis**. Ampere's address-to-slice hash is
undocumented, and this run had no profiler counters. Generation also appends
into `capacity_a` rows, yet it did not speed up. The gain is limited to
trimming, so the mechanism is not established.

## Decision

Accept a98c914 for the opt-in `--v2` path. V1 remains the default. No further
optimization was attempted. The private raw logs and telemetry stay in the
toolchain receipts. There was no live mining, merge, daemon restart, or change
to hardware settings, the network, the system or Vega.
