# Stop gates: unsafe state, changed UID/chip/source, unstable readback, unexpected
# sectors, failed protection/register restore. No blind erase/program retries.
import sys,json,hashlib,pathlib,os
from native_transport import Session as NativeSession
from pkg.hardware import Session as RawSession
import argparse
from spi_core import SPI
sha=lambda b:hashlib.sha256(b).hexdigest()
parser=argparse.ArgumentParser(description='0FEE hash-pinned R1/candidate update; no automatic write retry')
parser.add_argument('--plan',type=pathlib.Path,required=True)
parser.add_argument('--out',type=pathlib.Path,required=True)
parser.add_argument('--write',action='store_true')
parser.add_argument('--native',action='store_true',help='Explicit native/BOT recovery, never automatic')
parser.add_argument('--recover-usb2',action='store_true',help='RAW USB2 restore to exact R1 only')
args=parser.parse_args()
plan=json.loads(args.plan.read_text())
write=args.write
out=args.out;out.mkdir(mode=0o700,exist_ok=False)
r={'status':'STARTED','write':write,'completed_sectors':[]}
def save():
 f=out/'result.tmp';f.write_text(json.dumps(r,indent=2));os.replace(f,out/'result.json')
source_path=args.plan.parent/plan['source_file']
target_path=args.plan.parent/plan['target_file']
expected_source=source_path.read_bytes();expected_target=target_path.read_bytes()
assert len(expected_source)==len(expected_target)==0x40000
assert sha(expected_source)==plan['source_sha256'] and sha(expected_target)==plan['target_sha256']
assert expected_source[:256]==expected_target[:256] and expected_source[0x17fe0:]==expected_target[0x17fe0:]
assert expected_source[4:16]==b'AAAABBBC0FEE'
assert 'eb656815787ee0a3dfa844879c55134d58ccea339a8f49bd57dc7c164e5fb525' in (plan['source_sha256'],plan['target_sha256'])
if args.recover_usb2:
 assert not args.native and plan['target_sha256']=='eb656815787ee0a3dfa844879c55134d58ccea339a8f49bd57dc7c164e5fb525'
with (NativeSession() if args.native else RawSession(recovery_usb2=args.recover_usb2)) as session:
 transport=session if args.native else session.transport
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
  source=images[0];assert source==expected_source
  target=expected_target
  order=[i for i in range(64) if source[i*4096:(i+1)*4096]!=target[i*4096:(i+1)*4096]]
  assert order, 'source and target must differ'
  order=list(reversed([i for i in order if i!=0]))+([0] if 0 in order else [])
  assert order==plan['order']
  assert plan['uid']==uid
  (out/'target-full.bin').write_bytes(target)
  r.update(uid=uid,source_sha256=sha(source),target_sha256=sha(target),wrapper_sha256=sha(target[256:0x17fe0]),order=order,status='PREFLIGHT_PASS');save()
  if write:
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
