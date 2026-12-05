#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
"""Bounded consecutive-nonce comparison for deferred proof-edge recovery.

Runs the accepted eager control and the deferred experimental mode over the same
contiguous nonce range in fresh supervised processes. Runs are chunked so each
supervised process stays short; a failing independent fan check still aborts the
chunk instead of being bypassed. This establishes solution yield and recovery
invocation frequency independently of the paired throughput harness. It does not
connect to a pool, node or wallet. With --compact-edges the optimized arm also
stores split-plane 48-bit bucket records; the accepted eager control is unchanged.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import statistics
import subprocess
import sys
import time

ACCEPTED = ['--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing']


def fields(line):
    result = {}
    for token in line.split():
        key, _, value = token.partition('=')
        if not value:
            continue
        try:
            result[key] = float(value.removesuffix('s')) if any(c in value for c in '.e') or key == 'elapsed' else int(value)
        except ValueError:
            result[key] = value
    return result


def plan_device_bytes(solver, flags):
    result = subprocess.run([solver, '--plan', '--edge-bits', '29', '--allow-full-size',
                             '--memory-bytes', '8589934592', '--max-solutions', '64', *flags],
                            capture_output=True, text=True, timeout=20)
    match = re.search(r'device_payload_bytes=(\d+)', result.stdout)
    if result.returncode or not match:
        raise RuntimeError('solver plan did not report a device payload: ' + result.stdout + result.stderr)
    return int(match.group(1))


def wait_for_vram(pci_bus, required):
    root = Path('/sys/bus/pci/devices') / pci_bus
    if root.parent != Path('/sys/bus/pci/devices'):
        raise ValueError('invalid PCI identity')
    start = time.monotonic()
    while time.monotonic() - start < 10:
        total = int((root / 'mem_info_vram_total').read_text())
        used = int((root / 'mem_info_vram_used').read_text())
        if total - used >= required + 536870912:
            return time.monotonic() - start
        time.sleep(0.1)
    raise RuntimeError('target VRAM has not reclaimed enough space within 10 seconds')


def wait_for_fan(pci_bus, timeout=45):
    """Wait for the independent controller to finish its own safe restart."""
    path = Path('/run/tst-amd-fan') / (pci_bus + '.json')
    start = time.monotonic()
    while time.monotonic() - start < timeout:
        try:
            state = json.loads(path.read_text())
            age = time.monotonic() - state['monotonic']
            if state.get('pci_bus') == pci_bus and state.get('healthy') and 0 <= age <= 3:
                return
        except (OSError, ValueError, KeyError, TypeError):
            pass
        time.sleep(0.2)
    raise RuntimeError('independent fan controller did not return healthy before chunk')


def run_chunk(args, mode, nonce_start, graphs):
    seconds = min(120, max(45, graphs * 3 + 20))
    timeout_ms = min(300000, max(45000, graphs * 3000 + 15000))
    flags = list(ACCEPTED)
    if mode == 'deferred' or (args.compact_edges or args.active_tail):
        flags.append('--deferred-recovery')
    if mode == 'deferred' and args.compact_edges:
        flags.append('--compact-edges')
    if mode == 'deferred' and args.active_tail:
        flags.append('--active-tail')
    command = [sys.executable, args.supervisor, '--pci-bus', args.pci_bus,
               '--seconds', str(seconds), '--require-fan', '--',
               args.solver, '--run', '--pci-bus', args.pci_bus, '--edge-bits', '29',
               '--allow-full-size', '--memory-bytes', '8589934592', '--work-steps', '1099511627776',
               '--max-solutions', '64', '--timeout-ms', str(timeout_ms),
               '--graphs', str(graphs), '--nonce', str(nonce_start)] + flags
    reclaim = wait_for_vram(args.pci_bus, plan_device_bytes(args.solver, flags))
    wait_for_fan(args.pci_bus)
    result = subprocess.run(command, capture_output=True, text=True, timeout=seconds + 20)
    graph_rows, telemetry = [], None
    for line in result.stdout.splitlines():
        if line.startswith('nonce='):
            graph_rows.append(fields(line))
        elif line.startswith('{'):
            telemetry = json.loads(line)
    return dict(mode=mode, nonce_start=nonce_start, graphs_requested=graphs,
                reclaim_wait_seconds=reclaim, exit_code=result.returncode,
                graphs=graph_rows, telemetry=telemetry,
                stdout=result.stdout, stderr=result.stderr)


def summarize(arm):
    graphs = arm['graphs']
    valid = all(g.get('status') == 'complete' and g.get('graphs_completed') == 1 for g in graphs)
    free = [g for g in graphs if g.get('solutions', 0) == 0]
    bearing = [g for g in graphs if g.get('solutions', 0) > 0]
    steady = graphs[1:] if len(graphs) > 1 else graphs
    def mean(key, rows):
        return statistics.fmean(r[key] for r in rows) if rows else None
    return dict(valid=valid, nonces=[g.get('nonce') for g in graphs],
                completed=len(graphs), solution_nonces=[g.get('nonce') for g in bearing],
                solution_free_graphs=len(free), solution_bearing_graphs=len(bearing),
                solution_free_mean_graph_s=mean('elapsed', free),
                solution_bearing_mean_graph_s=mean('elapsed', bearing),
                steady_graph_seconds=sum(g['elapsed'] for g in steady),
                steady_graphs_per_second=(len(steady) / sum(g['elapsed'] for g in steady)) if steady else None,
                mean_generation_s=mean('generation_s', steady),
                mean_trimming_s=mean('trimming_s', steady),
                mean_recovery_s=mean('recovery_s', free),
                mean_solution_recovery_s=mean('recovery_s', bearing),
                mean_cpu_recovery_s=mean('cpu_recovery_s', steady),
                deferred_search_graphs=sum(g.get('deferred_search_graphs', 0) for g in graphs),
                endpoint_cycles=sum(g.get('endpoint_cycles', 0) for g in graphs),
                targeted_recovery_graphs=sum(g.get('targeted_recoveries', 0) for g in graphs),
                recovery_fallbacks=sum(g.get('recovery_fallbacks', 0) for g in graphs),
                no_sweep_graphs=sum(1 for g in graphs if g.get('targeted_recoveries', 0) == 0 and g.get('recovery_fallbacks', 0) == 0),
                peak_vram_bytes=[t.get('peak_vram_bytes') for t in arm['telemetry_runs'] if t],
                mean_ppt_w=[t.get('mean_sampled_power_w') for t in arm['telemetry_runs'] if t],
                sampled_energy_j=[t.get('sampled_energy_j') for t in arm['telemetry_runs'] if t])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', action='store_true', required=True)
    parser.add_argument('--pci-bus', required=True)
    parser.add_argument('--solver', default='build/tst-opencl-solve')
    parser.add_argument('--supervisor', default='tools/opencl_supervise.py')
    parser.add_argument('--output', required=True)
    parser.add_argument('--nonce-start', type=int, default=0)
    parser.add_argument('--graphs', type=int, default=96)
    parser.add_argument('--chunk-graphs', type=int, default=24)
    parser.add_argument('--modes', choices=('control', 'deferred', 'both'), default='both')
    comparison = parser.add_mutually_exclusive_group()
    comparison.add_argument('--active-tail', action='store_true', help='add persistent tail reduction to the optimized arm')
    comparison.add_argument('--compact-edges', action='store_true', help='add split-plane 48-bit records to the optimized arm')
    args = parser.parse_args()
    if not 1 <= args.graphs <= 128 or not 1 <= args.chunk_graphs <= args.graphs:
        parser.error('invalid graph count')
    if not 0 <= args.nonce_start <= 0xffffffff - args.graphs:
        parser.error('invalid nonce range')
    output = Path(args.output)
    receipt = dict(schema='tst-opencl-deferred-population-v1', event_profiling=False,
                   binary_sha256=hashlib.sha256(Path(args.solver).read_bytes()).hexdigest(),
                   nonce_start=args.nonce_start, graphs=args.graphs, chunk_graphs=args.chunk_graphs,
                   compact_edges_comparison=args.compact_edges, active_tail_comparison=args.active_tail,
                   control_flags=ACCEPTED + (['--deferred-recovery'] if args.compact_edges or args.active_tail else []),
                   optimized_flags=ACCEPTED + ['--deferred-recovery'] +
                       (['--compact-edges'] if args.compact_edges else ['--active-tail'] if args.active_tail else []),
                   arms=[])
    chunks = [(args.nonce_start + offset, min(args.chunk_graphs, args.graphs - offset))
              for offset in range(0, args.graphs, args.chunk_graphs)]
    for mode in (('control', 'deferred') if args.modes == 'both' else (args.modes,)):
        arm = dict(mode=mode, graphs=[], telemetry_runs=[], chunks=[])
        for start, count in chunks:
            print(f'population mode={mode} nonce_start={start} graphs={count}', flush=True)
            chunk = run_chunk(args, mode, start, count)
            reason = (chunk.get('telemetry') or {}).get('stop_reason') or ''
            if chunk['exit_code'] != 0 and 'fan' in reason.lower():
                print(f'independent fan controller aborted {mode} chunk {start}+{count}; waiting for recovery', flush=True)
                wait_for_fan(args.pci_bus)
                chunk = run_chunk(args, mode, start, count)
            arm['chunks'].append({k: chunk[k] for k in
                                  ('mode', 'nonce_start', 'graphs_requested', 'reclaim_wait_seconds', 'exit_code')})
            arm['graphs'].extend(chunk['graphs'])
            if chunk['telemetry']:
                arm['telemetry_runs'].append(chunk['telemetry'])
            receipt['arms'] = [a for a in receipt['arms'] if a['mode'] != mode] + [arm]
            output.write_text(json.dumps(receipt, indent=2) + '\n')
            if chunk['exit_code'] != 0 or chunk['telemetry'] is None or chunk['telemetry'].get('exit_code') != 0:
                Path(output).with_suffix(f'.{mode}.{start}.stdout.txt').write_text(chunk['stdout'] + chunk['stderr'])
                raise RuntimeError(f'{mode} chunk {start}+{count} failed; incomplete receipt retained')
        arm['summary'] = summarize(arm)
        receipt['arms'] = [a for a in receipt['arms'] if a['mode'] != mode] + [arm]
        output.write_text(json.dumps(receipt, indent=2) + '\n')
    if args.modes == 'both':
        control, deferred = receipt['arms']
        receipt['yield_equal'] = (control['summary']['solution_nonces'] == deferred['summary']['solution_nonces'])
        summary = dict(control=control['summary'], deferred=deferred['summary'],
                       yield_equal=receipt['yield_equal'])
    else:
        summary = {args.modes: receipt['arms'][0]['summary']}
    output.write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps(summary, indent=2), flush=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
