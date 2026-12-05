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
