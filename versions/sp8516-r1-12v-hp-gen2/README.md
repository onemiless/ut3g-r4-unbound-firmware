# R1-12V-HP-GEN2

R1-12V-HP-GEN3 with one change: the downstream port 01:00.0 LnkCtl2 target
speed is 0x0002 (Gen2) instead of 0x0004. Everything else matches GEN3. The
link first trains Gen1 to L0, then retrains to Gen2 and waits 50 ms.

Purpose: GEN3 and later builds fail BMV6 with "AMD failed with -7". Gen1
builds run BMV6 but are too slow for the camera at full resolution. This
build tests whether Gen2 avoids -7 with enough bandwidth.

Wrapper SHA-256: 950b2b7c359a5f8a89875f7ce874c8330d269119980d416a1772800eeac62c69 (98,016 bytes).
The same script rebuilt GEN3 byte-identical to its archived SHA (11c76538...),
so the only binary difference from GEN3 comes from the LnkCtl2 constant.

Build from the repository root with SDCC 4.6.0 #16555:

```sh
git apply versions/sp8516-r1-12v-hp-gen2/r1-12v-hp-gen2.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen2/r1-12v-hp-gen2.patch
```

The patch already contains the R1-12V-HP and GEN3 changes; do not apply them too.

Status: built offline, not tested on hardware yet.
