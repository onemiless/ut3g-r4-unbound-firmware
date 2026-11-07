# R1-12V-HP-GEN3-PIO9-F0SNAP

R1-12V-HP-GEN3-PIO8A plus one change: the 0xF0 handler copies the 12-byte
`DESC_BUF` payload into `raw_f0_payload` before it acknowledges the status
stage, and reads address/data from that copy afterwards. A following control
transfer can reuse `DESC_BUF` once status is acknowledged; the copy keeps the
F0 fields intact. No burst, speed, retry or power changes.

## Build result (2026-11-05, macOS, SDCC 4.6.0)

`python3 versions/sp8516-r1/build.py` with `r1-12v-hp-gen3-pio9-f0snap.patch`
applied to `versions/sp8516-r1/source`.

- Wrapper SHA-256 `14d279f4d1da9f4d6a504d7c71db608e5169183d4324b70d2de0ae07a8c8fb65`, 98,016 bytes.
- Two builds byte-identical; rebuilt from this branch on 2026-11-07 with the same hash.

## Bench (2026-11-05)

- Flashed and activated on UID `4250304833343816113545184c028278` (cold cycle, three identical full reads).
- One long run ended with bulk EP 0x81 `rc -7` after 10,530 s; the owner traced it to the wire harness, not the firmware.
- Second C3 (c3-210): 15-minute run PASS.

Shipped in Android flasher `3.4-pio9-f0snap`.
