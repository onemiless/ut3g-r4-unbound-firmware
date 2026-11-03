#!/usr/bin/env python3
"""Compile the real RAW runtime and execute its F2 -> F0 -> PIO -> C2/C3 path in uCsim."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
import sys

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'versions/sp8516-r1/source/handmade/src'
OUT = Path(__file__).resolve().parent
HARNESS = r'''
#define RECOVERY_USERFW 1
#define RECOVERY_RAW_ONLY 1
#define FACTORY_FRONT_CHAINLOAD_RAW 1
#define main firmware_main
#include "main.c"
#undef main
static void setup(uint8_t bm, uint8_t req, uint16_t val, uint16_t idx, uint16_t len) {
  REG_USB_SETUP_BMREQ=bm; REG_USB_SETUP_BREQ=req;
  REG_USB_SETUP_WVAL_L=val; REG_USB_SETUP_WVAL_H=val>>8;
  REG_USB_SETUP_WIDX_L=idx; REG_USB_SETUP_WIDX_H=idx>>8;
  REG_USB_SETUP_WLEN_L=len; REG_USB_SETUP_WLEN_H=len>>8;
  REG_USB_CTRL_PHASE=1; raw_handle_usb_control();
}
void main(void) {
  uint16_t i;
  pio_diag_init();
  dma_dwords=0; raw_stream_mode=0; raw_f0_pending=0;
  raw_fault_active=0; raw_fault_last=0; raw_fault_detail=0;
  setup(0x40,0xf2,0x8001,0x0102,0);
  setup(0x40,0xf0,0x0f20,2,12);
  for(i=0;i<12;i++) DESC_BUF[i]=0;
  DESC_BUF[0]=0xfc; DESC_BUF[1]=0xff; DESC_BUF[2]=0xff; DESC_BUF[3]=0xff;
  DESC_BUF[4]=0x12; DESC_BUF[8]=3;
  REG_USB_CTRL_PHASE=0x10; raw_handle_usb_control();
  setup(0xc0,0xc2,0,0,8);
  for(i=0;i<8;i++) XDATA_REG8(0x6800+i)=DESC_BUF[i];
  for(i=0;i<sizeof(pio_diag);i++) XDATA_REG8(0x6900+i)=((__xdata uint8_t *)&pio_diag)[i];
  setup(0xc0,0xc3,0,0,64);
  for(i=0;i<64;i++) XDATA_REG8(0x6a00+i)=DESC_BUF[i];
  /* Later error, same firmware path, may only change live telemetry. */
  dma_dwords=1; raw_stream_mode=2; do_usb_bulk_in();
  setup(0,9,1,0,0);
  setup(0xc0,0xc3,0xffff,0xffff,512);
  for(i=0;i<64;i++) XDATA_REG8(0x6c00+i)=DESC_BUF[i];
  XDATA_REG8(0x6b00)=0xa5;
  for(;;) {}
}
'''


def main():
  case = sys.argv[1] if len(sys.argv)>1 else 'engine-first'
  assert case in ('engine-first','completion-first','success')
  prefix = case + '-'
  with tempfile.TemporaryDirectory(prefix='pio5-e2e-') as d:
    d = Path(d)
    (d/'h.c').write_text(HARNESS)
    build = subprocess.run(['sdcc','-mmcs51','--model-small','--opt-code-speed','--allow-unsafe-read','--std-c99','--no-xinit-opt','-I'+str(SRC),'--xram-loc','0x0b60','--xram-size','0xa0',str(d/'h.c'),'-o',str(d/'h.ihx')], capture_output=True,text=True)
    (OUT/(prefix+'e2e-build.log')).write_text(build.stdout+build.stderr)
    build.check_returncode()
    commands=['break xram w 0xb254','break xram r 0xb223','break xram w 0x6b00','run']
    statuses = {'engine-first':[(2,0),(1,0x80),(2,0x20),(1,0x40)],
                'completion-first':[(2,0x40),(1,0x80),(2,0x20),(1,0x40)],
                'success':[(2,0)]*4}[case]
    for status, header in statuses:
      commands += [f'set memory xram 0xb296 {status}',f'set memory xram 0xb22a {header}',
                   'set memory xram 0xb224 0x11 0x22 0x33 0x44 0x55 0x66',
                   'set memory xram 0xb284 1','set memory xram 0xb220 0x44 0x33 0x22 0x11','run',
                   'dump /h xram 0x5c00 0x5cff 16','run']
    commands += ['dump /h xram 0x5c00 0x5cff 16','dump /h xram 0x6800 0x6a3f 16','dump /h xram 0x8000 0x800b 16','dump /h xram 0x6c00 0x6c3f 16','quit']
    (OUT/(prefix+'e2e-commands.txt')).write_text('\n'.join(commands)+'\n')
    sim=subprocess.run(['s51','-q','-b','-c','-',str(d/'h.ihx')],input='\n'.join(commands)+'\n',capture_output=True,text=True,timeout=20)
    log=sim.stdout+sim.stderr
    (OUT/(prefix+'e2e-transcript.txt')).write_text(log)
    mem={}
    before_data=[]
    current=None
    for line in log.splitlines():
      m=re.match(r'^0x([0-9a-f]+)\s+((?:[0-9a-f]{2} ){1,16})',line)
      if m:
        addr=int(m[1],16)
        if addr==0x5c00:
          current=bytearray(256); before_data.append(current)
        for i,b in enumerate(bytes.fromhex(m[2])):
          mem[addr+i]=b
          if current is not None and 0x5c00 <= addr+i < 0x5d00: current[addr+i-0x5c00]=b
    data=lambda a,n:bytes(mem[a+i] for i in range(n))
    diag=data(0x5c00,256)
    # Decoder is the public wire contract; no duplicate parser in this harness.
    import importlib.util
    spec=importlib.util.spec_from_file_location('read_pio_diag',ROOT/'scripts/read_pio_diag.py')
    reader=importlib.util.module_from_spec(spec);spec.loader.exec_module(reader)
    result=reader.decode(diag[:reader.SIZE])
    if case == 'success':
      assert result['valid']==0 and result['error_observations']==0
    else:
      first=result['first_error']
      completion=case=='completion-first'
      assert first['status_b296']==(2 if completion else 1)
      assert first['completion_status']==(2 if completion else 4)
      assert first['request']['position']==(0 if completion else 1)
      assert first['request']['chunk_dwords']==3
      assert first['request']['address']==('0x00000012fffffffc' if completion else '0x0000001300000000')
      assert first['owner']==2 and first['dma_dwords']==3 and first['f0_pending']==0
      assert first['request']['f0_entry_owner']==4
      assert first['request']['f0_count']==1 and first['request']['f2_count']==1
      assert first['request']['last_f2']=={'direction':'IN','sectors':1,'start_slot':2,'slots':1}
      assert before_data[0 if completion else 1][1]==2
      assert before_data[0 if completion else 1][reader.FIRST_OFFSET:reader.SIZE]==diag[reader.FIRST_OFFSET:reader.SIZE]
      assert result['error_observations']==(4 if completion else 3)
      assert result['fault_chunk_end']['b296']==2 and result['fault_chunk_end']['b22a']==0x20
    assert diag[reader.FIRST_OFFSET:reader.SIZE]==data(0x6900+reader.FIRST_OFFSET,reader.SIZE-reader.FIRST_OFFSET)
    assert data(0x6a00,64)==data(0x6900,64)
    assert data(0x6800,8)==bytes([1,0,0,0,2,0,0,0] if case=='success' else [1,1,2 if case=='completion-first' else 1,0x20,2,0,0,0])
    assert data(0x8000,12)==bytes.fromhex('11223344')*3
    assert data(0x6c00,64)==bytes(64)
    result['case']=case
    result['status']='PASS_COMPILED_RUNTIME_MMIO_E2E'
    result['limits']='uCsim MMIO injection only; physical USB/PCIe and cold boot are unverified'
    result['transcript_sha256']=hashlib.sha256(log.encode()).hexdigest()
    (OUT/(prefix+'e2e-result.json')).write_text(json.dumps(result,indent=2)+'\n')
    print(result['status'])

if __name__=='__main__':main()
