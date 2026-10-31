# R1-12V (T-20261031-09)

R1 archive `339dc1c` plus exactly one hunk, `r1-12v.patch`, in
`versions/sp8516-r1/source/handmade/src/raw_runtime.inc`. The R1 source in
`../sp8516-r1/` stays unpatched so it still rebuilds R1. Zero reported voltage becomes
12000 mV, 0 mA, supply_fault=0. This board has no INA231; this is not real supply monitoring.
No R2 USB burst, hotplug, bulk-in or Makefile changes. Burst remains 3,
product custom 8516b768-CLEAN, VID/PID 3801:0001.

Build (SDCC 4.6.0 #16555), from the repo root:

```sh
git apply versions/sp8516-r1-12v/r1-12v.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v/r1-12v.patch
```

Before patching, this reproduced the R1 wrapper SHA-256
`df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a`.
No build-environment workaround or source Makefile edit was needed.
Patched wrapper (98016 bytes):
`6b3d8883395cf1b4d585067ba89405402c181d60aa3e3ecc64db4651830898a9`.

Board-specific private full image (not committed):
`628498e6b7847fbaae3f789c303a02a560b681d54bbd2fe31a923351de85171e`.
Hardware acceptance and rollback evidence: workspace report `reports/T-20261031-09/SUMMARY.md`.

FIX round 1 acceptance: standard manager onroad/offroad bench cycles completed
for all three locally downloaded Chestnut bundles (BMV6, CTV3M, LSMV2), each
with >180 seconds of big-model frames at ~20 Hz, no dropped frames reported,
12000 mV / no supply fault / LTSSM 0x78, and READY offroad. Owner confirmed
the final physical icon was green without "!". R1-12V retained. Temporary
bench ignition/noOutput/MOCK scaffolding was reverted; this is bench evidence,
not a real-car driving or controls validation. See workspace round1/results.json.
