# Independent Vega 64 fan control

Phase 3C.2 explicitly authorizes completing independent fan management for the
mining-development Vega 64. The existing fan service was verified to select only
the Frontier Edition; it was left unchanged. New project components are
`tools/amd_fan_control.py` and `services/tst-amd-fan@.service`.

The controller validates an exact canonical PCI identity and accepts only AMD
`1002:687f`. Frontier Edition `1002:6863` is rejected before writes. It discovers
hwmon by device identity and requires labelled edge, junction and memory sensors.
It changes only `pwm1`/`pwm1_enable`: clocks, voltage, power limits, vendor thermal
thresholds and inference services are untouched. A per-device lock prevents
multiple instances from owning the same fan; pre-existing manual ownership is
refused. No installation, startup, restart or test starts a solver.

PWM is bounded to 40–100%. The curve uses the maximum of edge, junction-minus-15
and memory-minus-5 Celsius: 40% through effective 40 C, 55% at 50 C, 70% at 60 C,
85% at 70 C and 100% at 75 C. Increases are immediate; decreases are limited to
about three percentage points per second. Invalid sensors, a missing/stalled
fan tachometer, or temperatures within 5 C of vendor critical limits demand 100%
and publish unhealthy status. The service is independent of the solver process.

The supervised solver requires a healthy controller heartbeat no older than
three seconds, matching PCI identity, manual fan mode, and a live tachometer of
at least 400 RPM. Failures stop only that supervised GPU command. It still uses
read-only sensors, duration bounds and independent thermal stops. Observed
vendor critical limits were edge/junction/memory **85/105/95 C**, with emergency
limits **90/110/100 C**. The supervisor stops at **80/85/85 C**. Vendor limits were
not changed; physical emergency trips were not deliberately triggered.

## PWM readback on Vega10

On AMDGPU Vega10 (`1002:687f`, Linux 7.0) `pwm1` reads back the live FDO duty
register rescaled through `FMAX_DUTY100`, not the written value. Measured on
Deneb's card: writes of 110, 128, 179, 230, 200 and 140 read back as 109, 126,
177, 228, 198 and 139; 102, 153, 204 and 255 round-trip exactly. The original
strict equality check therefore raised `PWM readback mismatch` whenever the
curve requested anything above 40%, so the controller crash-looped, falling back
to firmware mode and restarting each time, exactly when extra cooling was needed.

The controller now accepts a readback within 3 counts. A larger difference is
published as an unhealthy fault and forces 100% on the next cycle. After 5
consecutive mismatches it exits, which restores firmware automatic mode.
`StartLimitBurst=10` per 600 s keeps a persistently failing controller stopped
in firmware mode instead of flapping. The status file also publishes
`controller`, `mode`, `pwm_readback` and `target_pct` for fleet telemetry.

Phase 3E.3 confirmed the diagnosis on the same card. Ten strict-equality exits
between 05:35 and 05:44 UTC each dropped the fan to firmware mode. After the
hash-matched correction was installed, no readback-mismatch exit occurred. A
supervised 32-nonce population in each solver mode drove the curve from 40% to
47% PWM (102→120) and 2,737 RPM without a restart, readback fault or thermal stop;
the maximum labelled temperatures were 45/53/48 C (edge/junction/memory), well
below the unchanged vendor and supervisor limits. Three startup retries at boot
were hwmon-registration races that failed closed before taking ownership, not
readback faults. [Sanitized diagnosis](../benchmarks/phase3e3-fan-pwm-diagnosis.json).

## Authorized installation and restoration

This phase installed and enabled one new systemd instance on the verified
Vega 64. Existing Vega, inference and Frontier fan services were not edited or
restarted. No package installation or remote internet access was used.
For an explicitly authorized installation elsewhere, set `TST_GPU_PCI` to the
independently verified development GPU PCI address, then install these exact
project files:

```sh
sudo install -d /usr/local/lib/tst-miner
sudo install -m 644 tools/amd_fan_control.py /usr/local/lib/tst-miner/
sudo install -m 644 services/tst-amd-fan@.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now "tst-amd-fan@${TST_GPU_PCI}.service"
```

The status file is `/run/tst-amd-fan/${TST_GPU_PCI}.json`. Stopping the instance
restores the original PWM and firmware automatic mode. `ExecStopPost` also
restores firmware mode after abnormal process termination, guarded by an ownership
record created only after this controller accepts the device. A refused startup
never overrides another manual controller. To return to firmware
fan management and disable this controller:

```sh
sudo systemctl disable --now "tst-amd-fan@${TST_GPU_PCI}.service"
```

Native validation confirmed fan response from roughly **706 to 2,375 RPM** at
40%, mode **2** after stop, and healthy mode **1** after restart. All six benchmark
arms had PWM 102/255 and approximately 2,360–2,380 RPM, with fresh health checks
throughout. The original Frontier inference process and fan service remained
active. The installed script and service hashes matched repository source.

Six CPU-only policy tests cover bounds/label validation, Frontier rejection,
atomic status publication and supervisor rejection of stale, unhealthy, wrong
identity, lost ownership and stalled-fan states. The Linux CTest entry never
writes hardware. [Safety receipt](../benchmarks/phase3c2-thermal-safety.json).
