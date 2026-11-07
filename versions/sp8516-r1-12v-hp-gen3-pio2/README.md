# R1-12V-HP-GEN3-PIO2

GEN3-PIO plus: pcie_read_chunk polls B296 without a limit, like official
8516b768 (fault 0x3 no longer exists). Fixes big-model -7 under frame DMA.

Build: git apply this patch, python3 versions/sp8516-r1/build.py, git apply -R.
