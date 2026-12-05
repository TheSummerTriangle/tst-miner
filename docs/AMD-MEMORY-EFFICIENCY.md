# AMD memory efficiency — Phase 3D.2

Recovery tags shortened the recovery stage in all three matched pairs. Complete
graph throughput moved **+0.21%, +0.76%, −1.03%** across the pairs. The median
rose from **0.987532 to 0.991142 graphs/s (+0.37%)**, too small and inconsistent
to establish an end-to-end gain. The branch retains the measurements and the
accepted Phase 3D.1 solver.

## Experiment

The existing Phase 3D.1 diagnostics measured 0.324985 s of trimming and
0.207315 s of recovery kernel execution on nonce 41. Trimming reads each bucket
for classification and filtering. The 29-bit endpoints already fit in a
naturally aligned eight-byte record. Omitting the 15 bits implied by the source
bucket still leaves 43 bits per edge. Packing those bits across words would
change the hottest loads, scattered appends and bucket strides. AMD's Vega 10
has a 4 MB L2 shared by the compute units and two HBM2 stacks. A source-level
load reduction alone cannot establish an HBM traffic reduction.
[Phase 3D.1 profiles](AMD-SHARD-INDEXING.md) · [AMD Vega 10 architecture](https://old.hotchips.org/wp-content/uploads/hc_archives/hc29/HC29.21-Monday-Pub/HC29.21.10-GPU-Gaming-Graphics/HC29.21.120-Radeon-Vega10-Mantor-AMD-f1.pdf)

The single experiment put an 11-bit hash tag in each existing 32-bit recovery
table entry. The table uses up to 21 low hash bits to choose the starting slot.
The tag uses bits 21–31 of that same hash, stored in entry bits 20–30 beside
the 20-bit tail index. The high entry bit stays clear so all-ones remains the
empty sentinel. A mismatching tag skips an indirect endpoint load. A matching
tag triggers full endpoint comparison, including during duplicate insertion.
Probe order, allocation, endpoint layout, capacities and work windows stay the
same. The prototype was original project code around the admitted kernel and
used no new upstream source or dependencies.

## Three matched pairs

Both arms used the same executable, stock auto policy and independent fan
protection. The control used `--batched --early-trim --hash-batch
--kernel-efficiency --pipeline --shard-indexing`. The experiment added
`--recovery-tags`. Each arm warmed nonce 40 and timed nonces 41 and 42 with
persistent resources and event profiling disabled. The complete graph window
includes CPU recovery and proof verification. All 18 attempts completed.

| Pair order | Control graphs/s | Tagged graphs/s | Change | Control / tagged recovery wall s | Control / tagged whole-arm mean PPT W |
| --- | ---: | ---: | ---: | ---: | ---: |
| Control / tagged | 0.987532 | 0.989590 | +0.21% | 0.206105 / 0.192248 | 86.24 / 80.17 |
| Tagged / control | 0.983693 | 0.991142 | +0.76% | 0.201532 / 0.197389 | 82.83 / 80.17 |
| Control / tagged | 1.002603 | 0.992247 | −1.03% | 0.203993 / 0.194753 | 85.35 / 85.47 |

Median recovery wall time fell **4.53%**. The separate correctness profiles
measured 0.216527 versus 0.209766 s of recovery kernel execution. Both arms
allocated **7,791,706,120** device payload bytes and peaked at about **7.35 GiB**
sampled VRAM. PPT is the reported sensor label. It includes startup, warmup and
teardown, so these samples cannot establish energy per graph. Physical memory
traffic was unmeasured.

## Validation

- The tagged path passed 126 reduced assertions covering CPU parity, overflow,
  work limits, cancellation and reuse. Six native and eight SDK-disabled
  focused CTests passed.
- The control passed 43 full assertions and the tagged path passed 63. All
  132,054 nonce-41 survivor IDs and endpoints matched the accepted SHA-256
  `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
  The unchanged official Swap verifier accepted the known 32-edge proof.
- Densest-pass cancellation returned in 0.128917 s and late paired cancellation
  in 0.009268 s. Both recovered the exact survivor and proof sets on reuse under
  the existing one-second validation gate.
- Peak temperatures were 35/43/39 °C (edge/junction/memory). Frontier inference
  and fan services kept their original process identities, the target had no
  IPv4 or IPv6 default route, and idle VRAM returned to 8,355,840 bytes. GPU
  settings were untouched. The historical mainnet fixture gate remains **OPEN**.

[Sanitized benchmark and validation receipt](../benchmarks/phase3d2-opencl-memory-efficiency.json).
