# R1-12V-HP-GEN3-PIO

R1-12V-HP-GEN3 plus one fix: PIO error paths no longer clear the bulk endpoints.

Symptom (C3XL bench, 2026-11-03): with a big chestnut model (BMV6) the model
failed after 11 s to 4 min. The first error was always in modeld's SMU metrics
read (`bulk IN 0x81 failed: Input/Output Error`, or a control/bulk transfer
error), followed by `AMD failed with -4/-7`. Sometimes the C3 xHCI host died
("not responding to stop endpoint command") and the dock had to be replugged.
Reading SMU metrics once per second made it fail faster; with the read
disabled the model ran 10 minutes clean.

Root cause: tinygrad sends model frames as an asynchronous 0xF2 SRAM DMA
(bulk OUT) and returns before that transfer completes. The SMU read then sends
0xF0 stream headers. The 0xF0 handler overwrites `raw_stream_mode` (3 = DMA
OUT) with 1/2, so the DMA's bulk OUT completion lands in the PIO path.
R1 (since the R4 A3.1 fault ABI) answered that with `raw_cancel_pio`, which
issues CLEAR_IN and CLEAR_OUT: the in-flight frame DMA and the pending PIO
read are both aborted. Official 8516b76 ignores such a completion, and answers
a failed PCIe read with a zero-length IN without touching the endpoints.

Change (raw_runtime.inc only):
- bulk OUT completion that is not an expected PIO OUT packet: record fault
  0x12 (detail = byte count) and ignore it.
- failed PCIe read in `do_usb_bulk_in`: record the fault, send a zero-length
  IN and end the PIO stream (official behaviour).
- `raw_cancel_pio` is removed (no callers left).

The fault latch (vendor IN 0xC2) still reports these events for diagnosis.

Build from the repository root with SDCC 4.6.0 #16555:

```sh
git apply versions/sp8516-r1-12v-hp-gen3-pio/r1-12v-hp-gen3-pio.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3-pio/r1-12v-hp-gen3-pio.patch
```

The patch already contains the R1-12V-HP-GEN3 changes; do not apply other
version patches too.

## Build result (2026-11-03, macOS, SDCC 4.6.0 #16555)

- The same toolchain rebuilt R1-12V-HP-GEN3 byte-identical (`11c765385ef95fa9d9dede1d16be5359356d35210627770cbf83d98d12430e93`).
- `UT3G_SP8516_UNBOUND_R1_OFFLINE.bin`: 98,016 bytes, SHA-256 `5d1d631ddb095b2c4fa0fb37c15930fcef376176a84ca487170538e6b787cfe7`.
- RAW body 14,182 bytes (GEN3: 14,193); container free 598 bytes.

Status: offline candidate, not yet flashed or bench-tested.
