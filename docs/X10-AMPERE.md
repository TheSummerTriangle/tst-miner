# X10.4 Ampere generation

Accepted X10.3 reference is `87808da` at 7.099 complete graphs/s,
7.304 steady graphs/s, 301.6 W, 0.02354 graphs/J, 7,888 MiB sampled peak and
93.8% CPU search overlap. It completed all 224 graphs with exact proof-set
parity. [X10.3 receipt](../benchmarks/x10-async.json)

## Configuration and screen

X10.3 used 128-thread SeedA and SeedB blocks, a 96-register cap, and the
127-hash SeedA rehash schedule. It already used early warp destination
atomics, 64-bit round stores, the small recovery output, and 50 trim
passes. The pinned upstream SM 8.6 flags file has no overrides. SM 8.9
selects C32 checkpointing. The SM 12.0 reverse SeedB loop, destination hash,
early count loads, late warp atomics and fused tail are outside the X10.3
configuration. The destination hash replay clamps output reservations,
which conflicts with X10's checked overflow handling.

X10.4 selects 512-thread SeedA and SeedB blocks, a 64-register cap, and
the pinned GPL-compatible C16 implementation from `seeda_checkpoint.h`.
C16 saves the rolling state after sixteen hashes and reduces the SeedA
schedule to 111 hashes per 64-edge block. The compiled seed kernels each
use 64 registers with zero spills. The wider SeedA grid has 16,384 blocks
and covers the same nonce domain.

The 14-graph stage screen compared C8/C16/C32, the register cap alone,
wider seed launches, direct early destination atomics, narrower early
trimming and grouped seed staging. The checkpoint-only savings were small.
Four-edge staging regressed. Eight-edge staging overflowed on 14/14 graphs.
The release screen included nonce 75 and its retry cost. The selected
configuration reached 7.687 complete graphs/s over 40 graphs including
startup and cleanup, against 6.245–6.278 for X10.3.
[Screen measurements](../benchmarks/x10-ampere.json)

## Native results

RTX 3080 12 GiB, Windows, driver 621.01, CUDA 13.5.37 and MSVC 19.52.37029.
Both binaries ran seed 0, nonces 0–95 and 96–223, with alternating arm
order. Complete throughput and board energy cover the process lifetime.
Steady throughput covers the first-to-last completion interval in each
batch. [Measurement receipt](../benchmarks/x10-ampere.json)

| Solver | Complete graphs/s | Steady graphs/s | Mean board W | Graphs/J | Sampled peak MiB | Retries |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| X10.3 rerun | 7.071 | 7.289 | 306.5 | 0.02307 | 7,888 | 2/224 |
| X10.4 | **8.123** | **8.387** | 316.0 | **0.02570** | 5,862 | 0/224 |

X10.4 improved complete throughput by 14.9% and graphs/J by 11.4% against
the matched rerun. Effective time fell from 141.43 to 123.11 ms per graph.
The 8 graphs/s milestone is met. The 10 graphs/s objective remains open.
Both fast paths sampled at 5,862 MiB. V2 fallback raised sampled peak to
7,888 MiB in the control and the forced-capacity diagnostic.

| Stage | X10.3 ms | X10.4 ms |
| --- | ---: | ---: |
| SeedA | 30.74 | 21.28 |
| SeedB | 28.97 | 24.78 |
| Early trimming, rounds 0–3 | 48.56 | 50.06 |
| Remaining trimming and tail pack | 19.07 | 19.28 |
| Survivor transfer to host | 0.291 | 0.289 |
| Conditional recovery and verification | 19.86 | 19.85 |
| Residual process time per completion | 5.64 | 5.06 |

Seed and trim rows use the separate CUDA-event build on nonces 40–53, with
the first three discarded. Recovery uses only graphs that entered that
stage in the release batches. Residual process time subtracts the release
trim/transfer, recovery and retry service times and includes startup,
cleanup and pipeline overhead.

All 224 graphs completed in FIFO order with exact proof-set parity. The
pinned official Swap verifier accepted all six proofs. Survivor counts
matched on all 222 graphs that used the same trim depth. The wider SeedA
partition completed nonces 75 and 168 on the fast path. A separate
reduced-capacity build forced a SeedA overflow at nonce 75 and recovered
the exact V2 result with 123,997 survivors. The release timeout emitted
only the completed prefix and released its VRAM. The historical mainnet
fixture gate remains open.

Apply the three existing X10 patches and use `research/x10/build_sm86.cmd`
as documented for X10.3. The release binary takes the same nonce and count
arguments. [X10.3 build](X10-ASYNC.md)
