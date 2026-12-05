# X10.3 asynchronous single-arena research

Accepted reference `06828f8` completed 224/224 graphs with exact V2 proof-set
parity at 5.032 graphs/s, 253.0 W, 0.01989 graphs/J, and 7,888 MiB peak VRAM.
SeedA overflowed at nonces 75 and 168. Both completed through V2, for a
0.89% fallback rate. [X10.2 receipt](../benchmarks/x10-exact.json)

X10.3 uses the CUDA V2 pipelined-tail pattern. One bounded CPU worker searches
the previous graph after its survivor transfer, and the GPU owner trims the
next graph into the other host buffer. Each result retains its job, nonce,
SipHash keys and copied candidate endpoints. The GPU owner performs recovery
and publishes in FIFO order. Before switching to V2 it drains any outstanding
search, then releases the fast arena. The second survivor buffer uses up to
8 MiB of host memory with the same pinning and pageable fallback as the first.
The GPU allocation layout is unchanged.

## Native results

Native Release build from `0b4076b`, Windows and RTX 3080 12 GiB with driver
621.01, CUDA 13.5.37, and MSVC 19.52.37029. Both binaries ran the same seed-0
population in batches 0–95 and 96–223. The run order was X10.2 then X10.3
for the first batch and X10.3 then X10.2 for the second.
[Measurement receipt](../benchmarks/x10-async.json)

| Solver | Complete graphs/s | Mean board W | Graphs/J | Peak VRAM MiB | Fallbacks |
| --- | ---: | ---: | ---: | ---: | ---: |
| X10.2 | 5.025 | 252.3 | 0.01992 | 7,888 | 2/224 |
| X10.3 | **7.099** | 301.6 | **0.02354** | 7,888 | 2/224 |

X10.3 met the 6.5–7.5 complete graphs/s target. Throughput improved by 41.3%
and graphs/J by 18.2% on the native rerun. Steady throughput was 7.304 graphs/s.
Complete throughput and board energy use the process lifetime, including
startup, retries and cleanup. Steady throughput uses the interval between
first and last completion in each batch and includes retries in that interval.
Peak temperature was 47.94 °C on X10.3. VRAM returned to 0 MiB after each run.

The fast attempts averaged 130.2–130.3 ms for GPU trimming and transfer,
59.4–61.6 ms for CPU search, and 0.39–0.52 ms for recovery and verification
averaged across graphs. The CPU search spent **12.637 of 13.468 seconds
(93.8%)** inside the next GPU trim and transfer interval. Total worker join
time was 0.174 seconds. The overlap uses a common host clock across both
stages. It measures concurrent stage service, with kernel occupancy
unmeasured.

Both solvers completed all 224 nonces in FIFO order with identical survivor
counts and exact proof sets. The pinned official Swap verifier accepted all
six X10.3 proofs. The SeedA overflows at 75 and 168 each completed through V2
with 123,997 and 131,401 survivors, respectively. Short runs ending at
nonces 43, 75 and 168 also completed. A 1,300 ms cancellation published only
nonces 40–45. An 850 ms cancellation during the nonce-75 V2 retry published
only nonce 74. Both cancelled processes exited with code 1, omitted the
completion summary, and returned VRAM to 0 MiB. The historical mainnet
fixture gate remains open.

## Reproduce

Use the pinned source and build instructions in [X10.2](X10-EXACT.md).
Apply the additional patch after the guard and exact patches, then rebuild
with the existing script.

```bat
git -C "%TARI_SOURCE%" apply "%CD%\research\x10\x10-async.patch"
call research\x10\build_sm86.cmd "%TARI_SOURCE%" build-x10
```

Under the existing X10.2 sensor supervisor, run `0 96` and `96 128`
with each binary and compare the `graph`, `proof` and `retry` records.
Graph time is latency from preparation to publication. The `tail` line
gives nonce, overlapping seconds between CPU search and the next trim and
transfer, and seconds spent joining that worker.
