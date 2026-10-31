# 60-second onroad inference verification, C3 172.16.1.210 (comma-80c4514b).
# Extends the 30-second check (/data/c3-210-onroad-30s-20261030/model_check30.py) with
# long-run gates: panda-stale, thermal red/danger, big-output stall, non-finite abort,
# plus 10-second progress and health telemetry (thermal zones, RSS, USB R1 link state).
# Same safety gates and restoration as the established 200-frame static check.
import json, os, signal, subprocess, sys, time
from pathlib import Path

import numpy as np

from openpilot.cereal import messaging
from openpilot.common.params import Params
from openpilot.common.hardware.usb import get_usb_state
from openpilot.selfdrive.modeld.helpers import chestnut_present, chestnut_compiled, modeld_pkl_path

TARGET_INFER_S = 60.0
MIN_WINDOW_FRAMES = 1140
LOAD_TIMEOUT_S = 120.0
TOTAL_TIMEOUT_S = 200.0
STALL_S = 3.0
HEALTH_EVERY_S = 10.0
OUT = Path('/data/r1-0fee-60s-20261031/run')
SOURCE_HEAD = '843dafca1098e80cdc44544c7578944ec886dd07'
PARAM_KEYS = ('ChestnutActive', 'ChestnutLoading', 'ChestnutRetry', 'OnroadCycleRequested')

root = Path('/data/openpilot').resolve()
OUT.mkdir(exist_ok=False)


def panda_safe(sm):
  if not sm.alive['pandaStates'] or not sm['pandaStates']:
    return False, 'pandaStates unavailable'
  for p in sm['pandaStates']:
    if p.ignitionLine or p.ignitionCan or p.controlsAllowed or str(p.safetyModel) != 'noOutput':
      return False, f'panda state changed: ignitionLine={p.ignitionLine} ignitionCan={p.ignitionCan} controlsAllowed={p.controlsAllowed} safetyModel={p.safetyModel}'
  return True, None


def read_health(modeld_pid, camerad_pid, sm):
  temps = {}
  for z in Path('/sys/class/thermal').glob('thermal_zone*'):
    try:
      name = (z / 'type').read_text().strip() if (z / 'type').exists() else z.name
      temps[name] = int((z / 'temp').read_text().strip())
    except Exception:
      continue
  def rss(pid):
    try:
      for line in Path(f'/proc/{pid}/status').read_text().splitlines():
        if line.startswith('VmRSS:'):
          return int(line.split()[1])
    except Exception:
      pass
    return None
  try:
    ds = sm['deviceState']
    thermal_status = str(ds.thermalStatus) if sm.alive['deviceState'] and sm.valid['deviceState'] else None
    cpu_pct = float(ds.cpuUsagePercent) if sm.valid['deviceState'] else None
    mem_pct = float(ds.memoryUsagePercent) if sm.valid['deviceState'] else None
    screen_pct = float(ds.screenBrightnessPercent) if sm.valid['deviceState'] else None
  except Exception:
    thermal_status, cpu_pct, mem_pct, screen_pct = None, None, None, None
  def sysfs_int(path):
    try:
      return int(Path(path).read_text().strip())
    except Exception:
      return None
  usb_r2 = [d for d in get_usb_state() if (d['vendorId'], d['productId']) == (0x3801, 1)]
  return {
    'temp_max_c': round(max(temps.values()) / 1000.0, 2) if temps else None,
    'temps_c': {k: round(v / 1000.0, 2) for k, v in sorted(temps.items()) if k in (
      'cpu0-silver-step', 'cpu1-silver-step', 'gpu-virt-max-step', 'silv-virt-max-step',
      'gold-virt-max-step', 'camera-usr', 'mmss-usr', 'pop-mem-step')},
    'thermalStatus': thermal_status,
    'cpuUsagePercent': cpu_pct,
    'memoryUsagePercent': mem_pct,
    'modeld_rss_kb': rss(modeld_pid),
    'camerad_rss_kb': rss(camerad_pid),
    'usb_r2': usb_r2,
    'screenBrightnessPercent': screen_pct,
    'backlight_brightness': sysfs_int('/sys/class/backlight/panel0-backlight/brightness'),
    'backlight_power': sysfs_int('/sys/class/backlight/panel0-backlight/bl_power'),
    'cpu_online': Path('/sys/devices/system/cpu/online').read_text().strip(),
  }


params = Params()
before = {k: (Path('/data/params/d') / k).read_bytes().hex() if (Path('/data/params/d') / k).exists() else None for k in PARAM_KEYS}

