#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
"""Explicit fan-only controller for a PCI-identified Vega 56/64; never Frontier.

No clocks, voltages, power caps, inference or vendor thermal limits are changed.
A separate systemd instance owns the development GPU and restores firmware fan
control on exit. The controller never starts a solver.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import signal
import sys
import time

LABELS = ('edge', 'junction', 'mem')
# AMDGPU Vega10 reports pwm1 from the live FDO duty register rescaled through
# FMAX_DUTY100, so a correct write reads back up to two counts lower (measured on
# 1002:687f: 110->109, 128->126, 179->177, 230->228). Larger differences mean the
# write did not take effect or another writer owns the fan.
PWM_READBACK_TOLERANCE = 3
# Consecutive out-of-tolerance readbacks (one per second) before abandoning manual
# control and restoring firmware automatic mode via the normal exit path.
PWM_MISMATCH_LIMIT = 5
# At boot the unit can start before amdgpu has bound the device and registered
# its hwmon (measured ~5 s on the development host). Wait a bounded time without touching the
# fan, which stays under firmware automatic control until ownership is taken.
READY_TIMEOUT = 120.0
READY_POLL = 0.5
# Exit status when the device never became ready; the unit's
# RestartPreventExitStatus leaves it failed rather than retrying forever.
EX_UNAVAILABLE = 69


class DeviceNotReady(Exception):
    """Transient initialisation state: device, driver or hwmon not registered yet."""


def curve(temperatures):
    if set(temperatures) != set(LABELS) or any(not 0 < t < 150 for t in temperatures.values()):
        raise ValueError('missing or invalid labelled temperatures')
    effective = max(temperatures['edge'], temperatures['junction'] - 15, temperatures['mem'] - 5)
    points = ((0, 40), (40, 40), (50, 55), (60, 70), (70, 85), (75, 100))
    for (lo, a), (hi, b) in zip(points, points[1:]):
        if effective <= hi:
            return round(255 * (a + (b - a) * max(0, effective - lo) / (hi - lo)) / 100)
    return 255


def identify(pci_bus, root=Path('/sys/bus/pci/devices')):
    """Fan hwmon of the PCI-identified Vega 56/64.

    Raises DeviceNotReady for states that resolve during driver initialisation
    and ValueError for genuine misconfiguration, which is never retried.
    """
    if not re.fullmatch(r'[0-9a-f]{4}:[0-9a-f]{2}:[01][0-9a-f]\.[0-7]', pci_bus):
        raise ValueError('canonical PCI domain:bus:device.function required')
    device = root / pci_bus
    try:
        ids = ((device / 'vendor').read_text().strip(), (device / 'device').read_text().strip())
    except FileNotFoundError:
        raise DeviceNotReady('PCI device not present') from None
    if ids != ('0x1002', '0x687f'):
        raise ValueError('only Vega 56/64 device 1002:687f is permitted; Frontier prohibited')
    driver = device / 'driver'
    if not driver.exists():
        raise DeviceNotReady('no driver bound')
    if driver.resolve().name != 'amdgpu':
        raise ValueError(f'device bound to {driver.resolve().name}, not amdgpu')
    try:
        hwmons = [h for h in (device / 'hwmon').glob('hwmon*') if (h / 'name').read_text().strip() == 'amdgpu']
    except FileNotFoundError:
        raise DeviceNotReady('amdgpu hwmon registering') from None
    if not hwmons:
        raise DeviceNotReady('amdgpu hwmon not registered')
    if len(hwmons) != 1:
        raise ValueError('one AMD hwmon required')
    missing = [n for n in ('pwm1', 'pwm1_enable', 'fan1_input') if not (hwmons[0] / n).exists()]
    if missing:
        raise DeviceNotReady('hwmon fan interface incomplete: ' + ', '.join(missing))
    return hwmons[0]


def wait_ready(pci_bus, timeout=READY_TIMEOUT, root=Path('/sys/bus/pci/devices'),
               clock=time.monotonic, sleep=time.sleep, poll=READY_POLL):
    """identify() with a bounded wait for driver/hwmon initialisation."""
    start, reason = clock(), None
    while True:
        try:
            hwmon = identify(pci_bus, root)
        except DeviceNotReady as error:
            if reason is None:
                print(f'{pci_bus}: waiting for device ({error}); firmware fan control unchanged', flush=True)
            reason = str(error)
            if clock() - start >= timeout:
                raise TimeoutError(f'{pci_bus} not ready after {timeout:.0f} s: {reason}') from None
            sleep(poll)
            continue
        if reason is not None:
            print(f'{pci_bus}: device ready after {clock() - start:.1f} s', flush=True)
        return hwmon


def sensors(hwmon):
    found = {}
    for label in hwmon.glob('temp*_label'):
        name = label.read_text().strip()
        if name in LABELS:
            if name in found:
                raise ValueError('duplicate temperature label')
            base = str(label).removesuffix('_label')
            found[name] = (Path(base + '_input'), Path(base + '_crit'))
    if set(found) != set(LABELS):
        raise ValueError('edge, junction and mem sensors required')
    return found


def temperatures(found):
    result, critical = {}, {}
    for name, (value, limit) in found.items():
        result[name] = int(value.read_text()) / 1000
        critical[name] = int(limit.read_text()) / 1000
        if not 0 < result[name] < 150 or not 50 <= critical[name] <= 125:
            raise ValueError('invalid temperature/critical sensor')
    return result, critical


def readback_ok(commanded, observed):
    return abs(observed - commanded) <= PWM_READBACK_TOLERANCE


def publish(path, state):
    temporary = path.with_suffix('.tmp')
    temporary.write_text(json.dumps(state) + '\n')
    os.replace(temporary, path)


def restore_owned(hwmon,marker,status,pci_bus):
    # ExecStopPost must not override a different manual controller when startup
    # refused ownership. Only a root-owned lease created by this instance arms
    # abnormal-exit restoration.
    if not marker.exists():
        return False
    saved=json.loads(marker.read_text())
    if saved['pci_bus']!=pci_bus or saved['mode']!=2 or not 0<=saved['pwm']<=255:
        raise RuntimeError('invalid fan ownership record')
    try:
        (hwmon/'pwm1').write_text(str(saved['pwm']))
    finally:
        (hwmon/'pwm1_enable').write_text('2')
    marker.unlink();status.unlink(missing_ok=True)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--run', action='store_true')
    mode.add_argument('--restore-auto', action='store_true')
    parser.add_argument('--pci-bus', required=True)
    parser.add_argument('--runtime-dir', type=Path, default=Path('/run/tst-amd-fan'))
    parser.add_argument('--ready-timeout', type=float, default=READY_TIMEOUT)
    args = parser.parse_args()
    if not 0 < args.ready_timeout <= 600:
        parser.error('--ready-timeout must be within (0, 600] seconds')
    # Validate the identity before waiting so misconfiguration fails at once.
    hwmon = None if args.restore_auto else wait_ready(args.pci_bus, args.ready_timeout)
    args.runtime_dir.mkdir(parents=True, exist_ok=True)
    with (args.runtime_dir / (args.pci_bus + '.lock')).open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        marker=args.runtime_dir/(args.pci_bus+'.owner.json')
        status=args.runtime_dir/(args.pci_bus+'.json')
        if args.restore_auto:
            # Nothing owned (e.g. --run never became ready): no hardware access needed.
            if marker.exists():
                restore_owned(identify(args.pci_bus),marker,status,args.pci_bus)
            return 0
        found = sensors(hwmon)
        initial, _ = temperatures(found)  # fail before taking manual ownership
        if int((hwmon / 'pwm1_enable').read_text()) != 2:
            raise RuntimeError('GPU is already under manual control; refusing ownership')
        original_pwm = int((hwmon / 'pwm1').read_text())
        stopping = False
        def stop(_signum, _frame):
            nonlocal stopping
            stopping = True
        signal.signal(signal.SIGTERM, stop)
        signal.signal(signal.SIGINT, stop)
        publish(marker,dict(pci_bus=args.pci_bus,mode=2,pwm=original_pwm))
        previous = curve(initial)
        mismatches = 0
        try:
            (hwmon / 'pwm1_enable').write_text('1')
            while not stopping:
                fault = None
                try:
                    if int((hwmon / 'pwm1_enable').read_text()) != 1:
                        raise RuntimeError('fan ownership changed')
                    values, critical = temperatures(found)
                    requested = curve(values)
                    if any(values[k] >= critical[k] - 5 for k in LABELS):
                        fault = 'thermal threshold';requested = 255
                    rpm = int((hwmon / 'fan1_input').read_text())
                    if not 400 <= rpm <= 10000:
                        fault = 'fan tachometer invalid or stalled';requested = 255
                except (OSError, ValueError, RuntimeError) as error:
                    values, rpm, requested, fault = {}, 0, 255, str(error)
                if mismatches:
                    requested = 255  # fail safe while the last write is unconfirmed
                # Raise immediately; fall at most ~3 percentage points per second.
                pwm = max(102, requested, previous - 8)
                (hwmon / 'pwm1').write_text(str(pwm))
                observed = int((hwmon / 'pwm1').read_text())
                if readback_ok(pwm, observed):
                    mismatches = 0
                else:
                    mismatches += 1
                    fault = f'PWM readback {observed} outside tolerance of commanded {pwm}'
                    if mismatches >= PWM_MISMATCH_LIMIT:
                        raise RuntimeError(fault + '; restoring firmware fan control')
                previous = pwm
                publish(status, dict(pci_bus=args.pci_bus, controller='tst-amd-fan', mode=1,
                                     monotonic=time.monotonic(), healthy=fault is None, fault=fault,
                                     fan_rpm=rpm, pwm=pwm, pwm_readback=observed,
                                     target_pct=round(pwm * 100 / 255, 1), temperatures_c=values))
                time.sleep(1)
        finally:
            restore_owned(hwmon,marker,status,args.pci_bus)
    return 0


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except TimeoutError as error:
        print(f'ERROR: {error}', file=sys.stderr, flush=True)
        raise SystemExit(EX_UNAVAILABLE)
