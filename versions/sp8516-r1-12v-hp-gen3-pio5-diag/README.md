# R1-12V-HP-GEN3-PIO5-DIAG

PIO4 plus a first observed PIO error snapshot. The archived patch includes all
PIO4 changes. The Gen3 direct-training code and marker at XDATA 0x5D6E are
preserved (0x13 means first stable L0 at Gen3, early target write, no fallback).
No tinygrad/openpilot source changes. No new hardware writes, waits, retries,
poll budgets, endpoint cancellation or data-return changes in the PIO path.
Register reads and RAM bookkeeping add instruction time; timing equivalence
and a successful BMV6 run are not claimed.

Build from the clean repository source at 50a133c with SDCC 4.6.0 #16555:

```sh
export PATH=/opt/homebrew/bin:$PATH
git apply versions/sp8516-r1-12v-hp-gen3-pio5-diag/r1-12v-hp-gen3-pio5-diag.patch
python3 versions/sp8516-r1/build.py
cmp versions/sp8516-r1/candidate/UT3G_SP8516_UNBOUND_R1_OFFLINE.bin versions/sp8516-r1-12v-hp-gen3-pio5-diag/UT3G_SP8516_UNBOUND_R1_OFFLINE.bin
for scenario in engine-first completion-first success; do
  python3 versions/sp8516-r1-12v-hp-gen3-pio5-diag/verification/e2e.py "$scenario"
done
git apply -R versions/sp8516-r1-12v-hp-gen3-pio5-diag/r1-12v-hp-gen3-pio5-diag.patch
```

The loader source, compressor, container bounds, bank1 and factory restoration
preimage are unchanged. Generated loader constants/checksums follow the new RAW
body. Wrapper: 98,016 bytes; RAW: 14,862 bytes; compressed RAW: 9,592 bytes;
container free: 2 bytes. Build/reapply produced byte-identical wrappers.

## First-error semantics

Before each CPU PIO trigger (stream IN, stream OUT, single F0, internal training
config), keep a 16-byte B210..B21F request header/address, a zero-based dword
position, chunk length, and 32-bit request/event sequences. Event sequence also
counts F0/F2 SETUP commands and error observations. Counters wrap modulo 2^32.

The first existing status observation with B296.bit0, or COMPLETE with
B22A[7:5] != 0, commits exactly one snapshot before reading DATA, acknowledging
status or starting the next request. Snapshot includes the observed B296 byte,
B224..B22D, B284, request identity, F0 entry owner, last F2 setup direction/range,
command counts, current software DMA remainder/owner/pending F0, and:

- C412..C415 and C420..C42D: SRAM DMA state, byte/sector counters and descriptor.
- 9007..9008: bulk IN length; 910D..910E: bulk OUT byte count.
- 9091: USB control phase; 9093..9094, 9118, 9300..9302: endpoint/buffer flags/status.

C2 remains the original 8-byte last-fault ABI. New requests, USB configuration,
CLEAR_FEATURE and F3 do not clear the snapshot. Only RAW firmware startup
initializes it. Storage is the loader's retired 0x5C00..0x5CFF SPI scratch;
RAW globals, hotplug state, event trace and handoff cookies do not overlap.
The freeze flag is 0 empty, 1 being copied, 2 committed. No clear request exists.
Registers are copied sequentially, not an atomic hardware sample.

The first faulting chunk's final B296/B22A are recorded separately, once.
Live phase and request progress remain overwritable; error_observations counts
observed errors. Posted writes retain PIO4's fire-and-forget behavior: no new
completion observations/polls are added. They are not promised an error record
unless an existing completion-read path observes the fault.

## New vendor IN C3, ABI v1

bmRequestType=0xC0, bRequest=0xC3. wValue bits 7:6 select one of four 64-byte
pages in 0x5C00..0x5CFF. Other wValue bits and wIndex are ignored. Transfer
length is capped to 64 bytes, including USB2, so arbitrary inputs cannot read
past that scratch page. Used ABI length is 141 bytes, integers little endian.
The reader knows the complete register order and decodes the PCIe address
from the actual big-endian register bytes.

| Offset | Bytes | Meaning |
|---|---:|---|
| 0 | 8 | version, valid, first reason, live phase, observed B296, chunk-end valid/B296/B22A |
| 8 | 4 | error observations |
| 12 | 41 | live event/request/F0/F2 counts, position/length, B210..B21F, F0 entry owner, F2 setup |
| 53 | 1 | first observed raw B296 |
| 54 | 41 | immutable request context |
| 95 | 6 | immutable DMA dwords, owner, F0 pending |
| 101 | 40 | immutable register bytes in reader REGS order |

Probe after cold activation and after the workload stops:

```sh
ssh comma@172.16.1.202 'sudo /usr/bin/python3 /data/ut3g-pio5-diag-20261103/read_pio_diag.py --output /data/ut3g-pio5-diag-20261103/snapshot-after-bmv6.json'
```

The script uses system libusb through ctypes, does not claim the interface,
reset USB, send vendor OUT or clear the snapshot. JSON includes raw bytes and
SHA-256. Use a new output filename for each read. Live fields span three
control transfers; the first-error payload is immutable once committed.
PIO4's unbounded polling runs in the USB ISR. If it hangs, C3 can also time out;
phase 2 and stopped progress remain in RAM, but this firmware deliberately adds
no polling escape, recovery or concurrent USB servicing. Do not power-cycle
before collecting an accessible snapshot.

## Verification and deployment boundary

The three uCsim scenarios compile the actual SDCC RAW runtime and drive
F2 -> F0 -> pipelined PIO -> C2/C3 with injected MMIO completions. They check
64-bit address carry, exact returned DATA, snapshot commitment before the first
DATA read, failed-completion detection, immutable first-error payload across
later faults/chunks and SET_CONFIGURATION, unchanged C2, and bounded C3 pages.
Transcripts, commands and decoded results are in verification/. They model
MMIO; they do not validate physical USB/PCIe or BMV6.

Device evidence is staged in /data/ut3g-pio5-diag-20261103/. The current board's
new triple backup supplies configuration and tail/image1. The unchanged SOP
flash_r2.py runs through sudo systemd-run with --write --restore; write/ holds
page/sector verification and three full readbacks. read-after/ archives those
write-time readbacks and the independent comparison; it is not a post-cold-
cycle activation read. Stop at WRITTEN_TRIPLE_VERIFIED_PENDING_POWER_CYCLE.
No C3 reboot, force_onroad, BMV6 or post-cold-cycle snapshot read in this task.
