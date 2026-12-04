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


def validate_fan(pci_bus,hwmon,status_root=Path('/run/tst-amd-fan'),now=None):
    state=json.loads((status_root/(pci_bus+'.json')).read_text())
    age=(time.monotonic() if now is None else now)-state['monotonic']
    rpm=int((hwmon/'fan1_input').read_text())
    if (state['pci_bus']!=pci_bus or not state['healthy'] or not 0<=age<=3 or
        state['fan_rpm']<400 or rpm<400 or int((hwmon/'pwm1_enable').read_text())!=1):
        raise RuntimeError('independent fan controller unhealthy, stale, or ownership/tachometer lost')
    return rpm,int((hwmon/'pwm1').read_text())


def read_activity(device, hwmon):
    """Optional AMDGPU telemetry; missing observations stay null, never zero."""
    def value(path, divisor=1, maximum=None):
        try:
            raw=int(path.read_text())
            return raw/divisor if raw>=0 and (maximum is None or raw<=maximum) else None
        except (OSError, ValueError):
            return None
    return dict(gpu_clock_mhz=value(hwmon/'freq1_input',1e6),
                memory_clock_mhz=value(hwmon/'freq2_input',1e6),
                gpu_busy_percent=value(device/'gpu_busy_percent',maximum=100),
                memory_busy_percent=value(device/'mem_busy_percent',maximum=100))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pci-bus', required=True)
    parser.add_argument('--seconds', type=float, default=180)
    parser.add_argument('--require-fan', action='store_true', help='require fresh independent fan-controller status')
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
    temperatures, powers, vrams, fans, pwms, activity = [], [], [], [], [], []
    sampling_start=time.monotonic()
    labelled={Path(p.replace('_input','_label')).read_text().strip():[] for p in sensors}
    power_labels=glob.glob(str(device/'hwmon/hwmon*/power1_label'))
    power_label=Path(power_labels[0]).read_text().strip() if power_labels else None
    def sample():
        activity.append(dict(elapsed_seconds=time.monotonic()-sampling_start,
                             **read_activity(device,Path(sensors[0]).parent)))
        if args.require_fan:
            rpm,pwm=validate_fan(args.pci_bus,Path(sensors[0]).parent)
            fans.append(rpm);pwms.append(pwm)
        values = [int(Path(p).read_text()) for p in sensors]
        temperatures.append(max(values) / 1000)
        for path,value in zip(sensors,values):
            labelled[Path(path.replace('_input','_label')).read_text().strip()].append(value/1000)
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
                         peak_vram_bytes=max(vrams),
                         max_labelled_temperatures_c={key:max(values) for key,values in labelled.items()},
                         independent_fan_required=args.require_fan,
                         fan_rpm_range=[min(fans),max(fans)] if fans else None,
                         fan_pwm_range=[min(pwms),max(pwms)] if pwms else None,
                         power_sensor_label=power_label, max_temperature_c=max(temperatures),
                         power_sensor='GPU hwmon power1_input' if powers else None,
                         mean_sampled_power_w=statistics.fmean(p for _, p in powers) if powers else None,
                         sampled_energy_j=energy if len(powers)>1 else None,
                         activity_samples=activity,
                         activity_units="clocks MHz; busy percent; elapsed seconds from initial sample",
                         samples=len(vrams), interval_seconds=0.2)), flush=True)
    return 3 if reason else child.returncode


if __name__ == '__main__':
    raise SystemExit(main())
