# X10.2 exact single-slot NVIDIA solver

X10.2 keeps the staged TARI CUDA solver from [X10.1](X10-NVIDIA.md) and
routes exceptional graphs to the established TST CUDA V2 solver. It completed
all **224** seed-0 Swap jobs at **5.032 graphs/s**, including startup,
cleanup and both V2 retries. The V2 reference completed the same jobs at
**3.428 graphs/s**. Both returned the same six proofs. The pinned official
Swap verifier accepted all six. [Measurement receipt](../benchmarks/x10-exact.json)

## How completion is decided

1. The fast attempt uses one 50-pass workspace. SeedA and SeedB each check
   the sticky fault word before entering the next stage. Shared
   staging, global reservations and tail packing retain the existing
   overflow checks. An over-capacity writer sets its fault before
   dropping the reservation from the failed attempt. The driver checks
   runtime errors and never uses the resulting partial graph as complete.
2. The host cycle finder stores all 29 bits of the endpoint together
   with its dense ID. The old 32-bit packing could alias two different
   endpoints once a probe chain crossed their starting slots. The new
   compressor rejects capacity or a 256-probe limit. The host search
   also rejects reaching four candidates or exhausting its 16-million
   DFS-call budget. A zero tail from the fast solver is treated as
   exceptional and resolved by V2.
3. Padding is outside the 29-bit endpoint domain. Real `(0,0)` pairs and
   edge index zero remain representable. During deferred recovery the
   GPU counts every original ID matching each requested endpoint pair
   in the full nonce-index domain. Exactly one match is required for
   every edge on the fast path. A missing match, an ambiguous match,
   invalid proof, or duplicate proof sends the entire graph to V2.
   V2 regenerates original IDs and preserves parallel edges as distinct
   candidates. All candidate proofs pass the existing independent
   TST CPU verifier before publication.
4. A retry releases the fast arena before creating V2 buffers. V2 solves
   the identical job and nonce with its established 128-pass option,
   then releases its buffers before the next fast allocation. V2 is
   bounded by an 8 GiB payload budget, 300 billion work steps and 64
   candidate slots. Only a complete V2 result with matching identity
   and valid proofs enters the completion ledger. A V2 fault or limit
   ends the run without a completion record for that nonce. CUDA runtime
   faults stop the run. This gives one fast attempt and at most one
   exact retry per graph, with no dual slot or live-mining integration.

The fast graph still packs endpoints without holding original IDs in VRAM
for every surviving record. Collisions in endpoint recovery are handled by
escalating those jobs instead of collapsing all matches to the lowest ID.
This is a bounded offline research solver. The historical mainnet fixture
gate remains open.

## RTX 3080 validation

Windows, RTX 3080 12 GiB, driver 621.01, CUDA 13.5.37, MSVC 19.52.37029.
Two consecutive synthetic batches were measured, alternating the order of
the experimental and reference runs. Throughput and board energy use the
same process-lifetime window, including allocation, retries and cleanup.
Board energy is trapezoidal integration of NVIDIA telemetry clipped to
the process timestamps. The supervisor imposed a 55-second deadline per
run, sampled with a 150 ms sleep between queries, and stopped for missing
sensors or 80 °C. The largest observed sample gap in the timed batches
was 228 ms. Peak temperature was 49.47 °C and VRAM returned to 0 MiB.
No clocks, fans or power limits were changed.

| Batch | Solver | Complete graphs/s | Fallbacks | Mean board W | Graphs/J | Peak VRAM MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 0–95 | X10.2 | 5.057 | 1 | 244.9 | 0.02065 | 7,888 |
| 0–95 | V2 reference | 3.426 | | 280.6 | 0.01221 | 7,886 |
| 96–223 | X10.2 | 5.014 | 1 | 259.0 | 0.01936 | 7,888 |
| 96–223 | V2 reference | 3.429 | | 278.3 | 0.01232 | 7,886 |
| Combined | X10.2 | **5.032** | **2** | **253.0** | **0.01989** | **7,888** |
| Combined | V2 reference | 3.428 | | 279.3 | 0.01227 | 7,886 |

The completed-graph ledger matched for every nonce. The exact proof sets
matched at 41, 43, 52, 217 (two proofs) and 221. Both overflows
(75 and 168) were in SeedA global reservations, for a **0.89%** fallback
rate. Each retried graph matched the V2 reference's survivor count.
The V2 retry, including workspace switching and cleanup, took 0.656 s
at nonce 75 and 0.651 s at nonce 168 after roughly 30 ms to detect the fault.
A separate V2 run configured for the same 50 passes matched X10's survivor
counts at nonces 41–44. That check compares counts and proofs. It does not
establish full survivor-ID multiset parity.

The largest measured cost on successful fast attempts was the GPU
generation, trim and handoff segment at **about 129 ms per graph** in
both batches. Host graph construction and cycle search averaged **59–62
ms**. Recovery ran only for candidates and averaged under 0.5 ms across
all fast graphs. The GPU segment alone exceeds the 100 ms per-graph
budget for 10 graphs/s in a serialized single-slot run.

