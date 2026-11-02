# Official 8516 + hotplug + UT3G C0 12 V

T-20261102-02: Phase 1 complete; **Phase 2 BLOCKED during baseline flashing**.
After GO DEVICE, the existing R1-12V-HP dock was initially at 5000 Mbps. One
10-second VBUS cycle returned it at 12 Mbps. Official flash.py --force then
reported 6 unstable SPI reads and 206 page verification failures while trying
to install the local unmodified baseline. Programming reached sectors 0x00000
and 0x01000; no final full-image verification completed. The flasher was killed
to stop repeated erase/program attempts. The candidate below was never flashed.

Final observed state: USB 12 Mbps, product custom 8516b768-CLEAN, LTSSM 0x78,
R1-HP marker B1, C0 e02e000000; manager stopped, VBUS enabled. SPI contents are
partially programmed and not verified complete. No reset or power cycle was
performed after stopping the failed flash. Coordinator-directed recovery is
needed before activation or bench testing. Evidence is in the workspace branch
task/T-20261102-02, reports/T-20261102-02/device/.

Round 2: the physical reconnect watcher ran from 10:49:16 to 11:19:16 UTC
(832 samples; interrupted by an owner-initiated C3XL reboot). After that reboot,
the dock enumerated at 5000 Mbps as **174c:2465 / ASM246X series**, serial
AAAABBBB001C, Mass Storage / SCSI / Bulk-Only. The current device flash.py lists
ROM IDs 174c:2464/2463 and different ROM product strings. Its find_chestnut()
returns no device and in_rom_bootloader() returns false for this identity.
No new flash was attempted and no identity whitelist was overridden. Manager
is active again after the owner's reboot, offroad=true and engaged=false.
Recovery remains blocked pending coordinator confirmation of the actual
identity and an authorized supported recovery path. The earlier 12 Mbps /
manager-stopped observation above is historical, not the final Round 2 state.

Latest recovery attempt (11:28:04 UTC): after the renewed 5000-Mbps recovery
instruction, an exact 174c:2465/product/serial/speed guard and read-only BOT E4
probe passed (B450=78, valid CSW). Upstream's recovery utility supports selecting
a device by USBDEV; the task driver selected this identity by adding it only to
the imported flash.py module's in-memory ROM ID table. The on-device flash.py
file was not changed. Its original recovery path printed `recovery flash done`
and exited 0, but its activation attempt did not re-enumerate the dock.
This acknowledges the ROM write transaction, not a final full-image readback
or an activated baseline. No candidate flash has occurred. Owner cold cycle
is now required before those checks: unplug dock USB and 12 V, wait 10 s,
connect 12 V first then USB, leaving C3XL powered. Watcher PID 12906 is armed
11:29:17–11:59:17 UTC. Raw recovery evidence and the exact task driver are in
workspace reports/T-20261102-02/recovery/. No manual VBUS unplug simulation
was performed; the activation attempt was inside the prescribed flash.py path.

Candidate written at 11:36:01 UTC: after owner cold activation, baseline
returned as custom 8516b768-CLEAN / 5000 Mbps / LTSSM 78 / C0 0000000000.
Three full SPI wrapper reads matched the baseline hash. The candidate then
programmed sectors 0x00000/0x01000/0x02000 and passed original full-span
verification (SHA-256 911abd8dee12e3169f8e9c7efb05fce8b3a9f863490e9e67396ccfcc1c3311a3).
Three additional reads of the actual 9290-byte wrapper all matched candidate
SHA-256 c0eea80e0d180141a638df5ebd25c54fcd0d4b1c9bd0b49a428ca0ad2ef0ba1a.
The span hash includes config/padding; it is not the wrapper hash.

The task process disabled erase/program retries and the VBUS activation call;
the device flash.py source is unchanged. No VBUS cycle was performed. Runtime
remains baseline until a physical cold cycle, proven by still-zero C0 after
writing. Required next step is another dock USB+12 V off for 10 seconds,
12 V first then USB, after this candidate write. Candidate activation, physical
hotplug trials and the 600-second bench remain unverified. Watcher PID 12906
continues until 11:59:17 UTC. Exact driver and SPI evidence are in workspace
reports/T-20261102-02/candidate/.

Upstream: `tinygrad/asm2464pd-firmware` commit
`8516b7687318c087cb1c0493b2af4923691a4511`, directory `handmade/`.
`official-8516-hp.patch` changes only `handmade/src/main.c`:

- Reuse timer-backed `sleep(1)` to sample `(E302 >> 4) & 3` with interrupts enabled.
  Once mode 1 has been observed, 65 consecutive mode-3 samples span at least
  approximately 64 ms. Any other mode clears the dwell count. Then disable
  interrupts, assert PERST and write CPU_RESET_TRIGGER to CC31. `ss_seen` and
  dwell clear on startup, so an absent cable alone does not cause a reset loop.
- After SS has been seen, acknowledge SS_FAIL without latching USB2. First-boot
  USB2 fallback retains the official behavior.
- Per the owner's round-1 decision, either INA read failure or zero voltage
  makes C0 report 12000 mV, 0 mA, fault=0. Valid nonzero INA readings retain the
  official conversions and GPIO fault behavior. Packet layout is unchanged.

