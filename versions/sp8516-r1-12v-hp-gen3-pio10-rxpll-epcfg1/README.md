# R1-12V-HP-GEN3-PIO10-RXPLL-EPCFG1

`R1-12V-HP-GEN3-PIO9-F0SNAP` plus two targeted upstream `tinygrad/asm2464pd-firmware` stability fixes ported into the RAW runtime (`raw_runtime.inc`):

1. **USB3 RX PLL boot calibration (upstream `e170626`, PR #92)**: runs `raw_usb_rxpll_calibrate()` right after `usb_phy_tune()` in `raw_runtime_start()` (up to 10 retries locking both lanes to `cal 1..40`, `freq 0x013D..0x0143`) to eliminate USB3 `PORTLI` link errors.
2. **Bulk interrupt-storm fix (upstream `aa25d20`, PR #93)**: unconditionally clears `REG_USB_EP_CFG1 = bulk_cfg1 & 0x0F;` at the top of `handle_usb_bulk_data()` so unhandled low-nibble W1C bits cannot cause an `int0_isr` storm / `libusb -7` timeout.

> Note on simultaneous cold-boot USB3 lock-in: `ut3g-r4-unbound` already negotiates USB3 through the `factory_front` (251209) frontend before chainloading RAW, so no artificial sleep is added inside `raw_runtime_start()`.

## Build result (macOS, SDCC 4.6.0 #16555)

`python3 versions/sp8516-r1/build.py` with `r1-12v-hp-gen3-pio10-rxpll-epcfg1.patch` applied to `versions/sp8516-r1/source`:

- Wrapper SHA-256: `dced88880bd5240895b590cfe5aeab17e9086df4bbb2d1a614221d195375d19a`, `98,016` bytes.
- Verified two consecutive offline builds are byte-identical (`cmp` passed).
- Offline build verification only; not flashed to UT3G hardware yet.
