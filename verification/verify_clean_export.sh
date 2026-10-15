#!/bin/zsh
set -euo pipefail
ROOT="${0:A:h:h}"
cd "$ROOT"
TREE=$(git write-tree)
CHECKOUT=$(mktemp -d -t ut3g-r4-clean)
git archive "$TREE" | tar -x -C "$CHECKOUT"
cd "$CHECKOUT"
python3 scripts/build_factory_front_a31.py --output build
zsh macos/build_app.sh
cmp firmware/UT3G_R4_UNBOUND.bin build/UT3G_R4_UNBOUND.bin
cmp firmware/UT3G_R4_UNBOUND.bin build/macos/app-export.bin
shasum -a 256 firmware/UT3G_R4_UNBOUND.bin build/UT3G_R4_UNBOUND.bin build/macos/app-export.bin
print "PASS: staged Git tree $TREE; retained evidence in $CHECKOUT/build"