Immediate reset while detached is the provisional build choice, not a hardware
result. Phase 2 must determine whether reconnect-triggered reset is needed.
No LINK_EVENT correlation window or other R-series state machine was imported.
Product remains exactly `custom 8516b768-CLEAN` as a compatibility identifier;
it does not mean this patched image is official or unmodified.

## Artifacts and baseline discrepancy

| Wrapped image | Bytes | SHA-256 |
| --- | ---: | --- |
| Candidate `firmware_wrapped.bin` | 9290 | `c0eea80e0d180141a638df5ebd25c54fcd0d4b1c9bd0b49a428ca0ad2ef0ba1a` |
| Local `baseline-unmodified_wrapped.bin` | 9169 | `3874ac38fd55d1f795b71dfe8ce79b45f378d6bbf4f30e3a1f44a0e1fedb4717` |
| Official reference | 9235 | `6fdb1ffc2ee9206ba2bc95a384d88b3346dac47a0524d54a34a5a14cb50132fb` |

The clean upstream build differs from the official reference by -66 bytes;
first body difference is offset 4 (interrupt-vector jump target). Both wrappers
and product strings validate. Forced baseline rebuilding was byte-identical.
Round 1 explicitly accepts this discrepancy and authorizes the local baseline.

The requested provenance investigation took less than 15 minutes:
upstream `.github/workflows/build.yml` uses `ubuntu-latest` and
`apt-get install -y sdcc make python3`, without pinning SDCC. The original
Makefile flags are shown in the build command below. Comma openpilot commit
`a742df61827f8b34eee1af99bbb881201163e472` only updates CHESTNUT_FW_VERSION
and the wrapped BIN; no compiler version or flags are recorded. Its BIN hashes
to the official reference above. An exact toolchain was not identified; no
alternate compiler was installed and no cause of the mismatch is claimed.

## Rebuild

Tools used: SDCC 4.6.0 #16555 (Mac OS X ppc), GNU sdobjcopy 2.46.0,
GNU Make 3.81, Python 3.14.2, macOS 15.6.1 arm64. `objcopy` was absent,
so the unchanged upstream Makefile selected `sdobjcopy`.

Set `package` to this directory's absolute path, then start in a fresh directory:

```sh
package=/Users/mile/work/wt/T-20261031-11-firmware/versions/official-8516-hp
git clone https://github.com/tinygrad/asm2464pd-firmware.git upstream-8516
git -C upstream-8516 checkout 8516b7687318c087cb1c0493b2af4923691a4511
make -C upstream-8516/handmade wrapped
cmp upstream-8516/handmade/build/firmware_wrapped.bin "$package/baseline-unmodified_wrapped.bin"
git -C upstream-8516 apply --check "$package/official-8516-hp.patch"
git -C upstream-8516 apply "$package/official-8516-hp.patch"
make -C upstream-8516/handmade -B wrapped 'CFLAGS=-mmcs51 --model-small --opt-code-speed --allow-unsafe-read --std-c99 -Isrc --no-xinit-opt -DGIT_VERSION=\"8516b768-CLEAN\"'
cmp upstream-8516/handmade/build/firmware_wrapped.bin "$package/firmware_wrapped.bin"
```

All original compiler flags are retained. Only GIT_VERSION is forced, avoiding
the Makefile's DIRTY suffix after applying the patch. No Makefile patch is needed.
A separate clean upstream worktree applied the delivered patch and reproduced
the candidate byte-for-byte (build and cmp exit 0).

Validate candidate, baseline, patch identity and wrappers from this directory:

```sh
python3 - <<'PY'
from pathlib import Path
import hashlib, json, zlib
m = json.loads(Path('manifest.json').read_text())
for a in (m['artifact'], m['baseline']):
    data = Path(a['file']).read_bytes()
    assert len(data) == a['size']
    assert hashlib.sha256(data).hexdigest() == a['sha256']
    n = int.from_bytes(data[:4], 'little')
    assert n <= 0x10000 and len(data) == n + 10
    body = data[4:4+n]
    assert data[4+n] == 0xA5
    assert data[5+n] == sum(body) & 0xFF
    assert data[6+n:] == zlib.crc32(body).to_bytes(4, 'little')
    assert m['product_string'].encode() + b'\0' in body
p = m['hotplug_patch']
assert hashlib.sha256(Path(p['file']).read_bytes()).hexdigest() == p['sha256']
print('PASS: candidate, baseline, patch, wrappers, product')
PY
```

The actual `flash.py validate_image` function was also extracted and executed
against both archived images. Source diffs are limited to main.c. The exact
source text of do_usb_bulk_in, handle_usb_bulk_data and handle_usb_control is
unchanged. Compiler assembly for those functions and pcie_read_chunk /
pcie_write_chunk is identical to the local baseline after removing comments
and generated source-scope suffixes. Corresponding hashes are in manifest.json.
Headers, descriptors and burst configuration are byte-identical upstream source.
Linked machine-code addresses can move; this is not a claim that linked data-path
bytes match the differently built official reference or that FPS is measured.

Failure cases were listed before implementation (recorded in manifest.json).
Build/packaging/static preservation checks passed. Candidate physical detach, reset,
USB2-only host, INA failure behavior, GPU init/copy, LTSSM, 5 Gbps, 180-second
big-model performance and reconnect under load remain untested. Phase 2 must
provide that hardware evidence. No PD/USB4 or host reconnect code was added.
