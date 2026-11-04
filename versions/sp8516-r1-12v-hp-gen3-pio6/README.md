# R1-12V-HP-GEN3-PIO6

R1-12V-HP-GEN3-PIO4 (Gen3 target) plus a fix for the posted-write race in
the RAW PIO path.

## Race

`pcie_write_chunk` kicked a posted memory write (B254 = 0x0F) and then
immediately rewrote the header address (B21B+) and the next DATA dword. It
never waited for the engine to report the TLP as sent. Measured on the dock:
B296 bit2 is set when a TLP has left the engine (posted write: 0x4; cfg read
completion: 0x6). COMPLETE (bit1) is never set for posted writes. At Gen2/Gen3
the GPU's DMA reads load the ASM transmit side, so a held-back write could go
out with the next address or data. The GPU then hangs, and the later VRAM
signal read gets no completion (AMD -7 or a hang in tinygrad).

The F0 mode-0 (`usb_poke`) path had the same gap: the next F0 request
reprogrammed the engine without checking that the previous posted write had
left.

## Fix

- `pcie_write_chunk`: after each kick, poll B296.2 (at most 64K polls) before
  the address increment. The loop tail uses `ljmp` because the wait loop puts
  the top of the loop out of `jnz` range.
- F0 DATA/STAT path: before reprogramming the TLP engine, poll B296.2 (at most
  50,000 polls). Bit2 stays set after any finished kick, so this costs one
  read in the normal case.

Not included: the #87 read-error ZLP (it only turns a hang into a fast fail)
and the PIO5 0xC3 diagnostics.

Build from the repository root with SDCC 4.6.0 #16555:

```sh
git apply versions/sp8516-r1-12v-hp-gen3-pio6/r1-12v-hp-gen3-pio6.patch
python3 versions/sp8516-r1/build.py
git apply -R versions/sp8516-r1-12v-hp-gen3-pio6/r1-12v-hp-gen3-pio6.patch
```

The patch already contains all GEN3-PIO4 changes.

## Build result (2026-11-04, macOS, SDCC 4.6.0 #16555)

- Two builds byte-identical.
- `UT3G_SP8516_UNBOUND_R1_12V_HP_PIO6.bin`: 98,016 bytes, SHA-256
  `735790939a9d5bd8c13117084a1854f3bc3c289a45eecfc7bae62a799b044afb`.
- RAW body 14,273 bytes (PIO4: 14,227); container free 506 bytes; loader
  3,833 / 4,289 bytes.
