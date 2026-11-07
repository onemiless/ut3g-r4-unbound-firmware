Before implementation: verify these failure modes using the compiled SDCC firmware in uCsim, with injected MMIO completions. This is a hardware model, not a USB/PCIe electrical test.

- B296 bit0 must freeze the *observed* raw status and B224..B22D/B284 before DATA reads, status clears or the next trigger.
- Successful-engine / failed-completion B22A[7:5] must freeze too; later errors and chunks must not overwrite it.
- Pipelined next-trigger must retain the previous DATA bytes and caller R0..R7; positions are zero based and addresses must carry correctly.
- F0 must retain its entry owner even when it supersedes F2; last F2 range/direction and both command counts must survive.
- Chunk-end registers must refer to the first faulting chunk, independent of first-error registers.
- Diagnostic reads must preserve C2 and all frozen bytes; bound every C3 page selector and length to the retired scratch page; USB2 needs <=64 byte pages.
- No added hardware writes, polling iterations, cancellation, reset or timeout in PIO; Gen3 training logic/marker unchanged.
- Live phase/request count must stop at polling if completion never arrives; USB ISR polling can prevent control readout until it returns.
- XDATA must fit the retired loader scratch, with no overlap with RAW globals, hotplug, trace or handoff cookies.
- Build must fit the existing wrapper container and reproduce byte identically from the archived patch.
