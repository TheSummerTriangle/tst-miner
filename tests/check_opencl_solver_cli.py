# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
"""Disabled solver/plan behavior; never loads a real GPU or runs kernels."""
import subprocess
import sys

checks = 0

def run(args):
    return subprocess.run([sys.argv[1], *args], capture_output=True, text=True, timeout=3)

for args in [[], ['--help']]:
    result = run(args)
    assert result.returncode == 0 and 'Usage:' in result.stdout, result
    checks += 1
for args in [['--plan', '--batched', '--active-tail'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--deferred-recovery'],
                        ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--compact-edges'],
                        ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--deferred-recovery', '--compact-edges'], ['--plan'], ['--plan', '--batched', '--profile'], ['--plan', '--batched', '--early-trim'], ['--plan', '--batched', '--early-trim', '--hash-batch'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline'], ['--plan', '--edge-bits', '29', '--allow-full-size',
                          '--memory-bytes', str(8 * 1024**3)]]:
    result = run(args)
    assert result.returncode == 0 and 'memory_required=' in result.stdout, result
    assert 'fits=yes' in result.stdout, result
    checks += 1
result = run(['--plan', '--memory-bytes', '1'])
assert result.returncode == 0 and 'fits=no' in result.stdout, result
checks += 1
result = run(['--run', '--pci-bus', '0000:01:00.0'])
assert result.returncode == 1 and 'not-built' in result.stderr, result
checks += 1
for args in [['--plan', '--active-tail'], ['--plan', '--batched', '--active-tail', '--active-tail'],
             ['--plan', '--batched', '--active-tail', '--trim-rounds', '65'],
             ['--plan', '--shard-indexing'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--shard-indexing'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--shard-indexing'], ['--memory'], ['--mine'], ['--run', '--plan'], ['--run'],
             ['--plan', '--edge-bits', '5'], ['--plan', '--edge-bits', '30'],
             ['--plan', '--edge-bits', '29'], ['--plan', '--nonce', str(2**32)],
             ['--plan', '--timeout-ms', '0'], ['--plan', '--trim-rounds', '0'],
             ['--plan', '--pipeline'], ['--plan', '--batched', '--early-trim', '--hash-batch', '--pipeline'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--pipeline'],
             ['--plan', '--kernel-efficiency'], ['--plan', '--batched', '--early-trim', '--kernel-efficiency'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--kernel-efficiency'],
             ['--plan', '--hash-batch'], ['--plan', '--batched', '--hash-batch'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--hash-batch'],
             ['--plan', '--early-trim'], ['--plan', '--trim-split'],
             ['--plan', '--batched', '--batched'], ['--plan', '--profile', '--profile'],
             ['--plan', '--deferred-recovery'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--deferred-recovery'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--deferred-recovery', '--deferred-recovery'],
             ['--plan', '--compact-edges'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--compact-edges'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--compact-edges', '--compact-edges'],
             ['--plan', '--batched', '--early-trim', '--hash-batch', '--kernel-efficiency', '--pipeline', '--shard-indexing', '--compact-edges', '--trim-split']]:
    result = run(args)
    assert result.returncode == 2 and 'Invalid arguments' in result.stderr, result
    checks += 1
print(f'{checks} disabled OpenCL solver CLI assertions passed')