## Reservation demand and spill alternatives

With the existing 32-slot shared staging rows, nonce 41 recovered the
exact retained proof on the fast path. Nonce 75 reserved **34,084**
slots for one SeedA bucket with **34,048** slots available. There were
**36 excess reservations**, including any padding, so this is a capacity
measurement and does not count exact dropped edges. The fast attempt
stopped after producing the SeedA counters. V2 completed that same graph
with 123,997 survivors after 128 passes and no proof, matching the
standalone V2 reference run. Nonce 168 had one bucket at 34,064 slots,
16 over capacity. There were no shared staging flags in either population.

The separate 0–95 bucket trace recorded 4,096 counters per stage and
graph. Each percentile below is the median of that percentile across
the traced graphs. Max is the largest bucket seen anywhere in the trace.
Seed figures include padding. R0 has two independent output regions.
The nonce-75 fault stopped before SeedB, so the later columns cover
95 graphs. The instrumented run also matched the uninstrumented run's
tail counts and proof sets for all 96 jobs.

| Stage | Capacity per bucket | P50 | P95 | P99 | Max |
| --- | ---: | ---: | ---: | ---: | ---: |
| SeedA | 34,048 | 33,152 | 33,452 | 33,576 | **34,084** |
| SeedB | 34,048 | 32,960 | 33,260 | 33,384 | 33,880 |
| R0 region 0 | 11,264 | 10,357 | 10,524 | 10,594 | 10,865 |
| R0 region 1 | 11,264 | 10,356 | 10,524 | 10,594 | 10,860 |
| R1 | 11,264 | 9,705 | 9,901 | 9,982 | 10,282 |
| R2 | 8,512 | 5,743 | 5,902 | 5,969 | 6,205 |
| R3 | 5,632 | 3,825 | 3,959 | 4,016 | 4,218 |
| R49 | 5,632 | 47 | 64 | 71 | 110 |

- A variable-width layout can assign storage from a count and prefix sum
  for each graph, but the fixed-stride producer, vector flushes and
  overlap-safe SeedB addressing would all need to consume the new
  offsets. Measuring the previous nonce's buckets cannot guarantee
  capacity for the next independent graph. A uniform extra 256 slots
  per SeedA bucket would cost 8 MiB in the arena before other layout
  changes and would still require a bound and exact retry.
- An exceptional-bucket spill could preserve small excess runs in a
  bounded side buffer tagged by bucket. SeedB would have to merge spill
  records including multiplicities before Round 0 degree classification.
  The spill would need its own overflow status. Replaying only the
  overflowed last write cannot restore an overwritten vector or
  recover exact graph contents.
- The chosen whole-graph V2 fallback works on any detected stage or
  host exception without changing arena geometry, ordering or the
  common graph path. It also provides an exact action for ambiguous
  recovery and candidate limits. Its measured allocation, execution
  and cleanup time is included in throughput.

## Reproduce

Build on Windows x64 with the existing MSVC, CMake and CUDA toolchain on
PATH. Check out extended TARI.Miner at
`5c46f20dcc85ecd60a3e4187773373504f3e2ed3` and retain its notices.
Set `TARI_SOURCE` to that checkout, and run from the TST tree:

```bat
git -C "%TARI_SOURCE%" apply "%CD%\research\x10\x10-guards.patch"
git -C "%TARI_SOURCE%" apply "%CD%\research\x10\x10-exact.patch"
call research\x10\build_sm86.cmd "%TARI_SOURCE%" build-x10
build-x10\tst_x10_swap.exe 41 1 --profile-buckets
build-x10\tst_x10_swap.exe 75 1 --profile-buckets
build-x10\tst_x10_swap.exe 0 96
build-x10\tst_x10_swap.exe 96 128
```

The flag `--profile-buckets` adds host copies of the untouched counters
at stage boundaries and should be omitted for timed comparisons. The
second seed snapshot describes reserved record slots and the trim
snapshots describe edge records. Each invocation accepts at most 128
consecutive nonces in the Swap uint32 search range. Run with an attended
watchdog and sensor bounds. For the reference comparison, use
`tst-cuda-solve --run --allow-full-size --v2 --pipelined-tail --edge-bits 29 --seed 0 --memory-bytes 8589934592 --work-steps 300000000000 --max-solutions 64 --timeout-ms 55000`
and the same `--nonce` and `--graphs` values. Reference CPU-tail
pipelining uses the accepted single GPU workspace.

The focused host check can run without CUDA after patching the source.
It exercises a specific old compressor alias, sparse reuse, full-table
behavior, a zero endpoint pair in a 32-cycle, parallel edge ordinals
and the DFS stop. For example, from a shell with a C++20 compiler:

```sh
c++ -std=c++20 -I"$TARI_SOURCE" -I"$TARI_SOURCE/third_party/cuckoo/src/cuckaroo" \
    research/x10/check_host.cpp -o x10-check-host
./x10-check-host
```

Upstream notices stay with the pinned checkout. See the
[source admission](UPSTREAM.md#x101-standalone-nvidia-solver-source).
