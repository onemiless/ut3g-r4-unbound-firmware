#!/usr/bin/env python3
"""Pure policy gate for the conditional factory-front RAW data slot."""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
import struct
from typing import Iterable
import zlib


FLASH_SIZE = 0x40000
RAW_SLOT_START = 0x3C000
RAW_SLOT_END = 0x40000
IMAGE1_START = 0x20000
FACTORY_FRONT_RESET = bytes.fromhex("02 6f 1f")
FACTORY_FRONT_LEGACY_HOOK = bytes.fromhex("12 6f 22")
FACTORY_FRONT_DETACH_HOOK = bytes.fromhex("12 6f 28")
FACTORY_FRONT_PRE_ATTACH_HOOK = bytes.fromhex("12 6f 25")
FACTORY_FRONT_LOADER_START = 0x6F1F
FACTORY_FRONT_GUARD_START = 0x7FE0
EXACT_FACTORY_FULL_SHA256 = "b94be81df199c221b408e24c468eeac42a1112c07b6056a6a17cf9051d4e5fb0"
EXACT_127A_CONFIG_SHA256 = "5113c6642b3561a355669b948c130f0a63afd26292ee49e364f1e88c2b21282d"
EXPECTED_RAW_A24F_SHA256 = "d0c9640ed041869f95a37b49489fb2819808e0e048957e2ec9ddd9cd716870af"
EXPECTED_RAW_VERSION = b"ffraw-front-v1"
EXPECTED_RAW_BODY_LEN = 13_078
EXPECTED_RAW_CRC = 0x3CAFCB56
EXPECTED_LOADER_SHA256 = "3dbe602c264323730ef172f2195b28ef0ed1da1dea642824cc745cc91755c6d1"
EXPECTED_LOADER_BYTES = 3_587
EXPECTED_PATCHED_WRAPPER_SHA256 = \
  "de1925256f22d70f80a22ec814f61dc954b04a815bfba6322df8d4e15007e855"
EXPECTED_EMBEDDED_LOADER_SHA256 = \
  "d2f926fa4397cc75ae5a9ece7721a009091480801da2465d90524977182d1a1d"
EXPECTED_EMBEDDED_LOADER_BYTES = 3_737
EXPECTED_EMBEDDED_CONTAINER_SHA256 = \
  "76aa49c5f9255592a326e89495897535a5b9439a084a5c7c8f36876320da4c66"
EXPECTED_EMBEDDED_WRAPPER_SHA256 = \
  "d0d8145ee40d8277c099a505f7d9d4c18d188182f31e25a6729121b67688b7d0"
EMBEDDED_CONTAINER_START = 0xD9E5
EMBEDDED_CONTAINER_END = 0xFA19
EMBEDDED_BANK0_END = 0xFF6B


class SlotPolicyError(RuntimeError):
  pass


def sha256(data: bytes) -> str:
  return hashlib.sha256(data).hexdigest()


@dataclass(frozen=True)
class WriteRange:
  start: int
  end: int

  def __post_init__(self):
    if not 0 <= self.start < self.end <= FLASH_SIZE:
      raise SlotPolicyError(
        f"invalid Flash write range 0x{self.start:x}..0x{self.end:x}")

  def overlaps(self, start: int, end: int) -> bool:
    return self.start < end and start < self.end


