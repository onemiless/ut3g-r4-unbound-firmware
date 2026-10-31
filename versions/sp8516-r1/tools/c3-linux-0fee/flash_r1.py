# Stop gates: unsafe state, changed UID/chip/source, unstable readback, unexpected
# sectors, failed protection/register restore. No blind erase/program retries.
import sys,json,hashlib,pathlib,os
from native_transport import Session
from spi_core import SPI
P=pathlib.Path(__file__).parent
sha=lambda b:hashlib.sha256(b).hexdigest()
write='--write' in sys.argv
out=P/('r1-write' if write else 'r1-preflight');out.mkdir(mode=0o700,exist_ok=False)
r={'status':'STARTED','write':write,'completed_sectors':[]}
def save():
 f=out/'result.tmp';f.write_text(json.dumps(r,indent=2));os.replace(f,out/'result.json')
wrapper=(P.parents[1]/'firmware/UT3G_SP8516_UNBOUND_R1.bin').read_bytes()
assert len(wrapper)==98016 and sha(wrapper)=='df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a'
with Session() as transport:
 spi=SPI(transport)
 extra={}
 try:
  spi.snapshot();extra={a:spi.transport.control(False,a)[0] for a in (0xcc33,0xc805)}
  uid=spi.uid();assert uid=='4250304833343816113545184c028278'
  assert spi.txn(0x9f,length=3).hex()=='854012'
  assert spi.statuses().hex()=='1c0020'
  images=[]
  for i in range(3):
   spi.transport.offroad();b=spi.read();images.append(b);(out/f'before-{i}.bin').write_bytes(b)
  assert len(set(images))==1
  source=images[0];assert sha(source)=='016df119f42ccb841745ba7d3eece73bbf538fff7e7f3113e72ec794d04316bb'
  target=source[:256]+wrapper+source[0x17fe0:]
  order=[i for i in range(64) if source[i*4096:(i+1)*4096]!=target[i*4096:(i+1)*4096]]
  assert order==[0,7,10,11,13,14,15,23]
  order=list(reversed([i for i in order if i!=0]))+[0]
  (out/'target-full.bin').write_bytes(target)
  r.update(uid=uid,source_sha256=sha(source),target_sha256=sha(target),wrapper_sha256=sha(wrapper),order=order,status='PREFLIGHT_PASS');save()
  if write:
   plan=json.loads((P/'plan.json').read_text())
   assert plan['status']=='PREFLIGHT_PASS' and plan['restored']
   assert all(plan[k]==r[k] for k in ('uid','source_sha256','target_sha256','order'))
   r['status']='WRITE_INTENT';save();spi.unlock(order)
   for sector in order:
    spi.transport.offroad();a=sector*4096;r.update(status='SECTOR_INTENT',sector=sector);save()
    assert spi.read(a,4096)==source[a:a+4096]
    spi.erase(a)
    for n in range(0,4096,128):
     data=target[a+n:a+n+128]
     if data!=b'\xff'*128:spi.program(a+n,data)
    assert spi.read(a,4096)==target[a:a+4096]
    r['completed_sectors'].append(sector);save();print('verified sector',sector,flush=True)
   for i in range(3):
    actual=spi.read();(out/f'after-{i}.bin').write_bytes(actual);assert actual==target
   r.update(status='WRITTEN_TRIPLE_VERIFIED_PENDING_ACTIVATION',config_preserved=True,tail_preserved=True)
 except BaseException as e:
  r.update(status='FAILED_NO_RETRY',error=repr(e));raise
 finally:
  try:
   spi.cleanup()
   for a,v in extra.items():
    if spi.transport.control(False,a)[0]!=v:spi.transport.control(True,a,v)
   assert all(spi.transport.control(False,a)[0]==v for a,v in extra.items())
   assert spi.statuses().hex()=='1c0020'
   spi.cleanup();r.update(restored=True,persistent_attempts=spi.persistent_attempts)
  finally:save();print(json.dumps(r,indent=2),flush=True)
