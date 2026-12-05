# AMD computational architecture — Phase 3E.1

The NVIDIA V2.2 two-pass streaming SipHash technique is **not transferable at the
required scale** to the Vega 64. A persisted block-final variant improved
generation and recovery, but complete-graph throughput rose only **+2.63%
median** across three alternating pairs, below the 5% gate. The prototype was
removed; the accepted Phase 3D.1 control and **1.00808 graphs/s** baseline are
unchanged. The historical mainnet fixture gate remains **OPEN**.

## Question and findings

The current OpenCL hash kernels keep a 64-output chained-hash block in a
**528-byte private array per thread**. NVIDIA V2.2 (`51f1d73`) eliminated its
64-entry register array by advancing the chain twice: pass 1 captures the final
XOR correction, pass 2 recomputes each edge and appends it, raising SM 8.6
occupancy from one to six blocks/SM and improving complete-graph throughput
4.17%.

AMD already implements the same **chained-hash semantics** (`block()` stores 64
outputs, then XORs outputs 0–62 with output 63, leaving output 63 unchanged), but
the array lives in **scratch**, not in the register file. The compiler spills it
deliberately: the retained kernel keeps enough VGPRs for occupancy instead of
holding 128 extra hash registers. The Phase 3C.3 replay prototype (the direct
NVIDIA transfer) measured generation 0.587159 → 0.562335 s but recovery
0.551292 → 0.669721 s, because interleaving a second serial chain with dependent
probe loads reduced memory-level parallelism. It was rejected.

## Static resources

Per-kernel gfx900 OpenCL C 1.2 compiles at `-O2` (compiler ceilings, not measured
runtime occupancy; runtime ACO counters were not available):

| Kernel | VGPR | SGPR | Private bytes/thread | LDS |
| --- | ---: | ---: | ---: | ---: |
| Control generate | 94 | 88 | 528 | 0 |
| Final-table generate | 123 | 100 | 0 | 0 |
| Control recover | 91 | 100 | 528 | 0 |
| Final-table recover | 107 | 100 | 0 | 0 |

Removing the private array raised LLVM register use because spilled values moved
back into VGPRs. Unlike NVIDIA's register-array case, eliminating scratch did not
unlock a new occupancy tier in the compiler ceiling.

## Bounded experiment

One prototype addressed the recovery regression of the earlier replay:

- Generation streams each block twice. Pass 1 advances the chain to the final
  output and persists it to a **64 MiB device table** (8 bytes per 64 edges).
  Pass 2 recomputes the chain, applies the persisted final to outputs 0–62 and
  appends, with no per-thread hash array.
- Recovery loads the persisted final and performs **one** chain replay per block,
  applying the XOR correction and probing immediately. It pays no extra SipHash
  pass and keeps no private hash array.

Chained state, rotation 21, the final-output XOR exception, masks, edge IDs,
probe order, capacities and overflow/cancellation behavior are unchanged. The
option required all accepted execution flags and added 67,108,864 device bytes
at 29 bits.

## Three alternating pairs

Same executable, dedicated Vega 64 (reported 56 CU, 8 GiB), Rusticl/radeonsi,
stock hardware controls and independent fan protection. Each arm warms nonce 40
and measures 41/42 with persistent resources; order is A/B, B/A, A/B. Event
profiling is disabled and timing includes CPU cycle recovery and verification.
All **18 graph attempts complete**.

| Pair order | Control graphs/s | Final-table graphs/s | Paired change |
| --- | ---: | ---: | ---: |
| control / final-table | 0.981980 | 1.019321 | +3.80% |
| final-table / control | 1.017952 | 0.991878 | +2.63% |
| control / final-table | 1.003743 | 1.004442 | +0.07% |

Median throughput rises **0.991878 → 1.017952 graphs/s (+2.63%)**; the median
paired change is **+2.63%** and all three pairs improve, but the smallest is
within noise. Median stage changes:

| Stage | Control s | Final-table s | Change |
| --- | ---: | ---: | ---: |
| Generation | 0.278990 | 0.258109 | −7.48% |
| Trimming | 0.430453 | 0.432351 | +0.44% |
| GPU recovery | 0.206273 | 0.201243 | −2.44% |
| CPU recovery | 0.101926 | 0.100691 | −1.21% |

The mechanism is real: removing scratch from generation saves more than the
added replay costs, and the persisted final avoids the earlier recovery penalty.
It does not reach 5% because trimming (`0.43 s`, about 43% of the graph) is
untouched, and the remaining hash costs are scattered appends and probe latency,
not private-array traffic. Storing the final adds device memory and does not
remove either dependency. No bounded change in this axis has a credible path to
the missing ~24 ms without altering trimming/scatter or the memory budget.

## Validation and decision

- **129 reduced native assertions** passed at bits 10/12/15/16/17 with exact CPU
  survivor/proof parity, overflow, cancellation and reuse.
- Every screen graph completed with **132,054** nonce-41 and **122,091** nonce-42
  survivors, matching control in every arm; the official Swap verifier accepted
  the recovered nonce-41 proof.
- Peak VRAM was **7,896,363,008 bytes**; maximum labelled temperatures were
  **34/42/37 °C** and the independent fan held **2358–2378 rpm**. Idle VRAM
  returned to 8,355,840 bytes.
- Full-size exact-survivor differential and extended qualification were not run
  because the screen missed the 5% gate. The prototype was removed. No vendor
  protection, hardware setting, Frontier inference, main merge, NVIDIA worktree
  or live mining path was changed.

The architectural limitation is the AMD private-memory design: scratch does not
consume the VGPR budget, so removing it buys less than on NVIDIA, while the
serial chain/probe dependency prevents free recomputation in recovery. The
generation/recovery duplication cannot be removed without carrying edge IDs or
all 64 hashes, which would exceed the 8 GiB device budget at 29 bits.

[Sanitized screen, stage medians and static resources](../benchmarks/phase3e1-opencl-hash-finals-screen.json).
Historical mainnet fixture and live interoperability gates remain open.