def validate_factory_front_wrapper(target_wrapper: bytes,
                                   expected_loader: bytes) -> dict:
  if len(target_wrapper) < 10:
    raise SlotPolicyError("target wrapper is truncated")
  body_len = int.from_bytes(target_wrapper[:4], "little")
  if body_len + 10 != len(target_wrapper):
    raise SlotPolicyError("target wrapper framing is invalid")
  body = target_wrapper[4:4 + body_len]
  if target_wrapper[4 + body_len] != 0xA5 or \
      target_wrapper[5 + body_len] != sum(body) & 0xFF or \
      int.from_bytes(target_wrapper[6 + body_len:], "little") != \
        zlib.crc32(body) & 0xFFFFFFFF:
    raise SlotPolicyError("target wrapper checksum/CRC is invalid")
  if body[:3] != FACTORY_FRONT_RESET or \
      body[0xA8A0:0xA8A3] != FACTORY_FRONT_LEGACY_HOOK or \
      body[0xA8DF:0xA8E2] != FACTORY_FRONT_DETACH_HOOK or \
      body[0xBDE9:0xBDEC] != FACTORY_FRONT_PRE_ATTACH_HOOK:
    raise SlotPolicyError("target wrapper does not preserve all factory-front hooks")
  if not expected_loader or len(expected_loader) > \
      FACTORY_FRONT_GUARD_START - FACTORY_FRONT_LOADER_START:
    raise SlotPolicyError("expected loader is empty or exceeds guarded island")
  if len(expected_loader) != EXPECTED_LOADER_BYTES or \
      sha256(expected_loader) != EXPECTED_LOADER_SHA256:
    raise SlotPolicyError("expected loader is not the policy-pinned build")
  observed_loader = body[
    FACTORY_FRONT_LOADER_START:FACTORY_FRONT_LOADER_START + len(expected_loader)]
  if observed_loader != expected_loader:
    raise SlotPolicyError("target wrapper loader bytes do not match expected build")
  if any(body[FACTORY_FRONT_GUARD_START:0x8000]):
    raise SlotPolicyError("target wrapper loader overflow guard changed")
  if sha256(target_wrapper) != EXPECTED_PATCHED_WRAPPER_SHA256:
    raise SlotPolicyError("target wrapper is not the policy-pinned complete build")
  return {
    "wrapper_sha256": sha256(target_wrapper),
    "loader_sha256": sha256(expected_loader),
    "loader_bytes": len(expected_loader),
  }


def validate_factory_front_embedded_wrapper(target_wrapper: bytes,
                                            expected_loader: bytes) -> dict:
  """Pin the complete image0-only loader + LZSS derivative."""
  if len(target_wrapper) < 10:
    raise SlotPolicyError("embedded target wrapper is truncated")
  body_len = int.from_bytes(target_wrapper[:4], "little")
  if body_len + 10 != len(target_wrapper):
    raise SlotPolicyError("embedded target wrapper framing is invalid")
  body = target_wrapper[4:4 + body_len]
  if target_wrapper[4 + body_len] != 0xA5 or \
      target_wrapper[5 + body_len] != sum(body) & 0xFF or \
      int.from_bytes(target_wrapper[6 + body_len:], "little") != \
        zlib.crc32(body) & 0xFFFFFFFF:
    raise SlotPolicyError("embedded target wrapper checksum/CRC is invalid")
  if body[:3] != FACTORY_FRONT_RESET or \
      body[0xA8A0:0xA8A3] != FACTORY_FRONT_LEGACY_HOOK or \
      body[0xA8DF:0xA8E2] != FACTORY_FRONT_DETACH_HOOK or \
      body[0xBDE9:0xBDEC] != FACTORY_FRONT_PRE_ATTACH_HOOK:
    raise SlotPolicyError("embedded target does not preserve all factory-front hooks")
  if len(expected_loader) != EXPECTED_EMBEDDED_LOADER_BYTES or \
      sha256(expected_loader) != EXPECTED_EMBEDDED_LOADER_SHA256:
    raise SlotPolicyError("embedded expected loader is not the policy-pinned build")
  observed_loader = body[
    FACTORY_FRONT_LOADER_START:
    FACTORY_FRONT_LOADER_START + len(expected_loader)]
  if observed_loader != expected_loader:
    raise SlotPolicyError("embedded target loader bytes do not match expected build")
  if any(body[FACTORY_FRONT_GUARD_START:0x8000]):
    raise SlotPolicyError("embedded target loader overflow guard changed")
  container = body[EMBEDDED_CONTAINER_START:EMBEDDED_CONTAINER_END]
  if sha256(container) != EXPECTED_EMBEDDED_CONTAINER_SHA256 or \
      container[:12] != bytes.fromhex(
        "46 52 53 34 16 33 28 20 d7 78 ad 94"):
    raise SlotPolicyError("embedded LZSS container is not the policy-pinned build")
  if any(body[EMBEDDED_CONTAINER_END:EMBEDDED_BANK0_END]):
    raise SlotPolicyError("embedded bank0 tail guard changed")
  if sha256(target_wrapper) != EXPECTED_EMBEDDED_WRAPPER_SHA256:
    raise SlotPolicyError(
      "embedded target wrapper is not the policy-pinned complete build")
  return {
    "wrapper_sha256": sha256(target_wrapper),
    "loader_sha256": sha256(expected_loader),
    "loader_bytes": len(expected_loader),
    "container_sha256": sha256(container),
    "container_bytes": len(container),
    "image1_required": False,
  }


