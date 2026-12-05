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

The host checks passed for slot isolation, recovery ownership, FIFO, final
drain, cancellation, and whole-graph retries after trim, CPU or recovery
faults. The same checks passed with ASan and UBSan. The existing receipt
validator reproduced X10.2's 224-graph parity from the retained logs.
Atlas was offline and the local host had no NVIDIA device or Windows CUDA
toolchain. Native build, X10.3 population parity and all performance
measurements remain pending. The historical mainnet fixture gate remains open.

## Native validation pending

Use the pinned source and build instructions in [X10.2](X10-EXACT.md).
Apply the additional patch after the guard and exact patches, then rebuild
with the existing script.

```bat
git -C "%TARI_SOURCE%" apply "%CD%\research\x10\x10-async.patch"
call research\x10\build_sm86.cmd "%TARI_SOURCE%" build-x10
```

Under the existing X10.2 sensor supervisor, run seed-0 batches `0 96` and
`96 128` in asynchronous mode and with `--serial`. Compare every completion
and exact proof set with the retained V2 ledger and check both known retries
against the V2 survivor counts. The `graph`, `proof` and `retry` records
retain the existing format for the receipt validator. Graph time is latency
from preparation to publication. The `steady` line measures throughput
between the first and last completion, including retries in that interval.
Use the process window for complete throughput, board energy, mean power
and peak VRAM. The complete throughput target is 6.5–7.5 graphs/s.

The `tail` line gives nonce, overlapping seconds between CPU search and the
next trim/transfer, and seconds spent joining that CPU worker. These wall
clocks measure concurrent stage service. Kernel-level occupancy requires
a CUDA trace. Compare overlap and join time before considering any further
scheduling changes.