sm = messaging.SubMaster(['deviceState', 'pandaStates', 'narrowRoadCameraState', 'wideRoadCameraState', 'modelV2', 'modelDataV2SP', 'chestnutGpuState'])
for _ in range(15):
  sm.update(200)

assert not sm['deviceState'].started and params.get_bool('IsOffroad') and not params.get_bool('IsEngaged')
assert subprocess.check_output(['git', '-C', str(root), 'rev-parse', 'HEAD'], text=True).strip() == SOURCE_HEAD
safe_ok, safe_detail = panda_safe(sm)
assert safe_ok, safe_detail

# AGNOS hardwared can offline the big cores after the screen times out; wait briefly for the
# wrapper's CPU watchdog / onroad power policy to bring up 0-7 before launching modeld.
cpu_wait_started = time.monotonic()
cpu_deadline = cpu_wait_started + 20.0
while Path('/sys/devices/system/cpu/online').read_text().strip() != '0-7' and time.monotonic() < cpu_deadline:
  time.sleep(0.5)

result = {
  'source_head': SOURCE_HEAD,
  'runtime_environment': {k: os.environ.get(k) for k in ('HOME', 'USER', 'XDG_CACHE_HOME', 'AM_POWER_LIMIT', 'AM_PERF_LEVEL', 'PYTHONPATH')},
  'uid': os.getuid(),
  'scope': 'production camerad and stock onroad modeld --demo; big chestnut/R1 model; no ignition simulation and no vehicle-control processes',
  'hostname': subprocess.check_output(['hostname'], text=True).strip(),
  'device_utc': subprocess.check_output(['date', '-u'], text=True).strip(),
  'usb_before': get_usb_state(),
  'runtime_recognized': bool(chestnut_present()),
  'big_compiled': bool(chestnut_compiled()),
  'big_model_path': str(modeld_pkl_path(True)),
  'big_model_bytes': modeld_pkl_path(True).stat().st_size,
  'big_model_source_sha256': None,
  'target_infer_seconds': TARGET_INFER_S,
  'min_window_frames': MIN_WINDOW_FRAMES,
  'camera_frames': 0,
  'narrow_camera_frames': 0,
  'wide_camera_frames': 0,
  'model_frames': 0,
  'big_model_frames': 0,
  'small_model_frames': 0,
  'nonfinite_big_frames': 0,
  'cpu_online_before_launch': Path('/sys/devices/system/cpu/online').read_text().strip(),
  'cpu_wait_seconds': round(time.monotonic() - cpu_wait_started, 3),
  'cpu_online_events': [],
  'cpu_offline_events': [],
  'safety_snapshots': [],
  'thermal_events': [],
  'health': [],
  'samples': [],
  'status': 'RUNNING',
  'safe': True,
  'stop_reason': None,
}
try:
  locks = json.loads(Path('/data/dev-sp-update-20261024/git/LFS_LOCK.json').read_text())
  result['big_model_source_sha256'] = next(f['oid'] for f in locks if f['name'] == 'openpilot/selfdrive/modeld/models/big_driving_tinygrad.pkl')
except Exception as e:
  result['big_model_source_sha256_error'] = repr(e)

(OUT / 'result.json').write_text(json.dumps(result, indent=2))

