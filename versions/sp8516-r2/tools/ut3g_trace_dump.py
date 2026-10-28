#!/usr/bin/env python3
"""Read-only dump of the RAW event trace (XDATA 0x5E00) after a UT3G drop.

Run on the C3 right after the dock re-enumerates, WITHOUT power-cycling it:
the trace survives a CPU reset but not a power loss. Only E4 (XDATA read),
C0 and C2 are issued; nothing is written to the dock.

  python3 ut3g_trace_dump.py            # needs tinygrad on PYTHONPATH

Verdict:
  last reset_reason == 2 (PHYSICAL_DETACH)  -> firmware hot-plug detector reset the chip
  boot_epoch advanced, no RESET_REQUEST     -> chip reset without firmware asking (brown-out / watchdog)
  header invalid / epoch 1                  -> trace wiped: power was lost
"""
import struct
from tinygrad.runtime.support.usb import USB3

EVENTS = {1: "BOOT", 2: "RAW_START", 3: "POLL_CHANGE", 4: "USB_BUS_RESET", 5: "USB_LINK", 6: "USB_SS_FAIL",
          7: "F3_ON_REQUEST", 8: "F3_ON_L0", 9: "F3_ON_FAULT", 10: "F3_OFF", 11: "RESET_REQUEST",
          12: "HOST_MARKER", 13: "LINK_LOSS_LATCH", 14: "USB2_FALLBACK_PRE", 15: "USB2_FALLBACK_APPLIED",
          16: "MODE3_EDGE", 17: "MODE3_CANCEL", 18: "SHADOW_4MS", 19: "SHADOW_8MS", 20: "SHADOW_16MS",
          21: "SHADOW_32MS", 22: "SHADOW_64MS", 23: "LED_WOULD_RED"}
FIELDS = ("persona reset_reason usb_periph usb_phy_91c0 usb_link_91d1 usb_buf_9300 usb_status_9100 "
          "cc81 cc91 cc99 phy_mode_e302 int_c806 int_c80a ltssm perst dma flags").split()

def xread(usb, addr, n):
  out = b""
  while len(out) < n:
    k = min(0xFF, n - len(out))
    out += bytes(usb.control_read(0xE4, k, value=addr + len(out)))
  return out

def main():
  devs = USB3.list_devices(0x3801, 0x0001) or USB3.list_devices(0xADD1, 0x0001)
  assert devs, "no UT3G RAW device (3801:0001 / ADD1:0001)"
  usb = USB3(devs[0][0])
  print("product:", usb.product)
  print("C0 status:", bytes(usb.control_read(0xC0, 5)).hex(), " C2 fault:", bytes(usb.control_read(0xC2, 8)).hex())
  print("LTSSM B450:", xread(usb, 0xB450, 1).hex())
  raw = xread(usb, 0x5E00, 24 + 22 * 20)
  magic, inv, ver, esz, cap, widx, count, flags, epoch, tick, dropped, _ = struct.unpack_from("<IIBBBBBBHIHH", raw)
  if magic != 0x31545645 or inv != (~magic & 0xFFFFFFFF):
    print("trace header invalid -> power was lost or RAW not built with trace"); print(raw[:24].hex()); return
  print(f"boot_epoch={epoch} count={count} write_index={widx} tick={tick} dropped={dropped}")
  start = (widx - count) % cap
  for i in range(count):
    e = raw[24 + 22 * ((start + i) % cap):][:22]
    t, ev = struct.unpack_from("<IB", e)
    print(f"{t:10d} {EVENTS.get(ev, ev):22s}", " ".join(f"{k}={v:02x}" for k, v in zip(FIELDS, e[5:])))
  print("hotplug state 0x5D50:", xread(usb, 0x5D50, 0x40).hex())
  print("factory_front state 0x5FF0:", xread(usb, 0x5FF0, 16).hex())

if __name__ == "__main__":
  main()
