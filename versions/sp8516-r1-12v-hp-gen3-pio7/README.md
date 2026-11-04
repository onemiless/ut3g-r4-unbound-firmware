# R1-12V-HP-GEN3-PIO7

R1-12V-HP-GEN3-PIO6 plus a bounded retry for RAW PIO memory reads.

## Why

PIO6 (posted-write wait) did not stop AMD -7 at Gen3. -7 is
LIBUSB_ERROR_TIMEOUT: a bulk transfer did not finish in time. In
`pcie_read_chunk` the only unbounded wait is the B296 poll after a read kick:
a read that gets neither COMPLETE (bit1) nor ERROR (bit0) spins forever and
the host bulk IN times out.

## Change

`pcie_read_chunk` poll loop:

- B296.1 set: completion, continue as before.
- B296.0 set, or no bit after 64K polls: clear B296 (write 7), kick the same
  header again (reads are idempotent), poll again.
- After 8 retries for one dword: fall back to the old unbounded poll, so a dead
  GPU still behaves as before.

Two saturating 8-bit counters, zeroed in `raw_runtime_start`:

| xdata  | symbol               | counts                          |
|--------|----------------------|---------------------------------|
| 0x0B6A | `pcie_rd_retry_err`  | retries after B296.0 (error)    |
| 0x0B6B | `pcie_rd_retry_to`   | retries after a 64K-poll timeout |

Reading them: counter > 0 with a passing bench means the lost completion is
transient. Counters at 8+ per failure with a hang means the GPU stopped
answering.

## Build result (2026-11-05, macOS, SDCC 4.6.0 #16555)

`python3 versions/sp8516-r1/build.py`

- Wrapper SHA-256 `0faafa039a8499f35cb32d2d8f39465e85c1bf56695f91d447bc9f846b1dd204`, 98,016 bytes.
- Two builds byte-identical.
- RAW body 14,334 bytes, container free 452, loader 3833 / 4289.
