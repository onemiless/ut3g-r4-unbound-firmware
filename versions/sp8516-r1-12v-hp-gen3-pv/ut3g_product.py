#!/usr/bin/env python3
"""Read or set the UT3G USB product version record at SPI 0x1F000 (R1-12V-HP-GEN3-PV).

Run as root on the C3, offroad, with modeld stopped (the dock must not be in use):

  ut3g_product.py              # read the record and the current product
  ut3g_product.py 1234abcd     # product becomes "custom 1234abcd-CLEAN"
  ut3g_product.py --clear      # erase the record: back to the built-in 8516b768

A new value applies on the next enumeration: power-cycle the dock (USB + 12 V).
Only set a version after checking the new tinygrad protocol still matches this firmware.
Reuses sunnypilot's chestnut flash.py for all SPI access; only sector 0x1F000 is touched.
"""
import sys
import time

sys.path.insert(0, "/data/openpilot/system/hardware/chestnut")
import flash as F  # noqa: E402

ADDR = 0x1F000


def record(version):
  v = bytes.fromhex(version)
  csum = 0x5A
  for b in v:
    csum ^= b
  return b"UTP" + v + bytes([csum])


def main():
  arg = sys.argv[1] if len(sys.argv) > 1 else None
  if arg not in (None, "--clear") and (len(arg) != 8 or arg.strip("0123456789abcdef")):
    sys.exit("version must be 8 lowercase hex digits, e.g. 8516b768")
  F._deadline = time.monotonic() + F.FLASH_BUDGET
  flash = F.Flash()
  try:
    F.reconnect(flash)
    current = F.stable_read(flash, ADDR, F.SECTOR)
    print(f"record {current[:8].hex()}  product {F.find_chestnut()[2]!r}")
    if arg is None:
      return
    if current[8:] != b"\xff" * (F.SECTOR - 8):
      sys.exit("sector 0x1F000 holds other data, refusing to erase it")
    target = (b"" if arg == "--clear" else record(arg)).ljust(F.SECTOR, b"\xff")
    if current == target:
      print("unchanged")
      return
    F.program_sector(flash, ADDR, target)
    print("written; power-cycle the dock (USB + 12 V) to apply")
  finally:
    flash.close()


if __name__ == "__main__":
  main()
