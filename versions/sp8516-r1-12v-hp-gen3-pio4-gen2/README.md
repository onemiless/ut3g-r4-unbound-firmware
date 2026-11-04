# R1-12V-HP-GEN3-PIO4-GEN2

GEN3-PIO4 with the PCIe link target lowered from Gen4 to Gen2:
`raw_pcie_set_target_speed()` writes 01:00.0 LnkCtl2 = 0x0002 before PERST release,
and the fallback retrain runs if the link speed is below 2.

Why: on this ASM2464PDX dock, Gen1 runs BMV6 without -7 but adds too much latency
(camera frames drop at full resolution). Gen3 (GEN3-PIO4) fails BMV6 with AMD -7.
Gen2 is the compromise test. If Gen2 still fails with -7, a firmware race is more likely
than a PHY problem.

Wrapper SHA-256: 9f40b6e5b44b6cb01c064641e540a0afd260e4144b6a1fa8b313b94e887fe4d9 (98016 bytes).
Bundled in the Android flasher 3.3-pio4-gen2 (branch apk-pio4-gen2).

Rebuild: apply the patch to the base used for GEN3-PIO4, then `python3 versions/sp8516-r1/build.py`.

Note: versions/sp8516-r1-12v-hp-gen2 (commit eabf5c7) is the GEN3-based Gen2 build.
It keeps the withdrawn GEN3 endpoint-clear defect. Do not ship it.
