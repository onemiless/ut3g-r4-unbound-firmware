"""Read-only activation proof for the exact 0FEE candidate/R1 write record."""
import argparse,hashlib,json
from pathlib import Path
from pkg.hardware import Session
from spi_core import SPI
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--record',type=Path,required=True)
p.add_argument('--burst',type=int,choices=[3,15],required=True)
p.add_argument('--out',type=Path,required=True)
a=p.parse_args();record=json.loads(a.record.read_text())
assert record['status']=='WRITTEN_TRIPLE_VERIFIED_PENDING_ACTIVATION' and record['restored']
r={'status':'STARTED','expected_burst':a.burst}
with Session() as base:
 spi=SPI(base.transport)
 try:
  data=(base.transport.path/'descriptors').read_bytes();i=0;alt=None;ep=None;bursts=[]
  while i<len(data):
   n=data[i];assert n>=2 and i+n<=len(data)
   if data[i+1]==4:alt=data[i+3];ep=None
   if data[i+1]==5:ep=data[i+2]
   if data[i+1]==0x30 and alt==0 and ep==2:bursts.append(data[i+2])
   i+=n
  r['out_alt0_bursts']=bursts;assert bursts==[a.burst]
  r['usb']=base.transport.identity
  spi.snapshot();r['uid']=spi.uid();assert r['uid']==record['uid']=='4250304833343816113545184c028278'
  assert spi.txn(0x9f,length=3).hex()=='854012' and spi.statuses().hex()=='1c0020'
  r['postboot_sha256']=[]
  for _ in range(3):
   h=hashlib.sha256(spi.read()).hexdigest();assert h==record['target_sha256'];r['postboot_sha256'].append(h)
  r['status']='RUNTIME_DESCRIPTOR_AND_TRIPLE_FLASH_VERIFIED'
 finally:spi.cleanup();r['registers_restored']=True
assert not a.out.exists();a.out.write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(r,indent=2))
