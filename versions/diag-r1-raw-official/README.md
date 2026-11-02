# Diagnostic RAW official alignment — T-20261102-05

Diagnostic only. Base firmware repository 3856865cb80065cf500f90c08267dc967964b861.
Source baseline versions/sp8516-r1, plus R1-12V-HP and diag.patch (diag.patch
already includes the effective HP voltage change; do not apply HP twice).
Official reference tinygrad/asm2464pd-firmware 8516b7687318c087cb1c0493b2af4923691a4511.

RAW control handler, do_usb_bulk_in, handle_usb_bulk_data and PCIe power-on/off
bodies copied from official main.c. Only control-body adaptations are renaming
handle_usb_control/pcie_power_on/off for R1 callers, and the constant `true`
argument to R1's descriptor helper. pcie_pio.h is the exact official file,
including its original void read helper (R1 had a naked/status-return version).
OUT burst is 15. dma_dwords uses official data storage. No validation,
raw_stream_mode, C1/C2 diagnostic handler or F0 pending state remains.
No event_trace_poll/hotplug_shadow_poll/latch calls execute; record is a no-op
macro which does not evaluate its arguments. RAW main loop is empty.

Remaining differences from official main.c / standalone startup:
- Vendor factory wrapper/loader and relocated chainload CRT0; retained boot
  cookie/persona selection, raw-only IRQ dispatch and auxiliary IRQ function.
- Recovery power-domain canonicalization and USB PIPE engine initialization,
  explicit USB detach/reattach after interrupts are enabled, chainload memory
  regions, reset/recovery helpers and firmware container layout remain R1.
- RAW IRQ wrapper names/log strings differ; equivalent official event ordering
  and W1C handling retained, with trace/hotplug latch calls removed.
- IE enables EA/EX0 only (R1 RAW-only), rather than official EX1/ET0 too.
- I2C initialization is skipped in chainload as in R1. C0 uses R1 xdata scratch
  variables; nominal 12000 mV/0 mA/no-fault hunk applies if voltage reads zero.
- Boot marker B1 at 0x5D6F remains, written directly without hotplug init.
- USB header retains R1's raw/native conditional descriptor dispatch and
  additional USB PIPE helper needed by chainload; RAW descriptors match
  official including OUT burst 15 and product custom 8516b768-CLEAN.
- R1 uncalled trace/hotplug/reset diagnostic definitions remain in source;
  recording is disabled and their main/IRQ call sites are removed.
- R1 type/register/GPIO/I2C/flash/tuning headers and build flags/layout remain;
  pcie_tuning.h matches official. Official startup's GPIO/TLP setup, tuning and
  initial PCIe off/on are restored in raw_runtime_start; F3 bodies are official.

This is a combined software-removal diagnostic, not a trace-only experiment.
It bounds the RAW-software explanation, but does not establish that *only*
factory state differs: the required chainload startup/IRQ environment above is
still a confounder. No physical hotplug reliability claim.

Rebuild with SDCC 4.6.0 #16555: copy versions/sp8516-r1 into build-input here,
apply diag.patch with -p3 from build-input (paths strip versions/sp8516-r1),
then python3 build-input/build.py. Compare candidate wrapper to firmware.bin.
Use full source snapshot hashes in manifest.json. Build-input is ignored.
