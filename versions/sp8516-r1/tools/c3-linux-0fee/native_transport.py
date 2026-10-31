"""0FEE stock USB BOT register transport; no standalone flashing entry point."""
import ctypes as C
import fcntl
import os
from pathlib import Path
import subprocess
import sys

class Control(C.Structure):
  _fields_ = [('bm',C.c_uint8),('req',C.c_uint8),('value',C.c_uint16),('index',C.c_uint16),('length',C.c_uint16),('timeout',C.c_uint32),('data',C.c_void_p)]

class Bulk(C.Structure):
  _fields_ = [('ep',C.c_uint),('length',C.c_uint),('timeout',C.c_uint),('data',C.c_void_p)]

class Session:
  def __init__(self, device=None):
    self.selected=device
    self.fd=None
    self.driver=None
    self.claimed=False
    self.tag=0

  def offroad(self):
    params=Path('/data/params/d')
    if (params/'IsOffroad').read_bytes().strip()!=b'1' or (params/'IsEngaged').read_bytes().strip()!=b'0':
      raise RuntimeError('C3 must remain offroad and disengaged')

  def __enter__(self):
    if sys.platform!='linux' or os.geteuid()!=0 or C.sizeof(Control)!=24:
      raise RuntimeError('Run with sudo python3 on C3 Linux')
    self.offroad()
    service=subprocess.run(['systemctl','is-active','comma.service'],capture_output=True,text=True)
    if service.returncode!=3 or service.stdout.strip()!='inactive':
      raise RuntimeError('Park first, stop comma.service, then run; script does not stop services or change vehicle state')
    root=Path('/sys/bus/usb/devices')
    candidates=[]
    for p in root.iterdir():
      if (p/'idVendor').exists() and (p/'idProduct').exists():
        pair=(int((p/'idVendor').read_text(),16),int((p/'idProduct').read_text(),16))
        if pair == (0x2065,0x2463):
          candidates.append(p)
    if self.selected:
      p=self.selected.resolve()
      if p not in [x.resolve() for x in candidates]:
        raise RuntimeError('Selected path is not a supported USB bridge')
    else:
      if len(candidates)!=1:
        raise RuntimeError('Select exactly one dock with --device /sys/bus/usb/devices/<port>; candidates='+str(candidates))
      p=candidates[0]
    assert all((p/n).read_text().strip()==v for n,v in {'idVendor':'2065','idProduct':'2463','manufacturer':'ASMedia','product':'ASM246X series','serial':'AAAABBBC0FEE','speed':'5000'}.items()), 'current board identity changed'
    self.path=p
    interfaces=sorted(p.glob(p.name+':*'))
    if not interfaces:
      interfaces=sorted(root.glob(p.name+':*'))
    if not interfaces:
      raise RuntimeError('USB interface not found')
    self.interface=interfaces[0]
    if (self.interface/'bInterfaceNumber').read_text().strip()!='00':
      raise RuntimeError('Interface 0 required')
    self.bot=(self.interface/'bInterfaceClass').read_text().strip()=='08' and (self.interface/'bInterfaceProtocol').read_text().strip()=='50'
    for block in self.interface.rglob('block/*'):
      assert (block/'size').read_text().strip()=='0','nonempty storage'
      dev=(block/'dev').read_text().strip()
      assert all(line.split()[2]!=dev for line in Path('/proc/self/mountinfo').read_text().splitlines()),'mounted'
      assert '/dev/'+block.name not in Path('/proc/swaps').read_text(),'swap'
      owner=subprocess.run(['fuser','/dev/'+block.name],capture_output=True,text=True)
      assert owner.returncode==1 and not owner.stdout.strip(),'storage owner'
    node='/dev/bus/usb/%03d/%03d'%(int((p/'busnum').read_text()),int((p/'devnum').read_text()))
    busy=subprocess.run(['fuser',node],capture_output=True,text=True)
    if busy.returncode!=1 or busy.stdout.strip():
      raise RuntimeError('USB device is in use; stop its monitor/GPU process before maintenance')
    try:
      if (self.interface/'driver').exists():
        self.driver=(self.interface/'driver').resolve()
        if self.driver.name!='usb-storage':
          self.driver=None
          raise RuntimeError('Unexpected kernel USB driver')
        (self.driver/'unbind').write_text(self.interface.name)
      self.fd=os.open(node,os.O_RDWR)
      fcntl.ioctl(self.fd,0x8004550f,(0).to_bytes(4,sys.byteorder))
      self.claimed=True
      if self.bot:
        endpoints=[(int((e/'bEndpointAddress').read_text(),16),int((e/'bmAttributes').read_text(),16)) for e in self.interface.glob('ep_*')]
        self.ep_in=next(a for a,t in endpoints if t&3==2 and a&0x80)
        self.ep_out=next(a for a,t in endpoints if t&3==2 and not a&0x80)
      else:
        # R3 requires this volatile maintenance unlock. R2/R4 acknowledge unknown vendor OUT requests.
        self.request(0x40,0xc4,2464,0,0)
      return self
    except BaseException:
      self.__exit__(None,None,None)
      raise

  def request(self,bm,req,value,index,length):
    buf=C.create_string_buffer(max(1,length))
    actual=fcntl.ioctl(self.fd,0xc0185500,Control(bm,req,value,index,length,3000,C.addressof(buf)))
    if actual!=length:
      raise RuntimeError('USB control short transfer; no write retry')
    return buf.raw[:length]

  def bulk(self,ep,data):
    buf=C.create_string_buffer(data,len(data))
    count=fcntl.ioctl(self.fd,0xc0185502,Bulk(ep,len(data),3000,C.addressof(buf)))
    if count!=len(data):
      raise RuntimeError('BOT short transfer; no write retry')
    return buf.raw

  def control(self,write,address,value=0,length=1):
    if not self.bot:
      return self.request(0x40 if write else 0xc0,0xe5 if write else 0xe4,address,value if write else 0,0 if write else length)
    import struct
    n=0 if write else length
    cdb=struct.pack('>BBBHB',0xe5 if write else 0xe4,value if write else length,0x50,address,0)
    self.tag+=1
    self.bulk(self.ep_out,struct.pack('<IIIBBB16s',0x43425355,self.tag,n,0 if write else 0x80,0,6,cdb))
    data=self.bulk(self.ep_in,bytes(n)) if n else b''
    status=struct.unpack('<IIIB',self.bulk(self.ep_in,bytes(13)))
    if status!=(0x53425355,self.tag,0,0):
      raise RuntimeError('BOT status/tag/residue error; no write retry')
    return data

  def __exit__(self,*args):
    try:
      if self.fd is not None:
        try:
          if self.claimed:fcntl.ioctl(self.fd,0x80045510,(0).to_bytes(4,sys.byteorder))
        finally:os.close(self.fd)
    finally:
      if self.driver and self.interface.exists() and not (self.interface/'driver').exists():
        (self.driver/'bind').write_text(self.interface.name)
