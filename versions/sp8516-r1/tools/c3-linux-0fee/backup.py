# Failures: unsafe state, wrong USB/serial/chip, occupied storage/USB,
# unstable reads, unknown protection, controller restore failure. No erase/program.
import json,hashlib,subprocess
from pathlib import Path
from native_transport import Session
from spi_core import SPI
P=Path(__file__).parent;O=P/'backup-verified';O.mkdir(mode=0o700,exist_ok=False)
r={'status':'STARTED','persistent_writes':0};sha=lambda b:hashlib.sha256(b).hexdigest()
active=subprocess.check_output(['systemctl','is-active','comma.service'],text=True).strip();assert active=='active'
try:
 subprocess.run(['systemctl','stop','comma.service'],check=True,timeout=30)
 with Session() as tr:
  spi=SPI(tr);extra={}
  try:
   spi.snapshot();extra={a:tr.control(False,a)[0] for a in (0xcc33,0xc805)}
   spi.wr(0xcc33,4);spi.wr(0xca81,spi.rd(0xca81)[0]|1);spi.wr(0xc805,2);spi.wr(0xc8a6,4)
   ids=[spi.txn(0x9f,length=3).hex() for _ in range(3)];uids=[spi.uid() for _ in range(3)];status=spi.statuses().hex()
   r.update(jedec=ids,uid_reads=uids,protection=status);assert ids==['854012']*3 and len(set(uids))==1 and status=='1c0020'
   images=[]
   for i in range(3):
    tr.offroad();b=spi.read();(O/f'full-{i}.bin').write_bytes(b);images.append(b);print('full read',i+1,sha(b),flush=True)
   assert len(set(images))==1 and len(images[0])==0x40000
   b=images[0];r.update(status='FULL_FLASH_TRIPLE_BACKUP_VERIFIED',uid=uids[0],bytes=len(b),full_sha256=sha(b),config_sha256=sha(b[:256]),config_serial=b[4:16].decode('ascii'),wrapper_sha256=sha(b[0x100:0x17fe0]))
   assert r['config_serial']=='AAAABBBC0FEE'
  finally:
   spi.cleanup()
   for a,v in extra.items():
    if tr.control(False,a)[0]!=v:tr.control(True,a,v)
   assert all(tr.control(False,a)[0]==v for a,v in extra.items())
   r.update(controller_restored=True,persistent_attempts=spi.persistent_attempts)
finally:
 subprocess.run(['systemctl','start','comma.service'],check=True,timeout=30)
 r['service_after']=subprocess.check_output(['systemctl','is-active','comma.service'],text=True).strip()
 (O/'result.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2),flush=True)
