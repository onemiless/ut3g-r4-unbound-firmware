import json,time,pathlib,hashlib
from pkg.hardware import Session
P=pathlib.Path(__file__).parent
record=json.loads((P/'r1-write/result.json').read_text())
assert record['status']=='WRITTEN_TRIPLE_VERIFIED_PENDING_ACTIVATION' and record['restored']
r={'method':'read-only verification after user-confirmed external power and USB disconnect/reconnect'}
with Session() as spi:
 try:
  path=spi.transport.path
  data=(path/'descriptors').read_bytes();i=0;ep=None;bursts=[]
  while i<len(data):
   n=data[i];assert n>=2
   if data[i+1]==5:ep=data[i+2]
   if data[i+1]==0x30 and ep==2:bursts.append(data[i+2])
   i+=n
  r['out_bursts']=bursts;assert bursts and bursts[0]==3,'R1 runtime descriptor not activated'
  r['usb']=spi.transport.identity;spi.snapshot();r['uid']=spi.uid()
  assert r['uid']==record['uid']
  r['postboot_sha256']=[]
  for j in range(3):
   b=spi.read();h=hashlib.sha256(b).hexdigest();assert h==record['target_sha256'];r['postboot_sha256'].append(h)
  r['status']='R1_RUNTIME_AND_FLASH_VERIFIED'
 finally:spi.cleanup();r['registers_restored']=True
(P/'activation.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))
