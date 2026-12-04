# Phase 2C.1 — competitive baseline

2026-12-03; TST source **b15694d**, documentation-only follow-up. Exact target:
Swap/XWP Cuckaroo29s, 2^29 edges, chained 64-edge SipHash blocks, 32-edge proof.
No optimization or third-party binary execution in this assignment.

## Published competition: targets, not controlled measurements

| GPU / source | Published rate | Published power | Confidence / limits |
| --- | ---: | ---: | --- |
| RTX 3080 Vision OC 10 GB, [review](https://coinblooms.com/rtx-3080-mining-hash-rate-review/) | 15.5 G/s | 350 W | Explicit Swap/cuckaroo29s; stock offsets, 100% limit. Miner/version, graph counters, yield and measurement window absent |
| Same review, adjusted settings | 15 G/s | 260 W | +150/+1500 offsets, 70% limit; informational only, no tuning authorized here |
| RTX 3080, [Minerstat Cuckaroo29S table](https://v2.minerstat.com/algorithm/cuckaroo29s) | 4.895 H/s | 170 W | Algorithm-specific catalog; miner/version, clocks, graph-count meaning and raw evidence absent |
| RTX 3080 Ti, same catalog | 8.089 H/s | 332 W | Same limitations |
| RTX 3090, same catalog | 9.191 H/s | 264 W | Same limitations |
| RTX 2080 Ti, same catalog | 4.88 H/s | 208 W | Same limitations |
| RTX 3070, same catalog | 4.59 H/s | 167 W | Same limitations |

These are **reported units**, not TST-certified completed GPS. No share-rate
conversion or cross-GPU extrapolation is justified. The review's publication date
is December 2023 but its prose describes an early Ampere test; provenance is weak.
Its 10 GB card also differs from our 12 GB card. Catalog figures disagree strongly
with the review and cannot establish a precise speed deficit. Their apparent
rate/power ratios must not be presented as independently measured graphs/J.

Use **5 completed graphs/s as an initial competitive engineering goal**, contingent
on confirming comparator counters/yield, and **10–15 graphs/s as a stretch research
range**, not an acceptance promise. Both are rounded planning judgments from the
above evidence. Generic RTX 3080 “Cuckaroo29” 8.9–9.33 figures, Grin Cuckatoo32,
Cuckarood29, Cuckaroom29 and current Tari CR29 results are excluded. A 42-edge Grin
solver or a similarly named C29 algorithm is not Swap compatibility.

## Solver inventory and offline evaluation

| Candidate | Exact-algorithm / offline finding | Reuse decision |
| --- | --- | --- |
| [Swap Reference Miner](https://github.com/swap-dev/SwapReferenceMiner/tree/bb215d694d45a4312e5420b2acae0c020429f8d7) | Swap-adapted CUDA/OpenCL source; inherited README still describes Grin. [Help](https://github.com/swap-dev/SwapReferenceMiner/blob/bb215d694d45a4312e5420b2acae0c020429f8d7/help.md) documents pool configuration, no standalone offline benchmark switch established | GPLv3 root plus file-specific FAIR MINING notices; exact GPU grant mapping remains unresolved. Do not import legacy fee/network controller |
| [GMiner](https://getswap.eu/#miners) | Official Swap site identifies support, last supported version 2.58. Historical `cuckaroo29s` / `swap` selectors; [current options](https://github.com/develsoftware/GMinerRelease) do not establish a wallet-free offline Swap benchmark | Binary comparator only; no reusable solver source established. Do not assume latest release retains Swap |
| [lolMiner](https://github.com/Lolliedieb/lolMiner-releases/releases/tag/1.06) | 1.06 added Swap `CR29-32`; [documented options](https://github.com/Lolliedieb/lolMiner-releases#usage) include `--benchmark arg`. `--benchmark CR29-32` is the best documented wallet/pool-free candidate, but exact version/device support and absence of outbound attempts remain untested | Closed solver, no source reuse; no binary executed |
| [NBMiner](https://github.com/NebuTech/NBMiner) | Published supported algorithms/options do not establish Swap Cuckaroo29s or an offline Swap mode | No eligible comparator or reusable source established |
| [GrinProMiner](https://github.com/mozkomor/GrinProMiner/releases) | Historical Swap 2.2 Windows asset; no confirmed offline switch. [3.0 release](https://github.com/mozkomor/GrinProMiner/releases/tag/3.0) redirects to GGM3, explicitly excludes Swap | Historical binary comparator only; source grant not established |
| [GGM3](https://github.com/mozkomor/GrinGoldMiner/tree/d850e0c83ba36070ed3414f9dd3b13aca47c5d68) | Released GrinPro improvements; author claims up to 60% over GGM2, not a Swap measurement. Discontinued Cuckarood29, rotation 25/directed partition rules/42 recovery slots. No confirmed standalone offline Swap mode | GPLv3 root does not resolve kernel FAIR MINING mapping. Not a drop-in Swap solver |
| [Tromp Cuckaroo mean CUDA](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/src/cuckaroo/mean.cu) | Standalone main takes header, device, nonce and range (`-h`, `-d`, `-n`, `-r`), no wallet/pool required. Must build Swap proof size/nonce/key semantics explicitly and verify output | Best auditable optimized source foundation; [GPL-2.0-or-later alternative](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/LICENSE.txt) compatible with project GPLv3, already scoped in admission record |

Tromp CPU simple/mean/SIMD solvers are offline references, not demonstrated RTX
3080 competitive measurements. No trustworthy reproducible same-hardware rate
was found for the open source candidates. Retain [existing per-file admission
rules](UPSTREAM.md); this investigation admits no additional code. Any future
binary comparison needs separate authorization and isolation off Atlas; an
option named benchmark alone does not certify network silence or counters.

## Matched TST offline measurement

Existing native Release binary, CUDA 13.5.37/MSVC, Windows, driver 621.01,
RTX 3080 **12 GB**, SM 8.6. Device identity/PCI address checked before launch;
stock dynamic clocks, unchanged 350 W limit and fan policy. Solver binary SHA-256:
`f85d233a53393236b501bb73068e8961fba21394350e57e3134bd27bb4f819e8`.

One sequential default/direct pair, 28 graphs each, seed 0/nonces 0–27:

```text
--run --allow-full-size --edge-bits 29 --seed 0 --nonce 0 --graphs 28
--memory-bytes 8589934592 --work-steps 300000000000 --timeout-ms 60000
```

Direct adds `--endpoint-locality`; persistence/compaction enabled, experimental
counter/old-bucket/profiling flags unset. Existing defaults: 64 rounds/128 passes,
262144 survivor slots and 16 solution slots. No pool or wallet input. Discard
first four graphs for warmup; measure the next 23 (nonces 4–26), excluding final
graph/cleanup. Full generation, trimming and CPU cycle search/recovery included.

| Same-window metric | Persistent default | Direct endpoints |
| --- | ---: | ---: |
| Completed graphs / window seconds | 23 / 28.4123 | 23 / 26.8492 |
| Completed graphs/s | 0.80951 | 0.85664 |
| Average gross board power | 224.27 W | 243.25 W |
| Integrated board energy | 6371.95 J | 6530.98 J |
| Graphs/J | 0.003610 | 0.003522 |
| Sampled peak VRAM, whole process | 6856 MiB | 7882 MiB |
| Maximum GPU temperature, whole process | 41.53°C | 46.06°C |
| Observed core clock, measured window | 2010–2025 MHz | 1965–2025 MHz |

Memory clock was 9351 MHz in both windows. Power is `nvidia-smi power.draw`,
reported board power, not wall power; underlying sensor averaging/update interval
is unknown. Timestamp each query at its monotonic midpoint; request 100 ms sleep
plus query cost (maximum sample gaps 0.235/0.217 s). Linearly interpolate window
endpoints and integrate watts by trapezoids. 172/162 integration points including
endpoints; no missing/invalid queries. No idle subtraction or wall-energy claim.

Graph boundaries use monotonic observations of flushed per-graph JSON: completion
4 to completion 27 (5.3672–33.7795 / 5.0309–31.8801 seconds after process launch).
These are approximate completion boundaries with up to one polling cycle of lag;
energy/GPS alignment uncertainty is roughly 1–2%, not instrument-grade precision.
Solver-internal elapsed sums for the same graphs give 0.81420/0.85646 GPS, a useful
cross-check. Reported GPS and graphs/J above both use the observed wall window.

Direct improves throughput **5.82%**, raises mean power **8.46%**, and reduces
energy efficiency **2.44%** in this pair. Order, thermal history and short duration
prevent a confidence interval or sustained efficiency verdict. This is the scoped
short baseline, not the methodology's future three-by-ten-minute campaign.

Idle VRAM was 0 MiB before each process and after completion; 75-second process-tree
watchdog, 60-second solver timeout, 80°C thermal stop, sensor/fan checks and existing
resource reserve gates retained. Both exit 0, all 56 graphs complete with equal
nonce/work/survivor/pass/candidate summaries, zero candidates, no limit or overflow
status. Equality of counts is not a new exact-survivor proof. Raw stdout/telemetry
and measurement script remain in private test-toolchain receipts. One rejected
CLI invocation used an excessive work bound and completed no graph; corrected to
the existing bound above. Initial script-file launch was blocked by execution
policy; used the existing in-memory script invocation without changing policy.
No GPU fault, tuning or daemon interaction occurred.

## Largest architectural gap and recommendation

The inspected [Tromp mean CUDA implementation](https://github.com/tromp/cuckoo/blob/558528250f981e900e9d1b1d3fd87a741a54e6e5/src/cuckaroo/mean.cu)
seeds directly into endpoint buckets, retains endpoint tuples through alternating
ping-pong rounds, uses shared two-bit degree tables, and filters/rebuckets survivors
in the same round. It overlaps shrinking buffers and recovers original nonces
from endpoint cycles. Its bounded buckets clamp counts/writes; copying that
behavior could lose edges and is unacceptable without explicit overflow handling.

TST retains original endpoints/IDs/alive state; direct locality materializes one
local endpoint plane, rebuilding exact histogram/prefix/scatter each early
partition, then switches to active-ID compaction. Its precision/bounds simplify
correctness but add full-population traffic and host coordination. Prior CLI
receipts show 1177 synchronizations per graph. Closed miners' internal scheduling,
packing and assembly are unknown; do not attribute their rates to guessed kernels.

**Recommend a separately authorized endpoint-bucket pipeline redesign**, beginning
with fused filter/rebucket rounds and shrinking ping-pong endpoint storage, rather
than another degree-counter micro-optimization. Prior [measured direct profile](CUDA-ENDPOINT-LOCALITY.md)
puts prefix/scatter at 488.102 ms across eight early partitions versus 137.245 ms
fused count/filter; this supports attacking repeated movement first. Preserve
fail-closed capacity checks, exact survivor/yield differentials, independent proof
verification and bounded cancellation. Revisit original-ID retention versus
nonce regeneration only with a VRAM/recovery-cost plan. No speedup is predicted
from that profile and no implementation is authorized by this recommendation.

The retained nonce-41 synthetic proof and four sanitizer passes are reused as
receipts; no redundant qualification. **Historical mainnet fixture gate remains
OPEN**. Offline graph completion and synthetic proof verification do not close it.
Atlas remains offline; no live mining, daemon restart, driver/settings/network
changes, merge or infrastructure modifications.
