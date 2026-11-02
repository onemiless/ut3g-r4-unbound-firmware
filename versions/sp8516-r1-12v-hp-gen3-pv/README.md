# R1-12V-HP-GEN3-PV — T-20261102-12

R1-12V-HP-GEN3 plus a USB product version read from SPI, so the dock can
follow a new sunnypilot `CHESTNUT_FW_VERSION` without a firmware reflash.

- SPI 0x1F000 (4 KiB sector, between the 0x100 image slot that ends at
  0x17FE0 and image1 at 0x20000) holds an 8-byte record, the same format as
  the earlier R3 design and the flasher APK / `ut3g_product.py`:
  `'U' 'T' 'P' v0 v1 v2 v3 csum`, `csum = 0x5A ^ v0 ^ v1 ^ v2 ^ v3`.
- RAW GET_DESCRIPTOR(product) builds `custom 8516b768-CLEAN` and replaces the
  8 hex digits with v0..v3 when the record is valid. Erased (all 0xFF), torn
  or bad-checksum records keep the built-in `8516b768`.
- The firmware only READS the record (`flash_read_product`, same SPI READ
  path as the OTP serial). It adds no SPI write code, no write protection
  and no unlock request: unlike R3, any host can still reflash the dock.
- Writers erase/program the sector over E4/E5 like `flash.py` does
  (Flash.erase_sector + Flash.program). A new value applies on the next
  enumeration (power-cycle the dock).

Only set a version after checking that the new tinygrad/sunnypilot protocol
still matches this firmware; the product string is a compatibility gate.

Build (SDCC 4.6.0 #16555), from the repository root:

```sh
git apply versions/sp8516-r1-12v-hp-gen3-pv/r1-12v-hp-gen3-pv.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3-pv/r1-12v-hp-gen3-pv.patch
```

The patch already includes R1-12V-HP and GEN3; apply it alone.
