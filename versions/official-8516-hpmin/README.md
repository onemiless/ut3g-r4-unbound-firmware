# official-8516-hpmin

Official tinygrad/asm2464pd-firmware 8516b76 `handmade/` plus the smallest change for USB-only hotplug on UT3G.
There is no detach detector and no self-reset, so the firmware cannot reset itself by mistake.

The patch (`official-8516-hpmin.patch`, apply in the upstream repo root) changes only `handmade/src/main.c`:

- `ss_seen` is set when the host assigns an address while the link is SuperSpeed.
  After that, `SS_FAIL` is treated as an unplug, and the firmware no longer latches USB2 mode, so a replugged host can train SS again.
  On the first boot, the USB2 fallback for USB2-only hosts is unchanged.
- A USB bus reset clears `dma_dwords`, so a replugged host starts a new transfer session.
  The official `SET_CONFIGURATION` handler already cycles the C4xx DMA after a USB reset.
- C0 reports 12000 mV, 0 mA and no fault when the INA231 read fails or reads 0. UT3G has no INA231.

The data path is unchanged: bulk, F2/E4/F0/F3, descriptors and burst 15.
Build like versions/official-8516-hp: SDCC 4.6.0, forced product `custom 8516b768-CLEAN`.