children, files = [], []
started = time.monotonic()
first_camera_elapsed = None
first_model_elapsed = None
first_infer_elapsed = None
last_infer_elapsed = None
last_frame_wall = None
window_frames = 0
window_finite = 0
prev_frame_id = None
frame_id_gaps = 0
last_panda_check = 0.0
last_health = 0.0
last_progress = 0.0
prev_thermal = None
prev_online = Path('/sys/devices/system/cpu/online').read_text().strip()
cpu_offline_start = None if prev_online == '0-7' else time.monotonic()
last_cpu_check = 0.0
try:
  for name, command, cwd in (('camerad', ['./camerad'], root / 'openpilot/system/camerad'),
                             ('modeld', [sys.executable, '-m', 'openpilot.selfdrive.modeld.modeld', '--demo'], root)):
    f = (OUT / f'{name}.log').open('w')
    files.append(f)
    child = subprocess.Popen(command, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
    children.append((name, child))
    result[name + '_pid'] = child.pid

  pids = {name: child.pid for name, child in children}
  while True:
    sm.update(200)
    now = time.monotonic()
    elapsed = now - started

    if now - last_cpu_check >= 0.5:
      last_cpu_check = now
      online = Path('/sys/devices/system/cpu/online').read_text().strip()
      if online != prev_online:
        if online != '0-7':
          cpu_offline_start = now
        elif cpu_offline_start is not None:
          result['cpu_offline_events'].append({'start_elapsed': round(cpu_offline_start - started, 3),
                                               'duration_s': round(now - cpu_offline_start, 3),
                                               'state': prev_online})
          cpu_offline_start = None
        result['cpu_online_events'].append({'elapsed': round(elapsed, 3), 'online': online})
        prev_online = online

    if not sm.alive['pandaStates'] or not sm.valid['pandaStates']:
      result['safe'] = False
      result['stop_reason'] = 'panda_state_stale'
      break
    if str(sm['deviceState'].thermalStatus) in ('red', 'danger'):
      result['thermal_events'].append({'elapsed': round(elapsed, 3), 'thermalStatus': str(sm['deviceState'].thermalStatus)})
      result['stop_reason'] = 'thermal_limit'
      break
    if sm.updated['pandaStates'] and now - last_panda_check >= 1.0:
      last_panda_check = now
      safe_ok, safe_detail = panda_safe(sm)
      result['safety_snapshots'].append({'elapsed': round(elapsed, 3), 'safe': safe_ok, 'detail': safe_detail})
      if not safe_ok:
        result['safe'] = False
        result['stop_reason'] = 'safety_state_changed'
        break
    if sm['deviceState'].started:
      result['safe'] = False
      result['stop_reason'] = 'device_started'
      break

    if sm.updated['narrowRoadCameraState']:
      result['narrow_camera_frames'] += 1
      if first_camera_elapsed is None:
        first_camera_elapsed = elapsed
    if sm.updated['wideRoadCameraState']:
      result['wide_camera_frames'] += 1
    result['camera_frames'] = result['narrow_camera_frames']

    if sm.updated['modelV2']:
      m = sm['modelV2']
      result['model_frames'] += 1
      if first_model_elapsed is None:
        first_model_elapsed = elapsed
      if m.big:
        last_frame_wall = now
        result['big_model_frames'] += 1
        finite = bool(np.isfinite(np.asarray(
          list(m.position.x) + list(m.position.y) + list(m.position.z) +
          list(m.velocity.x) + list(m.acceleration.x), dtype=float)).all())
        if not finite:
          result['nonfinite_big_frames'] += 1
          result['stop_reason'] = 'nonfinite_big_output'
          break
        if first_infer_elapsed is None:
          first_infer_elapsed = elapsed
        infer_elapsed = elapsed - first_infer_elapsed
        last_infer_elapsed = infer_elapsed
        if infer_elapsed <= TARGET_INFER_S + 0.25:
          window_frames += 1
          window_finite += int(finite)
        if prev_frame_id is not None and int(m.frameId) - prev_frame_id != 1:
          frame_id_gaps += 1
        prev_frame_id = int(m.frameId)
        result['samples'].append({
          'infer_s': round(infer_elapsed, 6),
          'wall_s': round(elapsed, 6),
          'frame_id': int(m.frameId),
          'big': True,
          'finite': True,
          'valid': bool(sm.valid['modelV2']),
          'execution_ms': float(m.modelExecutionTime * 1000.0),
          'drop_percent': float(m.frameDropPerc),
        })
        if infer_elapsed >= TARGET_INFER_S:
          result['stop_reason'] = 'inference_window_complete'
          break
      else:
        result['small_model_frames'] += 1
        result['stop_reason'] = 'fallback_to_small_model'
        break

    if first_infer_elapsed is not None and last_frame_wall is not None and now - last_frame_wall > STALL_S:
      result['stop_reason'] = 'big_output_stalled'
      break

    if now - last_health >= HEALTH_EVERY_S:
      last_health = now
      h = read_health(pids['modeld'], pids['camerad'], sm)
      h['elapsed'] = round(elapsed, 3)
      if first_infer_elapsed is not None:
        h['infer_s'] = round(elapsed - first_infer_elapsed, 3)
      result['health'].append(h)
      if h['thermalStatus'] != prev_thermal:
        prev_thermal = h['thermalStatus']
        result['thermal_events'].append({'elapsed': round(elapsed, 3), 'thermalStatus': h['thermalStatus'], 'temp_max_c': h['temp_max_c']})

    if now - last_progress >= HEALTH_EVERY_S:
      last_progress = now
      (OUT / 'progress.json').write_text(json.dumps({
        'elapsed': round(elapsed, 3),
        'inference_seconds': 0.0 if first_infer_elapsed is None else round(elapsed - first_infer_elapsed, 3),
        'big_frames': result['big_model_frames'],
        'window_frames': window_frames,
        'finite_frames': window_finite,
        'camera_frames': result['camera_frames'],
        'thermalStatus': str(sm['deviceState'].thermalStatus),
        'safe': result['safe'],
        'rss_modeld_kb': result['health'][-1]['modeld_rss_kb'] if result['health'] else None,
      }) + '\n')

    if first_infer_elapsed is None:
      if result['camera_frames'] == 0 and elapsed >= 20.0:
        result['stop_reason'] = 'no_camera_frames'
        break
      if elapsed >= LOAD_TIMEOUT_S:
        if 'chestnut did not enumerate' in (OUT / 'modeld.log').read_text():
          result['stop_reason'] = 'production_big_model_wait_timed_out'
        else:
          result['stop_reason'] = 'no_big_model_frame_timeout'
        break
    if elapsed >= TOTAL_TIMEOUT_S:
      result['stop_reason'] = 'total_timeout'
      break
    if any(p.poll() is not None for _, p in children):
      result['stop_reason'] = 'process_exited'
      break
finally:
  for name, child in reversed(children):
    if child.poll() is None:
      os.killpg(child.pid, signal.SIGINT)
    try:
      child.wait(timeout=20)
    except subprocess.TimeoutExpired:
      os.killpg(child.pid, signal.SIGKILL)
      child.wait(timeout=3)
    result[name + '_exit_code'] = child.returncode
  for f in files:
    f.close()
  window = [s for s in result['samples'] if s['infer_s'] <= TARGET_INFER_S + 0.25]
  execs = np.asarray([s['execution_ms'] for s in window], dtype=float)
  gaps_ms = np.diff(np.asarray([s['infer_s'] for s in window], dtype=float)) * 1000.0 if len(window) > 1 else np.asarray([])
  span = float(window[-1]['infer_s']) if window else 0.0
  result['inference_window'] = {
    'first_frame_elapsed_s': round(first_infer_elapsed, 3) if first_infer_elapsed is not None else None,
    'last_infer_s': round(span, 3),
    'num_frames': len(window),
    'finite_frames': int(window_finite),
    'rate_hz': round(len(window) / span, 4) if span > 0 else 0.0,
    'frame_id_gaps': frame_id_gaps,
    'execution_ms': {
      'min': float(execs.min()), 'p50': float(np.percentile(execs, 50)), 'p95': float(np.percentile(execs, 95)),
      'p99': float(np.percentile(execs, 99)), 'max': float(execs.max()), 'mean': float(execs.mean()),
      'over_50ms': int((execs > 50).sum()),
    } if len(execs) else None,
    'max_gap_ms': float(gaps_ms.max()) if len(gaps_ms) else None,
    'mean_gap_ms': float(gaps_ms.mean()) if len(gaps_ms) else None,
    'valid_frames': int(sum(1 for s in window if s['valid'])),
  }
  result['camera_first_frame_elapsed_s'] = round(first_camera_elapsed, 3) if first_camera_elapsed is not None else None
  result['model_first_frame_elapsed_s'] = round(first_model_elapsed, 3) if first_model_elapsed is not None else None
  result['elapsed_seconds'] = time.monotonic() - started

  for key, value in before.items():
    if value is None:
      params.remove(key)
    else:
      params.put_bool(key, bytes.fromhex(value) == b'1', block=True)
  result['parameters_restored'] = True
  result['usb_after'] = get_usb_state()
  result['offroad_after'] = params.get_bool('IsOffroad')
  result['engaged_after'] = params.get_bool('IsEngaged')

  known = [
    ('VIDIOC_CAM_CONTROL error: op_code 266 - errno 19', 'known probe-only: absent driver-camera path; road cameras continue'),
    ('camera first frame sync timed out', 'known probe-only: first sync on absent driver camera; road streams continue'),
    ('sensor2 bringup failed', 'known: sensor2 path not present on this C3'),
  ]
  fatal = [
    ('chestnut did not enumerate', 'fatal: big-model GPU did not enumerate'),
    ('Traceback (most recent call last)', 'fatal: unhandled python exception'),
    ('Segmentation fault', 'fatal: crash'),
    ('core dumped', 'fatal: crash'),
  ]
  import re
  err_re = re.compile(r'(error|exception|traceback|failed|critical|fatal)', re.I)
  scan = {'known_warnings': [], 'fatal': [], 'unexpected': []}
  for name in ('camerad', 'modeld'):
    path = OUT / f'{name}.log'
    if not path.exists():
      continue
    for line in path.read_text(errors='replace').splitlines():
      if not line.strip():
        continue
      hit_known = next((msg for pat, msg in known if pat in line), None)
      hit_fatal = next((msg for pat, msg in fatal if pat in line), None)
      if hit_fatal:
        scan['fatal'].append({'file': name, 'line': line, 'class': hit_fatal})
      elif hit_known:
        scan['known_warnings'].append({'file': name, 'line': line, 'class': hit_known})
      elif err_re.search(line):
        scan['unexpected'].append({'file': name, 'line': line})
  result['log_scan'] = scan
  modeld_log = (OUT / 'modeld.log').read_text(errors='replace')
  m = re.search(r'models loaded in ([0-9.]+)s', modeld_log)
  result['modeld_loaded_seconds'] = float(m.group(1)) if m else None

  rss_series = [h.get('modeld_rss_kb') for h in result['health'] if h.get('modeld_rss_kb')]
  temps_series = [h.get('temp_max_c') for h in result['health'] if h.get('temp_max_c')]
  result['health_summary'] = {
    'samples': len(result['health']),
    'modeld_rss_kb_first': rss_series[0] if rss_series else None,
    'modeld_rss_kb_last': rss_series[-1] if rss_series else None,
    'modeld_rss_kb_max': max(rss_series) if rss_series else None,
    'temp_max_c_first': temps_series[0] if temps_series else None,
    'temp_max_c_last': temps_series[-1] if temps_series else None,
    'temp_max_c_peak': max(temps_series) if temps_series else None,
    'thermal_red_or_danger': any(h.get('thermalStatus') in ('red', 'danger') for h in result['health']),
  }
  result['link_errors_after'] = [d.get('linkErrorCount') for d in result['usb_after'] if d.get('vendorId') == 0x3801 and d.get('productId') == 1]

  window_ok = bool(result['inference_window']['last_infer_s'] >= TARGET_INFER_S - 0.05 and len(window) >= MIN_WINDOW_FRAMES)
  result['checks'] = {
    'safety_ok': bool(result['safe']),
    'param_restored': True,
    'runtime_recognized': result['runtime_recognized'],
    'big_compiled': result['big_compiled'],
    'camera_stream_active': result['camera_frames'] >= 600,
    'inference_window_complete': window_ok and result['stop_reason'] == 'inference_window_complete',
    'no_fallback': result['small_model_frames'] == 0,
    'all_finite': result['nonfinite_big_frames'] == 0,
    'rate_ok': result['inference_window']['rate_hz'] >= 18.0,
    'no_thermal_limit': not result['health_summary']['thermal_red_or_danger'],
    'no_stall': result['stop_reason'] != 'big_output_stalled',
    'exit_ok': result.get('camerad_exit_code') == 0 and result.get('modeld_exit_code') == 0,
    'no_fatal_log': len(scan['fatal']) == 0,
    'offroad_after': bool(result['offroad_after']),
    'not_engaged_after': not bool(result['engaged_after']),
  }
  total_offline = sum(e['duration_s'] for e in result['cpu_offline_events'])
  max_offline = max([e['duration_s'] for e in result['cpu_offline_events']], default=0.0)
  result['checks']['cpu_offline_ok'] = total_offline <= 10.0 and max_offline <= 2.0
  result['status'] = 'PASS' if all(result['checks'].values()) else 'FAIL'
  (OUT / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
  (OUT / 'summary.json').write_text(json.dumps({
    'status': result['status'],
    'stop_reason': result['stop_reason'],
    'inference_window': result['inference_window'],
    'big_model_frames': result['big_model_frames'],
    'small_model_frames': result['small_model_frames'],
    'nonfinite_big_frames': result['nonfinite_big_frames'],
    'camera_frames': result['camera_frames'],
    'modeld_loaded_seconds': result.get('modeld_loaded_seconds'),
    'camerad_exit_code': result.get('camerad_exit_code'),
    'modeld_exit_code': result.get('modeld_exit_code'),
    'health_summary': result['health_summary'],
    'thermal_events': result['thermal_events'],
    'cpu_online_events': len(result['cpu_online_events']),
    'cpu_offline_events': result['cpu_offline_events'],
    'cpu_offline_total_s': round(sum(e['duration_s'] for e in result['cpu_offline_events']), 3),
    'checks': result['checks'],
    'log_scan': {k: len(v) for k, v in scan.items()},
  }, indent=2) + '\n')
  print(json.dumps({k: v for k, v in result.items() if k not in ('samples', 'usb_before', 'usb_after', 'safety_snapshots', 'log_scan', 'health')}, indent=2), flush=True)
