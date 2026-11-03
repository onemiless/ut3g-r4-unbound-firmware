#!/usr/bin/env python3
"""Read PIO5 diagnostics without claiming/resetting USB or changing firmware state."""
import argparse
import ctypes as C
import ctypes.util
import hashlib
import json
from pathlib import Path
import struct

REGS = [
  0xB224, 0xB225, 0xB226, 0xB227, 0xB228, 0xB229, 0xB22A, 0xB22B,
  0xB22C, 0xB22D, 0xB284, 0xC412, 0xC413, 0xC414, 0xC415, 0xC420,
  0xC421, 0xC422, 0xC423, 0xC424, 0xC425, 0xC426, 0xC427, 0xC428,
  0xC429, 0xC42A, 0xC42B, 0xC42C, 0xC42D, 0x9007, 0x9008, 0x9091,
  0x9093, 0x9094, 0x910D, 0x910E, 0x9118, 0x9300, 0x9301, 0x9302,
]
FIRST_OFFSET = 53
SIZE = 101 + len(REGS)
PHASES = {0:'idle', 1:'request prepared', 2:'polling', 3:'reading DATA', 4:'chunk ended'}


def request(data, offset):
  event, seq, f0, f2, pos, length = struct.unpack_from('<IIIIHH', data, offset)
  h = data[offset+20:offset+36]
  val, idx = struct.unpack_from('<HH', data, offset+37)
  return dict(event_seq=event, request_seq=seq, f0_count=f0, f2_count=f2,
              position=pos, chunk_dwords=length,
              address=f'0x{int.from_bytes(h[12:16], "big"):08x}{int.from_bytes(h[8:12], "big"):08x}',
              header_b210_b21f=h.hex(), f0_entry_owner=data[offset+36],
              last_f2=dict(direction='IN' if val & 0x8000 else 'OUT', sectors=val & 0x7fff,
                           start_slot=idx & 255, slots=(idx >> 8) or 1))


def decode(data):
  if len(data) != SIZE or data[0] != 1 or data[1] not in (0, 1, 2):
    raise ValueError('Not a complete PIO5 diagnostic ABI v1 response')
  result = dict(version=data[0], valid=data[1], phase=PHASES.get(data[3], data[3]),
                last_observed_b296=data[4], error_observations=struct.unpack_from('<I', data, 8)[0],
                live_request=request(data, 12),
                fault_chunk_end=dict(valid=bool(data[5]), b296=data[6], b22a=data[7]))
  if data[1] == 2:
    regs = dict(zip(REGS, data[101:]))
    result['first_error'] = dict(reason={1:'engine error',2:'failed completion'}[data[2]],
       status_b296=data[FIRST_OFFSET], completion_status=regs[0xB22A] >> 5,
       request=request(data, FIRST_OFFSET+1), dma_dwords=struct.unpack_from('<I', data, 95)[0],
       owner=data[99], f0_pending=data[100], registers={f'{a:04X}':v for a,v in regs.items()})
  result['raw_hex'] = data.hex()
  result['raw_sha256'] = hashlib.sha256(data).hexdigest()
  return result


def read_usb(vid, pid):
  lib = C.CDLL(ctypes.util.find_library('usb-1.0') or 'libusb-1.0.so.0')
  lib.libusb_init.argtypes = [C.POINTER(C.c_void_p)]
  lib.libusb_open_device_with_vid_pid.argtypes = [C.c_void_p, C.c_uint16, C.c_uint16]
  lib.libusb_open_device_with_vid_pid.restype = C.c_void_p
  lib.libusb_control_transfer.argtypes = [C.c_void_p, C.c_uint8, C.c_uint8, C.c_uint16, C.c_uint16,
                                         C.c_void_p, C.c_uint16, C.c_uint]
  lib.libusb_close.argtypes = [C.c_void_p]
  lib.libusb_exit.argtypes = [C.c_void_p]
  ctx = C.c_void_p()
  rc = lib.libusb_init(C.byref(ctx))
  if rc: raise RuntimeError(f'libusb_init: {rc}')
  handle = None
  try:
    handle = lib.libusb_open_device_with_vid_pid(ctx, vid, pid)
    if not handle: raise RuntimeError(f'Cannot open {vid:04x}:{pid:04x}; use sudo and check enumeration')
    chunks = []
    for offset in range(0, SIZE, 64):
      count = min(64, SIZE-offset)
      buf = (C.c_ubyte * count)()
      rc = lib.libusb_control_transfer(handle, 0xC0, 0xC3, offset, 0, buf, count, 3000)
      if rc != count: raise RuntimeError(f'C3 at {offset}: expected {count} bytes, got {rc}; no reset/retry')
      chunks.append(bytes(buf))
    return b''.join(chunks)
  finally:
    if handle: lib.libusb_close(handle)
    lib.libusb_exit(ctx)


def main():
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument('--output', type=Path, required=True, help='New JSON evidence path (raw bytes/hash included)')
  parser.add_argument('--input', type=Path, help='Decode saved raw ABI bytes instead of USB')
  parser.add_argument('--vid', type=lambda s:int(s,0), default=0x3801)
  parser.add_argument('--pid', type=lambda s:int(s,0), default=0x0001)
  args = parser.parse_args()
  if args.output.exists(): raise FileExistsError(args.output)
  data = args.input.read_bytes() if args.input else read_usb(args.vid,args.pid)
  result = decode(data)
  result['read_consistency'] = 'Read after workload stops; live fields span control pages. Frozen first_error is immutable.'
  text = json.dumps(result, indent=2)+'\n'
  with args.output.open('x') as f: f.write(text)
  print(text, end='')

if __name__ == '__main__': main()
