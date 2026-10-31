# Outer wrapper for the 60-second onroad inference verification (C3 172.16.1.210).
# Established pattern (safety preflight, onroad power policy, inner check as comma user,
# restore) plus a root CPU-online watchdog: AGNOS hardwared re-applies offroad power save
# ~30 s after set_power_save(False) lights the screen, which offlines the 2.8 GHz big
# cores 4-7 and makes modeld's config_realtime_process(7) fail with EINVAL.
import json, os, subprocess, threading, time
from pathlib import Path

from openpilot.common.hardware import HARDWARE
from openpilot.common.hardware.usb import get_usb_state

BASE = Path('/data/r1-0fee-60s-20261031')
RUN = BASE / 'run'
assert not RUN.exists() and (BASE / 'model_check60.py').exists()
rows = [d for d in get_usb_state() if (d['vendorId'], d['productId']) == (0x3801, 1)]
assert len(rows) == 1 and rows[0]['speedMbps'] == 5000 and rows[0]['product'] == 'custom 8516b768-CLEAN', rows
assert Path('/data/params/d/IsOffroad').read_bytes() == b'1' and Path('/data/params/d/IsEngaged').read_bytes() == b'0'
procs = subprocess.check_output(['ps', '-eo', 'pid,args'], text=True)
assert not [l for l in procs.splitlines() if 'openpilot.selfdrive.modeld.modeld' in l or l.rstrip().endswith('/camerad')], 'leftover camerad/modeld'
before = Path('/sys/devices/system/cpu/online').read_text().strip()
r = {'cpu_before': before, 'r1_retained': True, 'usb_before': rows, 'source_head': subprocess.check_output(['git', '-C', '/data/openpilot', 'rev-parse', 'HEAD'], text=True).strip()}

watchdog_stop = threading.Event()
cpu_toggles = []


def cpu_watchdog():
  while not watchdog_stop.is_set():
    try:
      online = Path('/sys/devices/system/cpu/online').read_text().strip()
      if online != '0-7':
        rec = {'t': round(time.monotonic(), 3), 'online': online, 'fixed': []}
        for i in range(4, 8):
          try:
            Path(f'/sys/devices/system/cpu/cpu{i}/online').write_text('1')
            rec['fixed'].append(i)
          except Exception as e:
            rec.setdefault('errors', {})[str(i)] = repr(e)
        cpu_toggles.append(rec)
    except Exception:
      pass
    watchdog_stop.wait(0.5)


wd = None
try:
  # Always establish the known onroad power policy; restore to the observed state afterwards.
  HARDWARE.set_power_save(False)
  wd = threading.Thread(target=cpu_watchdog, daemon=True)
  wd.start()
  env = os.environ | {'HOME': '/home/comma', 'USER': 'comma', 'LOGNAME': 'comma'}
  env['PATH'] = '/usr/local/venv/bin:' + env.get('PATH', '')
  result = subprocess.run(['sudo', '-u', 'comma', '--preserve-env=PATH,PYTHONPATH,SUNNYPILOT_HARDWARE_PROFILE,HOME',
                           '/usr/local/venv/bin/python', str(BASE / 'model_check60.py')], env=env, timeout=300)
  r['test_exit_code'] = result.returncode
finally:
  watchdog_stop.set()
  if wd is not None:
    wd.join(3)
  try:
    if before != '0-7':
      HARDWARE.set_power_save(True)
    else:
      HARDWARE.set_power_save(False)
  except Exception as e:
    r['restore_error'] = repr(e)
  r['cpu_after'] = Path('/sys/devices/system/cpu/online').read_text().strip()
  r['cpu_online_toggles'] = cpu_toggles
  (BASE / 'bench-restoration.json').write_text(json.dumps(r, indent=2) + '\n')
  print(json.dumps(r, indent=2), flush=True)
