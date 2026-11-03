# R1-12V-HP-GEN3-PIO3

GEN3-PIO2 plus official-style PCIe read error handling.

Official 8516b768 bulk PIO read (0x9c1) polls B296 until bit0 or bit1, then
always takes B220..B223 and goes on. It does not end the stream on an engine
error or an unsuccessful completion. GEN3-PIO2 ended the stream on B296 bit0,
which tinygrad reports as `AMD failed with -7` after about 60 s of big-model load.

PIO3 keeps reading after an error. The first error code of a chunk
(1 engine error, 2 unsuccessful completion) is still latched for vendor IN 0xC2,
so the host can see that an error happened.

Build: `git apply r1-12v-hp-gen3-pio3.patch`, `python3 versions/sp8516-r1/build.py`,
then `git apply -R` the patch. Output sha256:
`45401efb2a9f83164cf2c677f979f308d17e7c6377a7c760439df6bbb5843d53` (98016 bytes).
