# AMD GPU-resident active tail — Phase 3F.2

`--active-tail` keeps passes 8 onward on the GPU in a persistent OpenCL 2.0
kernel. Passes 0–7 use the regular OpenCL 1.2 program. The Phase 3F.1
projection of **0.10–0.12 seconds was time saved per complete graph**.

The accepted comparison configuration uses batched early trim, hash batching,
kernel efficiency, pipelining, shard indexing and deferred recovery. Compact
edges are disabled. The historical mainnet fixture gate remains **OPEN**.

## Execution and bounds

The existing bucket planes and capacity checks apply through the tail. Each
work-group classifies a bucket's local endpoints and emits the edges with degree
at least two. The first successful append records the destination bucket in
the next pass's list. Two lists alternate, and the counts for consumed buckets
are cleared before the planes swap. The host preserves the orientation of the
last completed pass for gather and recovery.

For full graphs the initial launch uses 448 work-groups on the measured 56-CU
Vega10 with Rusticl. Graphs with fewer than 32 buckets use one work-group. During
integration, two work-groups produced intermittent population mismatches at
15 bits. The single-group path passed the reduced differential. Multi-group
results reported here apply to the screened full-size configuration.

Each device barrier has a fresh arrival count and a state that transitions
once from collecting to released or aborted. The arrival chain and terminal
state use device-scope atomics. Work-group barriers share each decision with
all lanes. Work-item fences order global memory across the rendezvous. The
entry wait is bounded to 1,048,576 polls and each in-tail wait to 262,144 polls.
An entry timeout can retry with half the groups because no endpoint data has
been written. An in-tail timeout, overflow or population error discards the
graph. The OpenCL scheduler must allow the persistent groups to reside
together for the launch to complete.

The steady path uses two fills, one trim dispatch and one blocking read at the
handoff. Scratch and bucket lists add 265,096 device bytes at full size. The
kernel stops at the configured pass limit, at an empty population, or after
two consecutive passes remove zero edges. The host limits the launch to the
remaining work budget and checks cancellation at the blocking checkpoint.
The ten-bit stability fixture stops on the 29th pass. The paired control
accounts for both passes in its last submitted pair and reports 30, with the
same survivor multiset.

This experimental flag requires batched execution, supports up to 64 rounds,
and excludes compact records, split trim and the bounded pass prototype.

## Complete-graph gate

All three alternating pairs used synthetic nonce 40 as warmup and measured
nonces 41 and 42 with event profiling disabled. The candidate cleared the
10% throughput gate in every pair.

| Pair | Deferred control, graphs/s | Active tail, graphs/s | Change |
| --- | ---: | ---: | ---: |
| 1 | 1.168614 | 1.368468 | +17.10% |
| 2 | 1.165722 | 1.328364 | +13.95% |
| 3 | 1.168417 | 1.374088 | +17.60% |

Median throughput rose from **1.168417 to 1.368468 graphs/s (+17.12%)**.
Median complete-graph time fell from 0.855859 to 0.730744 seconds, saving
0.125115 seconds (14.62%). Mean trim time within each measured arm was
0.431–0.432 seconds for control and 0.331–0.333 seconds with the tail.

## Exactness and recovery

Reduced 10-, 12-, 15-, 16- and 17-bit survivor records matched the independent
CPU peel. The reduced tests covered the work limit, in-flight cancellation,
workspace reuse and checked overflow. Full-size nonce 41 matched all 132,054
saved control records, including edge IDs. The saved record stream has
SHA-256 `67acc1002a7db94fa08f398205abe39bd027e8db0920157b8f6aafd1430f3177`.
The known 32-edge proof passed the official Swap verifier, including on the
deferred recovery path. Nonces 40 and 42 completed through deferred search
with zero candidates and zero targeted ID sweeps.

In the profiled full eager validation, trim dispatches fell from 128 to 9,
total kernel dispatches from 261 to 142, blocking reads from 138 to 79, and
status copies from 248 to 128. Cancellation at the tail enqueue returned in
0.076866 seconds, and the same workspace produced the expected proof on reuse.

## Safety incident

On 2026-12-05 at 17:09:01 UTC, the first standalone tail launch caused a
compute-ring timeout on the development Vega. The GPU ring reset succeeded.
At 17:09:06 UTC, the node safety monitor stopped the separate inference
service with exit 76. The service remains failed and needs operator attention.
The original barrier used a volatile polling load and let a group time out
locally while other groups could advance. Stale reads are a plausible
contributor. The later bounded rendezvous probes qualify the revised
protocol on the development device.

The final tests used the independent fan controller and the repository
supervisor. Host safety settings and offline isolation were kept in place.

## Standalone screen and population

The final standalone screen ran synthetic nonce 41 with six grid sizes from
168 to 448 work-groups. Every grid matched the 120 control removal counts
and the sorted endpoint-pair multiset. At 448 groups the tail stage took
0.077303 seconds wall time, with 0.074089 seconds in the kernel. The
standalone control's tail stage took 0.375938 seconds. The paired
complete-graph gate above measures the integrated effect.

The 40–71 population matched survivor and solution counts at each nonce.
Both arms found one proof each at 41, 43 and 52. Excluding each arm's first
graph, throughput was 1.267188 graphs/s for control and 1.455814 graphs/s
with active tail. The active arm peaked at 45/53/49 °C for edge, junction
and memory, with 7,898,189,824 bytes of sampled peak VRAM.

## Reproduction

Use the PCI identity of the supervised development Vega in `$pci`.

```sh
python3 tools/opencl_compare.py --run --pci-bus "$pci" --active-tail --output paired.json
python3 tools/opencl_deferred_population.py --run --pci-bus "$pci" --active-tail \
  --nonce-start 40 --graphs 32 --chunk-graphs 32 --output population.json
```
