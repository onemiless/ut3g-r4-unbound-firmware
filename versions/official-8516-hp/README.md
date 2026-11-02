# Official 8516 hotplug — BLOCKED at baseline reproduction

Task T-20261102-02 stopped before changing upstream code. The task explicitly
requires BLOCKED when the unmodified build differs and the cause is unclear.
`baseline-unmodified_wrapped.bin` is an **unmodified baseline**, not a hotplug
candidate. No patch exists yet; no hardware was contacted or flashed.

Upstream: `tinygrad/asm2464pd-firmware` at
`8516b7687318c087cb1c0493b2af4923691a4511`, clean tracked tree, unchanged Makefile.
SDCC 4.6.0 #16555 (Mac OS X ppc), GNU sdobjcopy 2.46.0, GNU Make 3.81,
Python 3.14.2, macOS 15.6.1 arm64. The Makefile selected sdobjcopy; objcopy
was absent. It passed `-DGIT_VERSION='"8516b768-CLEAN"'` automatically because
the checkout was clean. Product is exactly `custom 8516b768-CLEAN`.

| Wrapped image | Bytes | SHA-256 |
| --- | ---: | --- |
| Unmodified local build | 9169 | `3874ac38fd55d1f795b71dfe8ce79b45f378d6bbf4f30e3a1f44a0e1fedb4717` |
| Supplied official reference | 9235 | `6fdb1ffc2ee9206ba2bc95a384d88b3346dac47a0524d54a34a5a14cb50132fb` |

The locally available official file was verified against the task's hash.
Both wrappers pass the `flash.py validate_image` function extracted from
`/private/tmp/T-20261031-06-tools/integration/openpilot/openpilot/system/hardware/chestnut/flash.py`:
body length, 64 KiB limit, 0xA5 marker, byte sum, and body CRC32.
Body lengths are 9159 and 9225 respectively. First differing body byte is at
zero-based offset 4 (inside the interrupt vector jump target). Differences
extend beyond the wrapper and product string. Compiler/version/flags/library
provenance of the official reference has not been established; no cause is
claimed. The first 16 body bytes of both images are recorded in manifest.json.

## Repeat the offline build

Use SDCC 4.6.0 #16555 and the tool versions above. Start with a new directory:

```sh
git clone https://github.com/tinygrad/asm2464pd-firmware.git upstream-8516
git -C upstream-8516 checkout 8516b7687318c087cb1c0493b2af4923691a4511
git -C upstream-8516 diff --exit-code
make -C upstream-8516/handmade wrapped
cp upstream-8516/handmade/build/firmware_wrapped.bin baseline-first.bin
make -C upstream-8516/handmade -B wrapped
cmp baseline-first.bin upstream-8516/handmade/build/firmware_wrapped.bin
shasum -a 256 upstream-8516/handmade/build/firmware_wrapped.bin
```

Both builds and the forced-rebuild comparison exited 0. The clean-source
baseline remains byte-identical across those builds. Input hashes are in the
manifest. The resulting wrapper differs from the official reference (`cmp`
exit 1). On this Mac, git needed the existing system proxy, passed per command
as `git -c http.proxy=http://127.0.0.1:7897`; no git configuration was changed.

Validate the archived artifact from this directory, using only Python stdlib:

```sh
python3 - <<'PY'
from pathlib import Path
import hashlib, json, zlib
m = json.loads(Path('manifest.json').read_text())
a = m['artifact']
data = Path(a['file']).read_bytes()
assert len(data) == a['size']
assert hashlib.sha256(data).hexdigest() == a['sha256']
n = int.from_bytes(data[:4], 'little')
assert n <= 0x10000 and len(data) == n + 10
body = data[4:4+n]
assert data[4+n] == 0xA5
assert data[5+n] == sum(body) & 0xFF
assert data[6+n:] == zlib.crc32(body).to_bytes(4, 'little')
assert m['product_string'].encode() + b'\0' in body
print('PASS: baseline artifact hash, size, wrapper, product')
PY
```

Before implementing, resolve why the baseline differs. Planned failure cases
for the hotplug change: first-boot USB2 fallback must still work; short mode-3
transients must not reset; sustained detach after SS must avoid the USB2 latch;
reset must clear software state without looping while absent; reconnect must
restore 5 Gbps and PCIe 0x78; active data handlers/descriptors must remain official.
These have not been tested. Immediate-detach versus reconnect reset timing is
undecided and requires hardware evidence after `GO DEVICE T-20261102-02`.
Phase 2, big-model throughput and all hardware acceptance remain unverified.
