# R1-12V-HP-GEN3-PIO8A

R1-12V-HP-GEN3-PIO7 plus one change: SuperSpeed bulk OUT companion
descriptor `bMaxBurst` back to 15 (16 packets), as in official 8516b768.
R1 had 3 (4 packets).

## Why

Bisecting the differences against official 8516b768 (AMD -7 after minutes of
manager onroad at Gen3 x2). A smaller OUT burst slows the async 0xF2 SRAM DMA
and widens the window where an 0xF0 can arrive while that DMA is in flight.

## Build result (2026-11-05, macOS, SDCC 4.6.0)

`python3 versions/sp8516-r1/build.py` with `r1-12v-hp-gen3-pio8a.patch` applied
to `versions/sp8516-r1/source`.

- Wrapper SHA-256 `96fbcb3c6dedb0191eefbf4f0c8587052d07553369aae7731ed8d285c308fa59`, 98,016 bytes.
- Two builds byte-identical.
