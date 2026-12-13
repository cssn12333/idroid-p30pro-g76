# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline verification of tracked files. No device or network access."""
from hashlib import sha256
from pathlib import Path

root = Path(__file__).resolve().parent
seen = set()
for line in (root / 'SHA256SUMS.txt').read_text(encoding='utf-8').splitlines():
    checksum, name = line.split('  ', 1)
    path = (root / name).resolve()
    if root not in path.parents or name in seen:
        raise SystemExit(f'Invalid manifest entry: {name}')
    if not path.is_file() or sha256(path.read_bytes()).hexdigest() != checksum:
        raise SystemExit(f'Check failed: {name}')
    seen.add(name)
required = {'README.md', 'evidence/gpu.args', 'evidence/measure.py',
            'evidence/panvk-jobs.txt', 'evidence/g5t3.sf', 'lab/host/probe-384.patch',
            'lab/compat/api29_compat.c', 'package_runtime.py', 'trial.ps1'}
if required - seen:
    raise SystemExit(f'Missing entries: {sorted(required-seen)}')
print(f'OK: {len(seen)} payload files verified')
