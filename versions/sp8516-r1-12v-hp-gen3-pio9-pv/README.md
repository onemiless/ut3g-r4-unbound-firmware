# R1-12V-HP-GEN3-PIO9-PV

R1-12V-HP-GEN3-PIO9-F0SNAP plus the GEN3-PV product record: the RAW USB
product string `custom 8516b768-CLEAN` takes its 8 hex digits from SPI
0x1F000 when a valid record is there, so the dock can follow a new
sunnypilot `CHESTNUT_FW_VERSION` without a firmware reflash.

- Record at SPI 0x1F000: `'U' 'T' 'P' v0 v1 v2 v3 csum`,
  `csum = 0x5A ^ v0 ^ v1 ^ v2 ^ v3`. Erased, torn or bad-checksum records
  keep the built-in `8516b768`.
- The firmware only reads the record (`flash_read_product`). Writers (the
  Android flasher) erase/program the sector over E4/E5. A new value applies
  after a dock power cycle.
- Code is the PV hunks of `flash.h` and `usb.h` from T-20261102-12, applied
  unchanged on top of PIO9-F0SNAP. No other changes.

Only set a version after checking that the new sunnypilot/tinygrad protocol
still matches this firmware; the product string is a compatibility gate.

## Build result (2026-11-07, macOS, SDCC 4.6.0)

- Wrapper SHA-256 `8b328e9f90dd2f8ddb431476a8478293c0746a8d5e65f71f18e27e608c6a19c8`, 98,016 bytes.
- Two builds byte-identical. Container 9,373 bytes, 233 free.
- Not bench-tested yet.

```sh
git apply versions/sp8516-r1-12v-hp-gen3-pio9-pv/r1-12v-hp-gen3-pio9-pv.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3-pio9-pv/r1-12v-hp-gen3-pio9-pv.patch
```

The patch is complete (R1-12V-HP + GEN3 + PIO8A + F0SNAP + PV); apply it alone.
