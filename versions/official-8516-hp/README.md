# Official 8516 hotplug + UT3G nominal C0 — not accepted yet

Candidate SPI and activation are verified. A 600-second high-mode bench passed,
but the dock later disappeared without operator cable/power changes. The auto
attempt never initialized the GPU because USB was absent. Physical hotplug
acceptance remains incomplete; current status is BLOCKED_NEEDS_OWNER.

Upstream: tinygrad/asm2464pd-firmware commit
8516b7687318c087cb1c0493b2af4923691a4511, handmade/.
Patch changes only handmade/src/main.c (26 insertions, 4 deletions):

- Timer-backed sleep(1) samples E302. After mode 1, 65 consecutive mode-3 samples
  disable interrupts, assert PERST and trigger CC31 CPU reset immediately.
- SS_FAIL after SS was seen is acknowledged without latching USB2. First-boot
  USB2 fallback remains official.
- Per owner decision, INA read failure or zero voltage reports 12000 mV,
  0 mA and fault=0. Valid nonzero INA conversion/GPIO behavior is preserved.

The immediate-reset timing choice is not accepted as proven hotplug recovery.
Source text and symbolic assembly of bulk/control/PCIe data functions remain
identical to the local baseline (apart from generated source-scope suffixes and
comments); headers/descriptors/burst are unchanged. Linked addresses can move.
Product custom 8516b768-CLEAN is the requested compatibility identifier.

| Wrapped image | Bytes | SHA-256 |
| --- | ---: | --- |
| firmware_wrapped.bin | 9290 | c0eea80e0d180141a638df5ebd25c54fcd0d4b1c9bd0b49a428ca0ad2ef0ba1a |
| baseline-unmodified_wrapped.bin | 9169 | 3874ac38fd55d1f795b71dfe8ce79b45f378d6bbf4f30e3a1f44a0e1fedb4717 |
| Official reference | 9235 | 6fdb1ffc2ee9206ba2bc95a384d88b3346dac47a0524d54a34a5a14cb50132fb |

Baseline mismatch was accepted by coordinator round 1. Upstream CI uses
ubuntu-latest/unpinned apt SDCC. Comma commit a742df61827f8b34eee1af99bbb881201163e472
contains the official reference but no compiler provenance. Root cause of the
66-byte difference is unproven. Toolchain used: SDCC 4.6.0 #16555, GNU sdobjcopy
2.46.0, Make 3.81, Python 3.14.2 on macOS 15.6.1 arm64.

## Rebuild

From a fresh directory with those tools; set package to this package directory:

```sh
git clone https://github.com/tinygrad/asm2464pd-firmware.git upstream-8516
git -C upstream-8516 checkout 8516b7687318c087cb1c0493b2af4923691a4511
make -C upstream-8516/handmade wrapped
cmp upstream-8516/handmade/build/firmware_wrapped.bin "$package/baseline-unmodified_wrapped.bin"
git -C upstream-8516 apply "$package/official-8516-hp.patch"
make -C upstream-8516/handmade -B wrapped 'CFLAGS=-mmcs51 --model-small --opt-code-speed --allow-unsafe-read --std-c99 -Isrc --no-xinit-opt -DGIT_VERSION=\"8516b768-CLEAN\"'
cmp upstream-8516/handmade/build/firmware_wrapped.bin "$package/firmware_wrapped.bin"
```

All original compiler flags remain; GIT_VERSION alone is forced to avoid DIRTY.
A separate clean worktree reproduced the candidate byte-for-byte. Manifest
records wrapper/patch/input hashes and source/assembly preservation checks.
Wrapper validation uses length + body + A5 + byte sum + body CRC32.

## Device evidence

Device xpilot HEAD b07641bf50fbc635b3ee7a8b6b508110634dca54, native 1928x1208
camerad. Candidate was written at 5000 Mbps, full programmed span verified,
and three independent actual 9290-byte SPI wrapper reads matched the BIN hash.
The span hash (config/padding included) is
911abd8dee12e3169f8e9c7efb05fce8b3a9f863490e9e67396ccfcc1c3311a3.
After owner cold activation: custom product, 5000 Mbps, LTSSM 78,
C0 e02e000000. AMD initialization and a 4096-byte copy round trip passed.

High-mode standard-manager bench, real dual-camera input, 600-second command:

- Observed interval 599.966987 s; 12000/12000 publications big=true.
- 20.001100 Hz; execution p50/p95 45.390839/46.242064 ms.
- Maximum frameDropPerc 0; dock enumerations/resets/disconnects during window 0.
- Fresh LTSSM always 78; reported nominal voltage 12000, no supplyFault.
- Panda noOutput, controlsAllowed=false and selfdrive disabled throughout.
- One startup big-model load failure at ignition+67.27 s, 58.77 s before capture.
  No AMD/model fallback match within the measurement window.

At 12:01:15 UTC, after capture ended, kernel logged an unsolicited dock USB
disconnect; owner states USB and 12 V were not touched. The auto manager log
begins later (mono 3049.73 versus disconnect mono 2716.25). Auto never reached
AMD initialization: wait_for_chestnut timed out. Partial diagnostics contain
3278 small-model publications and zero big=true; they are not an auto/high GPU
comparison. Live ox03c10 camera frames and native-size Y-plane PNG previews
were captured during that attempt.

Owner later unplugged both USB and 12 V; no USB device returned. One host DWC3
unbind recovery attempt faulted in msm_dwc3_perf_vote_work and the host rebooted
unexpectedly; this method must not be repeated on this kernel. A subsequent
explicitly owner-authorized C3XL reboot completed but still showed only root
hubs. No further firmware writes or VBUS simulations were made. Normal
manager/source/params were restored; only the bundled candidate file remains
tracked-dirty on device. Firmware remains the candidate in SPI.

Five planned physical hotplug/GPU-copy trials, onroad physical unplug behavior,
and a valid auto GPU comparison remain pending. Root cause of the USB loss is
not established; stable steady-state throughput does not prove hotplug success.
Evidence, scripts, raw captures, camera proof and recovery history are in
onemiless/claude-codex-workspace task/T-20261102-02, reports/T-20261102-02/.
