#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
"""Explicit bounded offline GPU command with read-only Linux AMD sensor checks.

Usage: python3 tools/opencl_supervise.py --pci-bus <verified-bdf> --seconds 180 -- COMMAND
No clocks, fans, power limits, services or network settings are changed.
"""
import argparse
import glob
import json
import os
from pathlib import Path
import signal
import statistics
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pci-bus', required=True)
    parser.add_argument('--seconds', type=float, default=180)
    parser.add_argument('--thermal-c', type=float, default=85)
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    device = Path('/sys/bus/pci/devices') / args.pci_bus
    if device.parent != Path('/sys/bus/pci/devices') or not device.is_dir():
        parser.error('PCI identity must resolve to a local PCI device')
    if (device / 'vendor').read_text().strip() != '0x1002' or (device / 'device').read_text().strip() != '0x687f':
        parser.error('this provisional supervisor permits only the dedicated Vega 56/64 PCI device')
    if not 0 < args.seconds <= 300 or not 0 < args.thermal_c <= 85:
        parser.error('duration must be 0..300 seconds and thermal stop at most 85 C')
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command:
        parser.error('explicit command required')
    sensors = sorted(glob.glob(str(device / 'hwmon/hwmon*/temp*_input')))
    if not sensors:
        parser.error('no temperature sensors available')
    limits = []
    for sensor in sensors:
        critical = Path(sensor.replace('_input', '_crit'))
        limits.append(min(args.thermal_c * 1000, int(critical.read_text()) - 5000)
                      if critical.exists() else args.thermal_c * 1000)
    power = glob.glob(str(device / 'hwmon/hwmon*/power1_input'))
    vram = device / 'mem_info_vram_used'
    temperatures, powers, vrams = [], [], []
    def sample():
        values = [int(Path(p).read_text()) for p in sensors]
        temperatures.append(max(values) / 1000)
        if power:
            powers.append((time.monotonic(), int(Path(power[0]).read_text()) / 1e6))
        vrams.append(int(vram.read_text()))
        if any(v <= 0 or v >= limit for v, limit in zip(values, limits)):
            raise RuntimeError('thermal stop or invalid temperature sensor')
    sample()  # fail closed before launching
    start = time.monotonic()
    child = subprocess.Popen(command, start_new_session=True)
    reason = None
    try:
        while child.poll() is None:
            sample()
            if time.monotonic() - start >= args.seconds:
                raise RuntimeError('duration limit')
            time.sleep(0.2)
    except (OSError, ValueError, RuntimeError, KeyboardInterrupt) as error:
        reason = str(error) or 'interrupted'
        os.killpg(child.pid, signal.SIGINT)
        try:
            child.wait(timeout=15)
        except subprocess.TimeoutExpired:
            os.killpg(child.pid, signal.SIGKILL)
            child.wait()
    elapsed = time.monotonic() - start
    energy = sum((b[0]-a[0]) * (a[1]+b[1])/2 for a, b in zip(powers, powers[1:]))
    print(json.dumps(dict(exit_code=child.returncode, stop_reason=reason, wall_seconds=elapsed,
                         peak_vram_bytes=max(vrams), max_temperature_c=max(temperatures),
                         power_sensor='GPU hwmon power1_input' if powers else None,
                         mean_sampled_power_w=statistics.fmean(p for _, p in powers) if powers else None,
                         sampled_energy_j=energy if len(powers)>1 else None,
                         samples=len(vrams), interval_seconds=0.2)), flush=True)
    return 3 if reason else child.returncode


if __name__ == '__main__':
    raise SystemExit(main())
