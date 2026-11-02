# R1-12V-HP-GEN3 — T-20261102-10

R1-12V-HP plus one fix: after RAW PCIe link training reaches L0, the firmware
restores the official PCIe target speed on the ASM downstream port and retrains.

Root cause (T-20261102-08/09): the vendor factory front-end that R1 chainloads
through leaves 01:00.0 LnkCtl2 target speed = Gen1, so the ASM<->GPU link trains
Gen1 x2. Official firmware never runs the front-end, keeps target Gen4 and trains
Gen3 x2 (01:00.0 LnkCap max is Gen3). The 7.47 MB copy took 31.4/47.0 ms
(copy-in/out p50) at Gen1 and 24.8/33.7 ms after a host-side target=4 + retrain
on the same R1 boot.

Change (raw_runtime.inc only, `raw_runtime_pcie_power_on`, once L0 is stable):
- type 0 config write 00:00.0 0x18 = 0x00040100 (bus numbers tinygrad programs),
- type 1 config write 01:00.0 0xB0 LnkCtl2 = 0x0004 (FAST value),
- type 1 config write 01:00.0 0x90 LnkCtl = 0x0020 (retrain), then 50 ms.
Config addresses follow tinygrad `pcie_cfg_req` (bus in address bits 31:24).

Build from the repository root with SDCC 4.6.0 #16555:

```sh
git apply versions/sp8516-r1-12v-hp-gen3/r1-12v-hp-gen3.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3/r1-12v-hp-gen3.patch
```

The patch already contains the R1-12V-HP changes; do not apply r1-12v-hp.patch too.