def validate_slot_preserving_update(
    operation: str,
    writes: Iterable[WriteRange],
    *,
    target_wrapper: bytes,
    expected_loader: bytes,
) -> dict:
  """Reject any update that can mutate the conditional slot or orphan it.

  This gate is intentionally stricter than the physical Flash permits. A
  full/exact-factory restore is a separate explicit deactivation operation,
  never a slot-preserving update.
  """
  ranges = tuple(writes)
  if any(region.overlaps(IMAGE1_START, FLASH_SIZE) for region in ranges):
    raise SlotPolicyError(
      f"{operation} touches forbidden image1 domain 0x20000..0x3ffff")
  target = validate_factory_front_wrapper(target_wrapper, expected_loader)
  return {
    "operation": operation,
    "slot": "0x3c000..0x3ffff",
    "slot_bytes_preserved": True,
    "factory_front_preserved": True,
    "target": target,
    "write_ranges": [f"0x{x.start:05x}..0x{x.end - 1:05x}" for x in ranges],
  }


def validate_explicit_deactivation(operation: str, writes: Iterable[WriteRange],
                                   *, target_full: bytes,
                                   confirmation: str) -> dict:
  """Allow an exact restore only when intentionally discarding the feature."""
  expected = "DEACTIVATE-FACTORY-FRONT-AND-DISCARD-RAW-SLOT"
  if confirmation != expected:
    raise SlotPolicyError(f"explicit deactivation requires exact token: {expected}")
  ranges = tuple(writes)
  cursor = 0
  for region in ranges:
    if region.start != cursor:
      raise SlotPolicyError("deactivation ranges must be ordered and contiguous")
    cursor = region.end
  if not ranges or cursor != FLASH_SIZE:
    raise SlotPolicyError("deactivation must describe the complete 256 KiB restore")
  if len(target_full) != FLASH_SIZE or sha256(target_full) != EXACT_FACTORY_FULL_SHA256:
    raise SlotPolicyError("deactivation target is not exact 127A factory full Flash")
  if sha256(target_full[:0x100]) != EXACT_127A_CONFIG_SHA256:
    raise SlotPolicyError("deactivation target does not preserve exact 127A config")
  return {
    "operation": operation,
    "factory_front_preserved": False,
    "slot_bytes_preserved": False,
    "result": "exact factory restore; RAW slot intentionally discarded",
    "target_full_sha256": sha256(target_full),
  }


def validate_slot_provision(serial: str, current_config: bytes,
                            raw_a24f: bytes, erase_range: WriteRange) -> dict:
  """Validate data for a future board-bound slot writer; perform no I/O."""
  if serial != "AAAABBBC127A" or sha256(current_config) != EXACT_127A_CONFIG_SHA256:
    raise SlotPolicyError("slot provision is not bound to exact AAAABBBC127A config")
  if erase_range != WriteRange(RAW_SLOT_START, RAW_SLOT_END):
    raise SlotPolicyError("slot provision must erase exactly 0x3c000..0x3ffff")
  if sha256(raw_a24f) != EXPECTED_RAW_A24F_SHA256 or len(raw_a24f) > \
      RAW_SLOT_END - RAW_SLOT_START:
    raise SlotPolicyError("slot provision A24F hash/size changed")
  if raw_a24f[:4] != b"A24F" or \
      raw_a24f[4:28].split(b"\0", 1)[0] != EXPECTED_RAW_VERSION:
    raise SlotPolicyError("slot provision A24F identity changed")
  body_len = struct.unpack_from("<I", raw_a24f, 0x1C)[0]
  stored_crc = struct.unpack_from("<I", raw_a24f, 0x20)[0]
  if body_len != EXPECTED_RAW_BODY_LEN or stored_crc != EXPECTED_RAW_CRC or \
      stored_crc != zlib.crc32(raw_a24f[:0x20] + raw_a24f[0x40:]) & 0xFFFFFFFF:
    raise SlotPolicyError("slot provision A24F length/CRC changed")
  return {
    "serial": serial,
    "config_sha256": sha256(current_config),
    "slot": "0x3c000..0x3ffff",
    "a24f_sha256": sha256(raw_a24f),
    "a24f_bytes": len(raw_a24f),
    "persistent_writes": 0,
    "status": "VALIDATED_INPUT_ONLY_NO_WRITER",
  }
