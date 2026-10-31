"""C3 Linux EP0 transport; require an explicit parked maintenance window."""

import ctypes as C
import fcntl
import os
from pathlib import Path
import subprocess
import sys
import time

from .spi_core import Ctrl, SPI

PRODUCTS = {"R4": "custom ed4e39b7-CLEAN", "UID-R1": "custom ed4e39b7-CLEAN", "SP8516-R1": "custom 8516b768-CLEAN"}

SYSFS = Path('/sys/bus/usb/devices')
PARAMS = Path('/data/params/d')


def offroad():
  observed = {}
  for key in ('IsOffroad', 'IsOnroad', 'IsEngaged'):
    try:
      observed[key] = (PARAMS / key).read_bytes().strip()
    except FileNotFoundError:
      pass
  if any(v not in (b'0', b'1') for v in observed.values()):
    raise RuntimeError('行驶状态格式未知，拒绝操作')
  if observed.get('IsOffroad') == b'0' or observed.get('IsOnroad') == b'1' or observed.get('IsEngaged') == b'1':
    raise RuntimeError('当前Onroad/接管，拒绝操作')
  if observed.get('IsOffroad') != b'1' and observed.get('IsOnroad') != b'0':
    raise RuntimeError('缺少可确认Offroad状态；不得伪造参数绕过')


def candidates(root=SYSFS, recovery_usb2=False):
  found = []
  for path in sorted(root.iterdir()):
    try:
      fields = {n: (path / n).read_text().strip() for n in ('idVendor', 'idProduct', 'manufacturer', 'product', 'serial', 'speed', 'busnum', 'devnum')}
    except (OSError, UnicodeError):
      continue
    identity = (fields['idVendor'], fields['idProduct'], fields['manufacturer'], fields['speed'])
    if identity[:3] == ('3801', '0001', 'tiny') and fields['speed'] in (('12', '480') if recovery_usb2 else ('5000',)) and fields['product'] in PRODUCTS.values():
      found.append((path, fields))
  return found


class Session:
  def __init__(self, recovery_usb2=False):
    self.recovery_usb2 = recovery_usb2

  def __enter__(self):
    self.fd = self.lock = None
    self.deadline = time.monotonic() + 600
    try:
      if sys.platform != 'linux' or os.geteuid() != 0 or C.sizeof(Ctrl) != 24:
        raise RuntimeError('请在C3 Linux使用sudo python3运行')
      offroad()
      self.lock = os.open('/run/lock/ut3g-customer.lock', os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
      fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
      items = candidates(recovery_usb2=self.recovery_usb2)
      if len(items) != 1:
        raise RuntimeError('需要恰好一块受支持的RAW USB3底座；原厂/ROM/未知/多底座不自动处理')
      self.path, self.identity = items[0]
      self.node = f"/dev/bus/usb/{int(self.identity['busnum']):03d}/{int(self.identity['devnum']):03d}"
      self.guard()
      self.fd = os.open(self.node, os.O_RDWR | os.O_NOFOLLOW)
      self.spi = SPI(self)
      return self.spi
    except BaseException:
      self.__exit__()
      raise

  def offroad(self):
    offroad()
    if time.monotonic() > self.deadline:
      raise RuntimeError('维护操作超过600秒，停止新事务')

  def guard(self):
    self.offroad()
    service = subprocess.run(['systemctl', 'is-active', 'comma.service'], capture_output=True, text=True, timeout=3)
    if service.returncode != 3 or service.stdout.strip() != 'inactive':
      raise RuntimeError('comma.service未确认inactive；停车后先停止服务，不修改SP代码')
    if any((self.path / n).read_text().strip() != v for n, v in self.identity.items()):
      raise RuntimeError('USB身份或连接周期变化，拒绝自动重连')
    owners = subprocess.run(['fuser', self.node], capture_output=True, text=True, timeout=3)
    if owners.returncode not in (0, 1) or set(owners.stdout.split()) - {str(os.getpid())}:
      raise RuntimeError('USB仍被其他进程使用；先退出statusd/GPU使用者，不争抢')

  def control(self, write, address, value=0, length=1):
    buf = C.create_string_buffer(max(1, length))
    ctl = Ctrl(0x40 if write else 0xC0, 0xE5 if write else 0xE4, address, value, 0 if write else length, 2000, C.addressof(buf))
    count = fcntl.ioctl(self.fd, 0xC0185500, ctl)
    if count != (0 if write else length):
      raise RuntimeError('USB响应长度错误，停止且不重试')
    return None if write else buf.raw[:length]

  def runtime_read(self, request, length):
    if (request, length) not in ((0xC0, 4), (0xC0, 5), (0xC2, 8)):
      raise ValueError('只允许C0/C2状态读取')
    self.guard()
    buf = C.create_string_buffer(length)
    ctl = Ctrl(0xC0, request, 0, 0, length, 2000, C.addressof(buf))
    if fcntl.ioctl(self.fd, 0xC0185500, ctl) != length:
      raise RuntimeError('运行状态长度错误，不能认定核验通过')
    return buf.raw

  def __exit__(self, *_):
    try:
      if self.fd is not None:
        os.close(self.fd)
        self.fd = None
    finally:
      if self.lock is not None:
        os.close(self.lock)
        self.lock = None
