# Benchmark artifacts

The Phase 1B offline harness reports reduced-graph execution time, completed GPS,
accounted workspace bytes and optional Linux process peak RSS. The actual bounded
64-graph/10-bit discovery run is retained in [phase1b-smoke.json](phase1b-smoke.json).
It is a correctness/measurement smoke, not a mining performance baseline. It
carries no power, energy, full-size throughput or cross-miner claim.

See [CPU-SOLVER.md](../docs/CPU-SOLVER.md) for measurement boundaries and
[the methodology](../docs/BENCHMARKS.md) before future comparisons. Keep raw private
host information and credentials outside public artifacts.

[phase2b4-synthetic-positive.txt](phase2b4-synthetic-positive.txt) is a full-size
synthetic CUDA recovery (seed 0, nonce 41), independently verified against official
Swap code. It is **not** the historical mainnet fixture. Provenance, limits and
persistent-resource measurements: [CUDA-PERSISTENT.md](../docs/CUDA-PERSISTENT.md).

[phase3e2-opencl-deferred-recovery.json](phase3e2-opencl-deferred-recovery.json),
[phase3e2-deferred-population-40-47.json](phase3e2-deferred-population-40-47.json)
and [phase3e2-opencl-deferred-recovery-summary.json](phase3e2-opencl-deferred-recovery-summary.json)
retain the Phase 3E.2 paired throughput screen, bounded population and sanitized
summary. The population window includes known solution nonces 41 and 43; it is not
a base-rate estimate. PPT is sampled sensor data, not board power.

[phase3e3-opencl-compact-paired.json](phase3e3-opencl-compact-paired.json),
[phase3e3-compact-population-40-71.json](phase3e3-compact-population-40-71.json),
[phase3e3-opencl-compact-summary.json](phase3e3-opencl-compact-summary.json) and
[phase3e3-fan-pwm-diagnosis.json](phase3e3-fan-pwm-diagnosis.json) retain the
Phase 3E.3 compact-record prototype, three paired complete-graph screens, a
32-nonce yield differential, the exact survivor/payload validation and the fan
PWM-readback diagnosis. The compact path is exact and 1.812 GiB smaller but
28–30% slower; the accepted deferred control is unchanged. PPT is sampled sensor
data, not board power.

[phase3e4-opencl-generation-decomposition.json](phase3e4-opencl-generation-decomposition.json)
retains the Phase 3E.4 generation decomposition. Atomic reservation is 3.03% of
generation and 0.66% of a complete graph, so hierarchical staged generation and
atomic-reservation optimisation are recorded as no-go. The probe did not modify
the solver or kernels.

[phase3f1-adaptive-reduction-probes.json](phase3f1-adaptive-reduction-probes.json)
retains the Phase 3F.1 bounded probes: host-CPU 2-core peel at 3.3–4.1 M edges/s
and random 8-byte gather at 21.8 GB/s (sequential 290.4 GB/s). These falsify
host-CPU completion and a naïve random-gather worklist and motivate a
bucket-local active-tail reducer. The proposal is in
[AMD-ADAPTIVE-REDUCTION.md](../docs/AMD-ADAPTIVE-REDUCTION.md); the probes did
not modify the solver or kernels.

[Phase 3F.2 probes](phase3f2-opencl-active-tail-probes.json),
[paired throughput](phase3f2-opencl-active-tail-paired.json) and
[32-nonce population](phase3f2-opencl-active-tail-population-40-71.json)
record the persistent active tail on the deferred control configuration.
Median complete-graph throughput improved 17.12% with equal survivor and
solution counts across the population. See [AMD-ACTIVE-TAIL.md](../docs/AMD-ACTIVE-TAIL.md).
