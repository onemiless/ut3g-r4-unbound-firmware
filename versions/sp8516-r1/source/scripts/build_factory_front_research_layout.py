#!/usr/bin/env python3
"""Audit the factory-front layout in memory; deliberately emit no flash image."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib


SCRIPT_DIR = str(Path(__file__).resolve().parent)
if SCRIPT_DIR not in sys.path:
  sys.path.insert(0, SCRIPT_DIR)
from factory_front_slot_policy import validate_factory_front_wrapper


FACTORY_WRAPPER_SHA256 = "25cc38014b7921309771ed2986c392ba2779c36aa7150a1add4ffd4c9982078b"
FACTORY_PAYLOAD_SHA256 = "66e4d7d106a674b3641174ad756cafc243bff8b9e6a1b4d218d74e06fd7789aa"
FACTORY_WRAPPER_SIZE = 98_016
FACTORY_PAYLOAD_SIZE = 98_006
LOADER_BASE = 0x6F1F
LOADER_LIMIT = 0x7FE0
LOADER_PHYSICAL_END = 0x8000
RESET_HOOK = 0x0000
LEGACY_RESULT_HOOK = 0xA8A0
DETACH_EPILOGUE_HOOK = 0xA8DF
PRE_ATTACH_HOOK = 0xBDE9
RESET_ENTRY = 0x6F1F
LEGACY_RESULT_ENTRY = 0x6F22
PRE_ATTACH_ENTRY = 0x6F25
DETACH_EPILOGUE_ENTRY = 0x6F28
EXPECTED_RESET = bytes.fromhex("02 4d bd")
EXPECTED_LEGACY_RESULT_INSN = bytes.fromhex("90 0b 6f")
EXPECTED_DETACH_EPILOGUE_INSN = bytes.fromhex("90 cc f9")
EXPECTED_PRE_ATTACH_INSN = bytes.fromhex("90 92 c2")
EXPECTED_RAW_A24F_SHA256 = "d0c9640ed041869f95a37b49489fb2819808e0e048957e2ec9ddd9cd716870af"
EXPECTED_RAW_VERSION = b"ffraw-front-v1"
EXPECTED_RAW_BODY_LEN = 13_078
EXPECTED_RAW_CRC = 0x3CAFCB56
CONDITIONAL_RAW_SLOT = 0x3C000


class LayoutError(RuntimeError):
  pass


def sha256(data: bytes) -> str:
  return hashlib.sha256(data).hexdigest()


def parse_wrapper(wrapper: bytes) -> bytes:
  if len(wrapper) != FACTORY_WRAPPER_SIZE or sha256(wrapper) != FACTORY_WRAPPER_SHA256:
    raise LayoutError("factory wrapper is not the exact 251209 oracle")
  body_len = int.from_bytes(wrapper[:4], "little")
  if body_len != FACTORY_PAYLOAD_SIZE or len(wrapper) != body_len + 10:
    raise LayoutError("factory wrapper framing changed")
  body = wrapper[4:4 + body_len]
  if sha256(body) != FACTORY_PAYLOAD_SHA256:
    raise LayoutError("factory payload hash changed")
  if wrapper[4 + body_len] != 0xA5:
    raise LayoutError("factory wrapper magic changed")
  if wrapper[5 + body_len] != sum(body) & 0xFF:
    raise LayoutError("factory wrapper additive checksum changed")
  if int.from_bytes(wrapper[6 + body_len:], "little") != zlib.crc32(body) & 0xFFFFFFFF:
    raise LayoutError("factory wrapper CRC changed")
  return body


def validate_raw_a24f(image: bytes) -> dict:
  if sha256(image) != EXPECTED_RAW_A24F_SHA256:
    raise LayoutError("factory-front RAW A24F hash changed")
  if len(image) != 0x40 + EXPECTED_RAW_BODY_LEN or image[:4] != b"A24F":
    raise LayoutError("factory-front RAW A24F framing changed")
  if image[4:28].split(b"\0", 1)[0] != EXPECTED_RAW_VERSION:
    raise LayoutError("factory-front RAW version changed")
  body_len = struct.unpack_from("<I", image, 0x1C)[0]
  stored_crc = struct.unpack_from("<I", image, 0x20)[0]
  computed_crc = zlib.crc32(image[:0x20] + image[0x40:]) & 0xFFFFFFFF
  if body_len != EXPECTED_RAW_BODY_LEN or stored_crc != EXPECTED_RAW_CRC or stored_crc != computed_crc:
    raise LayoutError("factory-front RAW length/CRC changed")
  if body_len > LOADER_BASE - 0x2400:
    raise LayoutError("factory-front RAW body would overwrite the loader")
  return {
    "sha256": sha256(image),
    "body_sha256": sha256(image[0x40:]),
    "body_bytes": body_len,
    "code_end_inclusive": f"0x{0x2400 + body_len - 1:04x}",
    "version": EXPECTED_RAW_VERSION.decode(),
  }


def compose_wrapper_in_memory(wrapper: bytes, loader: bytes) -> tuple[bytes, dict]:
  body = bytearray(parse_wrapper(wrapper))
  if not loader or len(loader) > LOADER_LIMIT - LOADER_BASE:
    raise LayoutError("loader is empty or exceeds the guarded island")
  if loader[0] != 0x02 or loader[3] != 0x02 or loader[6] != 0x02 or loader[9] != 0x02:
    raise LayoutError("loader fixed entry table changed")
  if any(body[LOADER_BASE:LOADER_PHYSICAL_END]):
    raise LayoutError("factory loader island is not all-zero")
  if body[RESET_HOOK:RESET_HOOK + 3] != EXPECTED_RESET:
    raise LayoutError("factory reset-vector preimage changed")
  if body[LEGACY_RESULT_HOOK:LEGACY_RESULT_HOOK + 3] != EXPECTED_LEGACY_RESULT_INSN:
    raise LayoutError("0xa8a0 legacy-result hook preimage changed")
  if body[DETACH_EPILOGUE_HOOK:DETACH_EPILOGUE_HOOK + 3] != \
      EXPECTED_DETACH_EPILOGUE_INSN:
    raise LayoutError("0xa8df detach-epilogue hook preimage changed")
  if body[PRE_ATTACH_HOOK:PRE_ATTACH_HOOK + 3] != EXPECTED_PRE_ATTACH_INSN:
    raise LayoutError("0xbde9 pre-attach hook preimage changed")

  body[LOADER_BASE:LOADER_BASE + len(loader)] = loader
  body[RESET_HOOK:RESET_HOOK + 3] = bytes((0x02, RESET_ENTRY >> 8, RESET_ENTRY & 0xFF))
  body[LEGACY_RESULT_HOOK:LEGACY_RESULT_HOOK + 3] = bytes(
    (0x12, LEGACY_RESULT_ENTRY >> 8, LEGACY_RESULT_ENTRY & 0xFF))
  body[DETACH_EPILOGUE_HOOK:DETACH_EPILOGUE_HOOK + 3] = bytes(
    (0x12, DETACH_EPILOGUE_ENTRY >> 8, DETACH_EPILOGUE_ENTRY & 0xFF))
  body[PRE_ATTACH_HOOK:PRE_ATTACH_HOOK + 3] = bytes((0x12, PRE_ATTACH_ENTRY >> 8, PRE_ATTACH_ENTRY & 0xFF))
  if any(body[LOADER_LIMIT:LOADER_PHYSICAL_END]):
    raise LayoutError("loader overflow guard is not zero")

  patched_body = bytes(body)
  patched = (
    len(patched_body).to_bytes(4, "little") + patched_body + b"\xA5" +
    bytes((sum(patched_body) & 0xFF,)) +
    struct.pack("<I", zlib.crc32(patched_body) & 0xFFFFFFFF)
  )
  report = {
    "schema": "ut3g-factory-front-research-layout-v1",
    "status": "NOFLASH_STORAGE_OWNERSHIP_BLOCKED",
    "factory_wrapper_sha256": sha256(wrapper),
    "patched_wrapper_sha256": sha256(patched),
    "loader_sha256": sha256(loader),
    "loader_bytes": len(loader),
    "loader_code_range": [f"0x{LOADER_BASE:04x}", f"0x{LOADER_BASE + len(loader) - 1:04x}"],
    "guard_range": [f"0x{LOADER_LIMIT:04x}", f"0x{LOADER_PHYSICAL_END - 1:04x}"],
    "patches": [
      {"address": "0x0000", "before": "024dbd", "after": "026f1f"},
      {"address": "0xa8a0", "before": "900b6f", "after": "126f22"},
      {"address": "0xa8df", "before": "90ccf9", "after": "126f28"},
      {"address": "0xbde9", "before": "9092c2", "after": "126f25"},
    ],
    "persistent_writes": 0,
    "binary_output_written": False,
    "conditional_raw_slot": "0x3c000..0x3ffff",
    "blocking_gate": (
      "0x3c000 is valid-image0 research-only; mask-ROM fallback and "
      "image1/full-Flash update ownership remain unproven"
    ),
  }
  report["slot_policy_target"] = validate_factory_front_wrapper(patched, loader)
  return patched, report


def main(argv: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--factory-wrapper", type=Path, required=True)
  parser.add_argument("--loader", type=Path, required=True)
  parser.add_argument("--raw-a24f", type=Path, required=True)
  args = parser.parse_args(argv)
  _patched, report = compose_wrapper_in_memory(
    args.factory_wrapper.read_bytes(), args.loader.read_bytes())
  report["raw"] = validate_raw_a24f(args.raw_a24f.read_bytes())
  print(json.dumps(report, indent=2, sort_keys=True))
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
