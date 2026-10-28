#!/usr/bin/env python3
"""Pack a CODE-0x2400 binary into the recovery bootstub A24F format."""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path


MAGIC = b"A24F"
HEADER_SIZE = 0x40
CRC_OFFSET = 0x20
VERSION_SIZE = 24
FLASH_OFFSET = 0x4000
FLASH_END = 0x10000
BODY_MAX = FLASH_END - FLASH_OFFSET - HEADER_SIZE


def pack(body: bytes, version: str) -> bytes:
  encoded = version.encode("ascii")
  if not body or len(body) > BODY_MAX:
    raise ValueError(f"userfw body must be 1..{BODY_MAX} bytes, got {len(body)}")
  if len(encoded) >= VERSION_SIZE:
    raise ValueError(f"userfw version must be shorter than {VERSION_SIZE} bytes")
  pre_crc = (
    MAGIC + encoded + b"\0" * (VERSION_SIZE - len(encoded)) +
    struct.pack("<I", len(body))
  )
  if len(pre_crc) != CRC_OFFSET:
    raise AssertionError("A24F pre-CRC header size changed")
  crc = zlib.crc32(pre_crc + body) & 0xFFFFFFFF
  return pre_crc + struct.pack("<I", crc) + bytes(HEADER_SIZE - CRC_OFFSET - 4) + body


def main() -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--body", type=Path, required=True)
  parser.add_argument("--version", required=True)
  parser.add_argument("--output", type=Path, required=True)
  args = parser.parse_args()
  image = pack(args.body.read_bytes(), args.version)
  args.output.write_bytes(image)
  print(f"Built {args.output}: {len(image)} bytes ({len(image) - HEADER_SIZE} body)")
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
