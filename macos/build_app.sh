#!/bin/zsh
set -euo pipefail
ROOT="${0:A:h:h}"
OUT="$ROOT/build/macos"
APP="$OUT/UT3G 无UID固件生成器.app"
[[ ! -e "$OUT" ]] || { print -u2 "output exists: $OUT"; exit 2; }
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$ROOT/macos/Info.plist" "$APP/Contents/Info.plist"
cp "$ROOT/firmware/UT3G_R4_UNBOUND.bin" "$APP/Contents/Resources/r4_unbound_template.bin"
for ARCH in arm64 x86_64; do
  xcrun swiftc -parse-as-library -swift-version 5 -O -target "$ARCH-apple-macosx12.0" \
    -framework AppKit -framework CryptoKit \
    "$ROOT/macos/FirmwareGenerator.swift" -o "$OUT/generator-$ARCH"
done
lipo -create "$OUT/generator-arm64" "$OUT/generator-x86_64" \
  -output "$APP/Contents/MacOS/UT3GUnboundGenerator"
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
"$APP/Contents/MacOS/UT3GUnboundGenerator" --self-test "$OUT/app-export.bin"
cmp "$ROOT/firmware/UT3G_R4_UNBOUND.bin" "$OUT/app-export.bin"
ditto -c -k --keepParent "$APP" "$OUT/UT3G_Unbound_Firmware_Generator_macOS.zip"
print "$APP"
