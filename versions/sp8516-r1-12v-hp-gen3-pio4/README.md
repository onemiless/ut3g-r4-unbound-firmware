# R1-12V-HP-GEN3-PIO4

R1-12V-HP-GEN3-PIO3 plus: the official Gen4 target speed is written to ASM
downstream port 01:00.0 LnkCtl2 before PERST is released, so the first link
training already reaches Gen3 x2. GEN3 trained Gen1 x2 first (the vendor
front-end leaves the target at Gen1) and then retrained after L0.

- Before `REG_PCIE_PERST_CTRL = 0x00`: 00:00.0 bus numbers and 01:00.0
  LnkCtl2 = 0x0004 (same writes as GEN3, earlier).
- After stable L0: if REG_PHY_PCIE_LINK_INFO speed is still below 3, the old
  GEN3 retrain runs as a fallback, so the result is never worse than PIO3.
- Link marker at XDATA 0x5D6E (vendor IN E4): low nibble = link speed at the
  first stable L0, 0x10 = early write done, 0x80 = fallback retrain ran.
  0x13 means the link came up Gen3 in one training.

Build from the repository root with SDCC 4.6.0 #16555:

```sh
git apply versions/sp8516-r1-12v-hp-gen3-pio4/r1-12v-hp-gen3-pio4.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3-pio4/r1-12v-hp-gen3-pio4.patch
```

The patch already contains all GEN3-PIO3 changes.

## Build result (2026-11-04, macOS, SDCC 4.6.0 #16555)

- The same toolchain rebuilt GEN3-PIO3 byte-identical (`45401efb…3d53`).
- `UT3G_SP8516_UNBOUND_R1_OFFLINE.bin`: 98,016 bytes, SHA-256
  `b796a3d0c055748fd95b8fb24743db93ec94066c9de6490f68e586cfd231d53a`.
- RAW body 14,227 bytes (PIO3: 14,168); container free 541 bytes.

Status: offline candidate, not yet flashed or bench-tested.
