# official-8516-hp2 — PHASE1_DONE, offline candidate

Patch against tinygrad/asm2464pd-firmware
`8516b7687318c087cb1c0493b2af4923691a4511` (`handmade/src/main.c` only).
Parent is official-8516-hp at firmware repo base
`dbdfab9e1502b8eb6359b8cf843947cf7f58f702`.
No device was accessed. Device phase requires coordinator `GO DEVICE`.

Wrapped BIN: **9551 bytes**, SHA-256
`c258eb5b3471911d561d10743aa31d80781b1cc46ec3951518c121a862cc2f2a`.
Product remains exactly `custom 8516b768-CLEAN`.

## Changes relative to hp

The ISR LINK_EVENT branch sets one volatile bit. Main consumes/clears it with
interrupts disabled and stamps a main-owned uint16 millisecond-loop counter.
This avoids torn reads and does not extend the ISR with multi-byte arithmetic.
Mode 1 arms SS detection; only a transition from non-1 into mode 1 clears the
old link latch. A LINK_EVENT during stable mode 1 survives until mode 3 arrives.
Other modes break dwell.

Mode 3 must persist for **65 elapsed sleep(1) ticks** (66 samples, one tick
stricter than hp), and a LINK_EVENT stamp must be within **+/-128 ticks** of its
first sample. Unsigned subtraction handles clock wrap. Events older than 256
ticks expire, and after the positive 128-tick window closes the episode cannot
reset, including after a full clock wrap. Shorter mode-3 pulses never reset.
Reset disables interrupts, increments A, asserts PERST and writes CC31 as hp did.
The CC31 sequence itself is unchanged and its re-enumeration remains unproven.

A rejected episode is counted once after the positive window closes, or when
leaving mode 3 after >=65 elapsed ticks without a qualifying event. Pulses under
65 ticks are not counted. Sustained mode 3 does not repeatedly increment B.
No R-series supervisor, PD changes or re-anchor reset mechanism was imported.
C0 nominal 12000 mV and post-SS SS_FAIL behavior are unchanged from hp.

## Persistent evidence and E4 reads

Bank 0 (`wIndex=0`), existing vendor read `(bmRequestType=0xC0, bRequest=0xE4,
wValue=address, wLength=length)`. Read 5 bytes at 0x5D60:

| Address | Meaning |
| --- | --- |
| 0x5D60–0x5D61 | A: detach resets issued, uint16 little endian |
| 0x5D62–0x5D63 | B: confirmed mode-3 episodes rejected, uint16 little endian |
| 0x5D64 | magic 0xB2 |

Both counters wrap modulo 65536. For an already-open device handle:
`raw = bytes(dev.ctrl_transfer(0xC0, 0xE4, 0x5D60, 0, 5))`;
A=`int.from_bytes(raw[0:2], 'little')`, B=`int.from_bytes(raw[2:4], 'little')`.
This recipe was not run on hardware.

All three objects use uninitialized `volatile __xdata __at(...)` declarations.
Map symbols pin these exact addresses; linked XSEG occupies only 0x0000–0x0008.
Upstream registers.h describes 0x0000–0x5FFF as working memory. No upstream
register definition or fixed buffer overlaps these five bytes: flash/bulk OUT
start at 0x7000, bulk IN at 0x8000, control at 0x9E00, NVMe at 0xA000/0xF000.
PHY bank-1 registers are a separate address space. Headers remain unchanged.
crt0 clears IDATA only, then jumps directly to main; it does not clear XDATA or
run the SDCC XDATA initialization routines. Main only zeros counters on magic
mismatch, then writes the magic. Thus CC31 retention follows the requested
XDATA-retention premise; it is not device-verified. A one-byte magic can match
cold garbage by chance (1/256 for uniform bytes); it is not an infallible cold
boot detector. A is incremented with interrupts disabled. B can be interrupted
between its two byte writes; read the block twice and accept matching values
when collecting evidence (especially around a low-byte rollover).

## Repeatable offline build and verification

Use SDCC **4.6.0 #16555**, sdobjcopy 2.46.0, Make 3.81 and Python 3.14.2.
`package` below is the absolute path to this directory. Do not use flash targets.

```sh
git clone https://github.com/tinygrad/asm2464pd-firmware.git upstream-8516
git -C upstream-8516 checkout 8516b7687318c087cb1c0493b2af4923691a4511
git -C upstream-8516 apply --check "$package/official-8516-hp2.patch"
git -C upstream-8516 apply "$package/official-8516-hp2.patch"
make -C upstream-8516/handmade wrapped 'CFLAGS=-mmcs51 --model-small --opt-code-speed --allow-unsafe-read --std-c99 -Isrc --no-xinit-opt -DGIT_VERSION=\"8516b768-CLEAN\"'
cmp upstream-8516/handmade/build/firmware_wrapped.bin "$package/firmware_wrapped.bin"
strings "$package/firmware_wrapped.bin" | rg '^custom 8516b768-CLEAN$'
```

The above build passed twice in separate upstream worktrees and compared equal.
The actual openpilot flash.py validate_image function was extracted with AST
and executed offline: wrapper length, A5 magic, byte sum and CRC32 all pass.
All original CFLAGS are preserved; only GIT_VERSION is forced, as in T-02.

Exact source and symbolic assembly match hp for do_usb_bulk_in,
handle_usb_bulk_data, handle_usb_control, pcie_read_chunk and pcie_write_chunk.
Normalization removes comments and generated source-scope suffixes only.
Linked addresses can move; this is the same preservation criterion as T-02,
not a claim of identical whole-image bytes or measured runtime throughput.

Repeatable artifacts in workspace `task/T-20261102-04`,
`reports/T-20261102-04/`: build/rebuild logs, linker map/mem, verification.json,
verify.py, replay.py with 13 C polling-loop cases, replay.log, failure cases
written before implementation, and hp-to-hp2.patch. The replay compiles the
actual delivered polling loop with scripted MMIO/timer inputs; it is host-only,
not an 8051/interrupt/hardware emulator. Run `python3 replay.py path/to/main.c`.
Run `python3 verify.py hp-tree hp2-tree package path/to/openpilot/flash.py`.

This stricter heuristic does not establish the cause of earlier spontaneous
losses or prove real unplug. True wall timing includes ISR/loop overhead.
Phase 2 must verify counters across CC31, physical detach/re-enumeration and
idle/load stability; no flash, USB access or device tests occurred in Phase 1.

Round 1 regression: LINK_EVENT on tick 2 while mode 1 remains active, mode 3
from tick 4 for 70 ms, resets on tick 69 (65 elapsed mode-3 ticks). This failed
before the prev_mode fix. Existing recovery/re-arm and all boundary cases pass.
