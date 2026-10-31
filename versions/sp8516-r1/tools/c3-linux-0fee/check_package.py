#!/usr/bin/env python3
"""Offline package validation; opens no USB device and performs no Flash writes."""
import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--report', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parent
firmware = root.parents[1] / 'firmware/UT3G_SP8516_UNBOUND_R1.bin'
expected = 'df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a'
assert len(firmware.read_bytes()) == 98016
assert hashlib.sha256(firmware.read_bytes()).hexdigest() == expected
files = sorted(root.rglob('*.py'))
for path in files:
  ast.parse(path.read_text())
with tempfile.TemporaryDirectory(prefix='ut3g-package-check-') as temporary:
  env = os.environ | {'PYTHONPYCACHEPREFIX': temporary, 'PYTHONPATH': str(root)}
  subprocess.run([sys.executable, '-c', 'import native_transport, spi_core, pkg.hardware; print("local transport dependencies import successfully")'], cwd=root, env=env, check=True)
for name in ('backup.py', 'flash_r1.py', 'verify_after_cold.py', 'bench60.py', 'model_check60.py', 'plan.json', 'README.md', 'verification/hardware-result.json'):
  assert (root / name).is_file(), name
plan = json.loads((root / 'plan.json').read_text())
assert plan['order'] == [23, 15, 14, 13, 11, 10, 7, 0]
assert plan['uid'] == '4250304833343816113545184c028278'
assert plan['source_sha256'] == '016df119f42ccb841745ba7d3eece73bbf538fff7e7f3113e72ec794d04316bb'
assert plan['target_sha256'] == 'eb656815787ee0a3dfa844879c55134d58ccea339a8f49bd57dc7c164e5fb525'
assert not list(root.rglob('*.bin')), 'Private/full images must not be packaged with the tools'
result = {'status': 'PASS', 'schema': 'ut3g-r1-tools-package-check-v1', 'python_files_parsed': len(files), 'local_imports': 'PASS', 'firmware_bytes': 98016, 'firmware_sha256': expected, 'hardware_opened': False, 'flash_writes': 0}
args.report.write_text(json.dumps(result, indent=2) + '\n')
print(json.dumps(result, indent=2))
