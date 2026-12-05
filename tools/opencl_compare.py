#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
"""Explicit offline comparison: three alternating control/batched steady-state pairs.

Each arm runs nonce 40 as warmup, then measures nonces 41/42 using persistent
resources. Event profiling is disabled to avoid timing its instrumentation cost.
The existing supervisor enforces identity, thermal and duration limits per arm.
--early-trim compares the accepted batched control with odd-stride execution and
requires the independent fan controller for both paths.
--hash-batch instead compares batched early trimming with merged hash dispatches.
--kernel-efficiency compares that hash-batched control with full-pass trimming.
--pipeline compares all accepted optimizations with paired status snapshots.
--shard-indexing compares pipeline control with strength-reduced shard addressing.
--deferred-recovery compares the accepted pipeline with endpoint-only search and
conditional targeted edge-ID recovery.
--compact-edges compares that deferred control with split-plane 48-bit bucket
records and requires the independent fan controller.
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


def plan_device_bytes(solver,flags):
    """Read the planned device payload without loading a driver."""
    result=subprocess.run([solver,'--plan','--edge-bits','29','--allow-full-size',
                           '--memory-bytes','8589934592','--max-solutions','64',*flags],
                          capture_output=True,text=True,timeout=20)
    match=re.search(r'device_payload_bytes=(\d+)',result.stdout)
    if result.returncode or not match:
        raise RuntimeError('solver plan did not report a device payload: '+result.stdout+result.stderr)
    return int(match.group(1))


def wait_for_vram(pci_bus,required_bytes):
    """Wait for deferred driver reclamation; never relax the solver's reserve."""
    root=Path('/sys/bus/pci/devices')/pci_bus
    if root.parent!=Path('/sys/bus/pci/devices'):
        raise ValueError('invalid PCI identity')
    start=time.monotonic()
    while time.monotonic()-start<10:
        total=int((root/'mem_info_vram_total').read_text())
        used=int((root/'mem_info_vram_used').read_text())
        if total-used>=required_bytes+536870912:
            return time.monotonic()-start
        time.sleep(0.1)
    raise RuntimeError('target VRAM has not reclaimed enough space within 10 seconds')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', action='store_true', required=True)
    parser.add_argument('--pci-bus', required=True)
    parser.add_argument('--solver', default='build/tst-opencl-solve')
    parser.add_argument('--supervisor', default='tools/opencl_supervise.py')
    parser.add_argument('--output', required=True)
    parser.add_argument('--early-trim', action='store_true', help='compare batched control with early trimming; require independent fan')
    parser.add_argument('--hash-batch', action='store_true', help='compare batched early trimming with merged hash dispatches; require independent fan')
    parser.add_argument('--kernel-efficiency', action='store_true', help='compare hash-batched early trimming with full-pass trim dispatches; require independent fan')
    parser.add_argument('--pipeline', action='store_true', help='compare full-pass control with paired status snapshots; require independent fan')
    parser.add_argument('--shard-indexing', action='store_true', help='compare pipeline control with power-of-two shard addressing')
    parser.add_argument('--deferred-recovery', action='store_true', help='compare pipeline control with deferred proof-edge recovery')
    parser.add_argument('--compact-edges', action='store_true', help='compare deferred control with split-plane 48-bit bucket records')
    parser.add_argument('--active-tail', action='store_true', help='compare deferred control with persistent tail reduction')
    parser.add_argument('--resume', action='store_true')
    args = parser.parse_args()
    if sum((args.early_trim,args.hash_batch,args.kernel_efficiency,args.pipeline,args.shard_indexing,args.deferred_recovery,args.compact_edges,args.active_tail))>1:
        parser.error('select one comparison')
    output = Path(args.output)
    if output.exists() and not args.resume:
        parser.error('output already exists; use --resume to preserve completed arms')
    receipt = dict(schema='tst-opencl-paired-benchmark-v1', event_profiling=False,
                   binary_sha256=hashlib.sha256(Path(args.solver).read_bytes()).hexdigest(),
                   early_trim_comparison=args.early_trim, hash_batch_comparison=args.hash_batch, kernel_efficiency_comparison=args.kernel_efficiency, pipeline_comparison=args.pipeline, shard_indexing_comparison=args.shard_indexing, deferred_recovery_comparison=args.deferred_recovery, compact_edges_comparison=args.compact_edges, active_tail_comparison=args.active_tail, sequence='AB BA AB', warmup_nonces=[40], measured_nonces=[41, 42], pairs=[])
    if args.hash_batch:
        receipt['control_flags']=['--batched','--early-trim']
        receipt['optimized_flags']=['--batched','--early-trim','--hash-batch']
    if args.kernel_efficiency:
        receipt['control_flags']=['--batched','--early-trim','--hash-batch']
        receipt['optimized_flags']=receipt['control_flags']+['--kernel-efficiency']
    if args.pipeline:
        receipt['control_flags']=['--batched','--early-trim','--hash-batch','--kernel-efficiency']
        receipt['optimized_flags']=receipt['control_flags']+['--pipeline']
    if args.shard_indexing:
        receipt['control_flags']=['--batched','--early-trim','--hash-batch','--kernel-efficiency','--pipeline']
        receipt['optimized_flags']=receipt['control_flags']+['--shard-indexing']
    if args.deferred_recovery:
        receipt['control_flags']=['--batched','--early-trim','--hash-batch','--kernel-efficiency','--pipeline','--shard-indexing']
        receipt['optimized_flags']=receipt['control_flags']+['--deferred-recovery']
    if args.compact_edges or args.active_tail:
        receipt['control_flags']=['--batched','--early-trim','--hash-batch','--kernel-efficiency','--pipeline','--shard-indexing','--deferred-recovery']
        receipt['optimized_flags']=receipt['control_flags']+(['--active-tail'] if args.active_tail else ['--compact-edges'])
    if args.resume:
        previous=json.loads(output.read_text())
        if any(previous.get(key,False)!=receipt[key] for key in ('binary_sha256','event_profiling','early_trim_comparison','hash_batch_comparison','kernel_efficiency_comparison','pipeline_comparison','shard_indexing_comparison','deferred_recovery_comparison','compact_edges_comparison','active_tail_comparison','sequence','warmup_nonces','measured_nonces')):
            parser.error('resume configuration/binary mismatch')
        receipt=previous
    for pair_index, order in enumerate((('control', 'batched'), ('batched', 'control'), ('control', 'batched')), 1):
        if pair_index<=len(receipt['pairs']):
            pair=receipt['pairs'][pair_index-1]
            if pair['order']!=list(order):
                parser.error('resume pair order mismatch')
        else:
            pair = dict(pair=pair_index, order=order, arms=[])
            receipt['pairs'].append(pair)
        for mode in order:
            existing=next((arm for arm in pair['arms'] if arm['mode']==mode),None)
            if existing is not None:
                if 'graphs_per_second' not in existing:
                    parser.error('incomplete arm requires review before resuming')
                print(f'pair={pair_index} mode={mode} resumed_completed_arm=True',flush=True)
                continue
            require_fan=bool(args.early_trim or args.hash_batch or args.kernel_efficiency or args.pipeline
                             or args.shard_indexing or args.deferred_recovery or args.compact_edges or args.active_tail)
            if require_fan:
                arm_flags=['--batched']
                if args.shard_indexing or args.deferred_recovery or args.compact_edges or args.active_tail:
                    arm_flags=list(receipt['optimized_flags' if mode=='batched' else 'control_flags'])
                else:
                    if args.hash_batch or args.kernel_efficiency or args.pipeline or mode=='batched':
                        arm_flags.append('--early-trim')
                    if args.kernel_efficiency or args.pipeline or (args.hash_batch and mode=='batched'):
                        arm_flags.append('--hash-batch')
                    if args.pipeline or (args.kernel_efficiency and mode=='batched'):
                        arm_flags.append('--kernel-efficiency')
                    if args.pipeline and mode=='batched':
                        arm_flags.append('--pipeline')
            else:
                arm_flags=['--batched'] if mode=='batched' else []
            command = [sys.executable, args.supervisor, '--pci-bus', args.pci_bus, '--seconds', '90']
            if require_fan:command.append('--require-fan')
            command += ['--', args.solver, '--run', '--pci-bus', args.pci_bus, '--edge-bits', '29',
                        '--allow-full-size', '--memory-bytes', '8589934592', '--work-steps',
                        '1099511627776', '--max-solutions', '64', '--timeout-ms', '80000',
                        '--graphs', '3', '--nonce', '40'] + arm_flags
            reclaim_wait=wait_for_vram(args.pci_bus,plan_device_bytes(args.solver,arm_flags))
            result = subprocess.run(command, capture_output=True, text=True, timeout=110)
            graphs, telemetry = [], None
            for line in result.stdout.splitlines():
                if line.startswith('nonce='):
                    graphs.append(fields(line))
                elif line.startswith('{'):
                    telemetry = json.loads(line)
            arm = dict(mode=mode, reclaim_wait_seconds=reclaim_wait, exit_code=result.returncode, graphs=graphs, telemetry=telemetry)
            pair['arms'].append(arm)
            valid = (result.returncode == 0 and len(graphs) == 3 and telemetry is not None
                     and telemetry['exit_code'] == 0 and telemetry['stop_reason'] is None
                     and [g['nonce'] for g in graphs] == [40, 41, 42]
                     and all(g['status'] == 'complete' and g['graphs_completed'] == 1 for g in graphs)
                     and all(g['resources_reused'] == 1 for g in graphs[1:])
                     and 'proof nonce=41 verify=valid' in result.stdout)
            if valid:
                seconds = sum(g['elapsed'] for g in graphs[1:])
                arm.update(graphs_per_second=2 / seconds, mean_graph_seconds=seconds / 2,
                           mean_trimming_seconds=statistics.fmean(g['trimming_s'] for g in graphs[1:]))
            else:
                arm['failure_output'] = result.stdout + result.stderr
            output.write_text(json.dumps(receipt, indent=2) + '\n')
            if not valid:
                raise RuntimeError(f'pair {pair_index} {mode} failed; incomplete result retained')
            print(f'pair={pair_index} mode={mode} graphs_per_second={arm["graphs_per_second"]:.6f} '
                  f'trimming_seconds={arm["mean_trimming_seconds"]:.6f} '
                  f'peak_vram_bytes={telemetry["peak_vram_bytes"]}', flush=True)
        values = {arm['mode']: arm for arm in pair['arms']}
        pair['throughput_change_percent'] = 100 * (values['batched']['graphs_per_second'] / values['control']['graphs_per_second'] - 1)
        output.write_text(json.dumps(receipt, indent=2) + '\n')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
