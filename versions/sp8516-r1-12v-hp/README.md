# R1-12V-HP — T-20261031-11

R1 plus the existing R1-12V voltage hunk, two hotplug state changes and an init
marker. This follows the owner's explicit request to implement before obtaining
loaded-detach reproduction evidence; the actual reported failure's root cause
remains unproven.

- A newly latched link event while MODE3_PENDING re-anchors mode3_since when
  forward uint32 time distance is below half range. This handles wrap and keeps
  the 64-tick confirmation after the latest link event.
- A recovered SS mode-1 link arms the detector and invalidates stale link loss.
- Init writes B1 at XDATA 0x5D6F, in the reserved gap between scratch and state;
  compile-time assertions check the bounds. E4 reads the marker.

No R2 LINK_UP confirmation guard, burst change, USB descriptor change or other
R2 changes. OUT burst 3, product custom 8516b768-CLEAN, VID/PID 3801:0001.

From the repository root, SDCC 4.6.0 #16555:

```sh
python3 versions/sp8516-r1/build.py
# Unchanged R1: df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a
git apply versions/sp8516-r1-12v-hp/r1-12v-hp.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp/r1-12v-hp.patch
```

Wrapper 98016 bytes:
acb71ec4963c10484e5d13348baa3999f073467592d7057f32feed5559e77668.
The base R1 source remains unpatched; apply only the combined HP patch above.

Board-specific source full image (R1-12V):
628498e6b7847fbaae3f789c303a02a560b681d54bbd2fe31a923351de85171e.
Board-specific target full image:
8262d5b489e7e8d4d4bfdd58ca54899689943262d07cc4fbee4effffbf59dc68.
These private full images and triple readbacks stay on the device, outside Git.
Preflight confirmed UID, JEDEC, protection and three identical source reads;
write changed sectors 23,15,14,13,7 and verified target three times.
Post-cold-boot descriptor/burst and three full SPI reads also passed.

One host CC31 activation attempt re-enumerated but retained the old marker 6D;
software reset did not prove activation. Owner then cold-cycled successfully:
marker B1, 5000 Mbps, correct product, LTSSM 78 and C0 e02e000000.
Do not treat SPI readback alone as proof that running RAM code changed.

Host maintenance tool was copied from T-09. Its exact-image guard was repinned
from old R1 to the independently triple-read R1-12V hash above, including its
USB2 rollback target assertion. Erase/program/readback/identity/protection
logic was unchanged. Restore plan pins HP -> the verified R1-12V full image.

Bench evidence, owner hotplug instructions and acceptance limitations live in
the workspace reports/T-20261031-11/. A continuous-load pass does not establish
physical hotplug reliability or validate the R2 LINK_UP assumption.

Unattended bench completed under the revised owner instructions:
BMV6 180.043 s / 3602 frames, CTV3M 180.048 s / 3602 frames,
LSMV2 180.008 s / 3601 frames; then LSMV2 600.032 s / 12001 frames.
All were approximately 20 Hz with maximum reported frameDropPerc 0,
Panda noOutput, controls disabled, LTSSM 0x78, nominal 12000 mV and no
supplyFault. Dock USB devnum stayed 2 and no new dock disconnect/reset/
enumeration events appeared in the per-run kernel logs.
The original reported failure and physical hotplug on this HP build remain
unverified; owner will perform USB-only hotplug with automatic logging later.
