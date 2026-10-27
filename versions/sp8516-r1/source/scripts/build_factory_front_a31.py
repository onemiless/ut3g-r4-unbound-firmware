#!/usr/bin/env python3
"""Build a separate A3.1 OFFLINE candidate; never opens USB or invokes an installer."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from build_factory_front_research_layout import parse_wrapper
from evaluate_factory_front_embedded_raw import compress_lzss4k, decompress_lzss4k, build_lzss_header

VERSION = b"ffraw-a31-r4"
RAW_BASE, LOADER_BASE, LOADER_LIMIT = 0x2400, 0x6F1F, 0x7FE0
CONTAINER_BASE, BANK1_BASE = 0xD9E5, 0xFF6B
ENTRY_SOURCE_SHA = "c440a1f58dc87065fc52bf79e623e728b607e1a43d9984f41609978705f01dcd"
HOOKS = ((0, b"\x02\x4d\xbd", b"\x02\x6f\x1f"),
         (0xA8A0, b"\x90\x0b\x6f", b"\x12\x6f\x22"),
         (0xA8DF, b"\x90\xcc\xf9", b"\x12\x6f\x28"),
         (0xBDE9, b"\x90\x92\xc2", b"\x12\x6f\x25"))


def digest(data: bytes) -> str:
  return hashlib.sha256(data).hexdigest()


def inspect_raw(image: bytes) -> tuple[bytes, dict]:
  if len(image) < 0x40 or image[:4] != b"A24F":
    raise ValueError("A31 requires A24F framing")
  if image[4:28] != VERSION.ljust(24, b"\0") or any(image[0x24:0x40]):
    raise ValueError("A31 version/reserved header bytes mismatch")
  body_len, header_crc = struct.unpack_from("<II", image, 0x1C)
  body = image[0x40:]
  if len(body) != body_len or not 0x30 < body_len <= LOADER_BASE - RAW_BASE:
    raise ValueError("RAW length exceeds isolated CODE region or does not match header")
  if zlib.crc32(image[:0x20] + body) & 0xFFFFFFFF != header_crc:
    raise ValueError("A24F CRC mismatch")
  offsets = (0, 3, 0xB, 0x13)
  targets = [int.from_bytes(body[offset + 1:offset + 3], "big") for offset in offsets]
  if any(body[offset] != 2 for offset in offsets) or targets[0] != 0x2430 or \
      any(not RAW_BASE <= target < RAW_BASE + body_len for target in targets) or \
      any(body[offset] != 0x32 for offset in (0x1B, 0x23, 0x2B)):
    raise ValueError("RAW vectors are malformed or leave RAW CODE")
  return body, {"a24f_sha256": digest(image), "body_sha256": digest(body), "body_bytes": body_len,
                "a24f_crc32": header_crc, "body_crc32": zlib.crc32(body) & 0xFFFFFFFF,
                "version": VERSION.decode(), "vector_targets": targets}


def prepare_config(raw_image: bytes, factory_wrapper: bytes) -> tuple[dict, str]:
  factory_body = parse_wrapper(factory_wrapper)
  raw, metadata = inspect_raw(raw_image)
  compressed = compress_lzss4k(raw)
  if decompress_lzss4k(compressed, len(raw)) != raw:
    raise ValueError("LZSS roundtrip mismatch")
  header = build_lzss_header(raw, compressed)
  if len(header) != 12 or CONTAINER_BASE + len(header) + len(compressed) > BANK1_BASE:
    raise ValueError("compressed RAW overlaps bank1")
  factory_crc = zlib.crc32(factory_body[3:LOADER_BASE]) & 0xFFFFFFFF
  if factory_crc != 0x0D3D9276:
    raise ValueError("Factory restore preimage changed")
  metadata.update({"embedded_header_hex": header.hex(), "compressed_bytes": len(compressed),
                   "compressed_sha256": digest(compressed), "container_bytes": len(header) + len(compressed),
                   "container_sha256": digest(header + compressed), "factory_common_crc32": factory_crc})

  def cbytes(values):
    return "{" + ", ".join(f"0x{value:02X}u" for value in values) + "}"

  text = "/* Generated from verified RAW and factory bytes. Do not edit. */\n"
  text += "#ifndef A31_CONFIG_H\n#define A31_CONFIG_H\n"
  for key, value in (("A31_RAW_BODY_LEN", len(raw)), ("A31_RAW_HEADER_CRC32", metadata["a24f_crc32"]),
                     ("A31_RAW_BODY_CRC32", metadata["body_crc32"]), ("A31_EMBEDDED_STREAM_LEN", len(compressed)),
                     ("A31_FACTORY_COMMON_CRC32", factory_crc)):
    text += f"#define {key} 0x{value:X}UL\n"
  text += f'#define A31_EMBEDDED_HEADER_BYTES {cbytes(header)}\n'
  text += f'#define A31_RAW_VECTOR_TARGETS_HI {cbytes(target >> 8 for target in metadata["vector_targets"])}\n'
  text += f'#define A31_RAW_VECTOR_TARGETS_LO {cbytes(target & 0xFF for target in metadata["vector_targets"])}\n'
  text += "#endif\n"
  return metadata, text


def compose(factory_wrapper: bytes, loader: bytes, raw_image: bytes) -> tuple[bytes, dict]:
  original = parse_wrapper(factory_wrapper)
  body = bytearray(original)
  raw, _ = inspect_raw(raw_image)
  metadata, _header_text = prepare_config(raw_image, factory_wrapper)
  compressed = compress_lzss4k(raw)
  container = build_lzss_header(raw, compressed) + compressed
  if not 12 <= len(loader) <= LOADER_LIMIT - LOADER_BASE or any(loader[offset] != 2 for offset in (0, 3, 6, 9)):
    raise ValueError("loader size/entry table invalid")
  for offset in (0, 3, 6, 9):
    target = int.from_bytes(loader[offset + 1:offset + 3], "big")
    if not LOADER_BASE <= target < LOADER_BASE + len(loader):
      raise ValueError("loader entry points outside its island")
  if any(original[LOADER_BASE:0x8000]) or any(original[CONTAINER_BASE:BANK1_BASE]):
    raise ValueError("factory loader/container island is not empty")
  for offset, before, after in HOOKS:
    if original[offset:offset + 3] != before:
      raise ValueError("factory hook preimage mismatch")
    body[offset:offset + 3] = after
  body[LOADER_BASE:LOADER_BASE + len(loader)] = loader
  body[CONTAINER_BASE:CONTAINER_BASE + len(container)] = container
  if any(body[LOADER_LIMIT:0x8000]) or any(body[CONTAINER_BASE + len(container):BANK1_BASE]):
    raise ValueError("guard changed")
  if body[BANK1_BASE:] != original[BANK1_BASE:] or body[3:LOADER_BASE] != original[3:LOADER_BASE]:
    raise ValueError("factory bank1 or restore code changed")
  allowed = set(range(LOADER_BASE, LOADER_LIMIT)) | set(range(CONTAINER_BASE, BANK1_BASE))
  for offset, _, _ in HOOKS:
    allowed.update(range(offset, offset + 3))
  differences = [index for index, (before, after) in enumerate(zip(original, body, strict=True)) if before != after]
  if any(index not in allowed for index in differences):
    raise ValueError("write outside controlled islands/hooks")
  wrapper = struct.pack("<I", len(body)) + body + b"\xA5" + bytes((sum(body) & 255,)) + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
  metadata.update({"loader_bytes": len(loader), "loader_sha256": digest(loader),
                   "loader_free_bytes": LOADER_LIMIT - LOADER_BASE - len(loader),
                   "container_free_bytes": BANK1_BASE - CONTAINER_BASE - len(container),
                   "wrapper_sha256": digest(wrapper), "changed_body_bytes": len(differences),
                   "bank1_preserved": True, "factory_restore_bytes_preserved": True})
  return bytes(wrapper), metadata


def run_build(output: Path) -> dict:
  if output.exists():
    raise ValueError("refusing existing output directory")
  if digest((ROOT / "factory_front/entry.s").read_bytes()) != ENTRY_SOURCE_SHA:
    raise ValueError("A31 must preserve its reset/persona dispatcher source")
  factory_wrapper = (ROOT / "vendor/factory251209_wrapper.bin").read_bytes()
  parse_wrapper(factory_wrapper)
  compiler = subprocess.check_output(["sdcc", "--version"], text=True)
  if "4.6.0 #16555" not in compiler:
    raise ValueError("expected SDCC 4.6.0 #16555")
  output.mkdir(parents=True)
  commands = []

  def run(command):
    commands.append(command)
    result = subprocess.run(command, cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    with (output / "build.log").open("a") as stream:
      stream.write("COMMAND " + repr(command) + "\n" + result.stdout + "\n")
    if result.returncode:
      raise RuntimeError(f"build failed; inspect {output / 'build.log'}")

  run(["make", "-C", "handmade", "-B", "FACTORY_FRONT_RAW_VERSION=" + VERSION.decode(),
       "build/firmware_factory_front_raw.a24f"])
  raw_image = (ROOT / "handmade/build/firmware_factory_front_raw.a24f").read_bytes()
  raw_meta, config = prepare_config(raw_image, factory_wrapper)
  (ROOT / "factory_front/a31_config.h").write_text(config)
  run(["make", "-C", "factory_front", "-B", "BUILD=build_a31",
       'CFLAGS_EXTRA=-DFACTORY_FRONT_EMBEDDED_RAW=1 -DFACTORY_FRONT_A31=1 \'-DFACTORY_FRONT_A31_CONFIG_HEADER="a31_config.h"\'',
       "build_a31/factory_front_loader.bin"])
  loader = (ROOT / "factory_front/build_a31/factory_front_loader.bin").read_bytes()
  wrapper, metadata = compose(factory_wrapper, loader, raw_image)
  expected = (ROOT / "firmware/UT3G_R4_UNBOUND.bin").read_bytes()
  expected_sha = "99db5e2ec62c2b24124385ca7cbab2f9dd63872f773b7c92cb0c483bbc129af4"
  if digest(expected) != expected_sha or wrapper != expected:
    raise ValueError(f"source did not reproduce archived R4: {digest(wrapper)}")
  for name, data in (("raw_a31.a24f", raw_image), ("loader_a31.bin", loader), ("UT3G_R4_UNBOUND.bin", wrapper)):
    (output / name).write_bytes(data)
  manifest = {"status": "BYTE_IDENTICAL_REBUILD_PASS", "compiler": compiler.strip(),
              "commands": commands, "raw": raw_meta, "layout": metadata,
              "hardware_access": False, "flash_writes": 0, "uid_binding": False,
              "factory_source": "binary-only baseline, proprietary source not included"}
  (output / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
  return manifest


def main():
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--output", type=Path, required=True)
  args = parser.parse_args()
  print(json.dumps(run_build(args.output.resolve()), indent=2, sort_keys=True))


if __name__ == "__main__":
  main()
