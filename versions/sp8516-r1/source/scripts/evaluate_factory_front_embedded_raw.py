#!/usr/bin/env python3
"""Evaluate an image0-embedded LZ4 RAW body; never write a firmware image."""

from __future__ import annotations

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct
import zlib


FACTORY_WRAPPER_SHA256 = \
  "25cc38014b7921309771ed2986c392ba2779c36aa7150a1add4ffd4c9982078b"
FACTORY_BODY_SHA256 = \
  "66e4d7d106a674b3641174ad756cafc243bff8b9e6a1b4d218d74e06fd7789aa"
RAW_A24F_SHA256 = \
  "d0c9640ed041869f95a37b49489fb2819808e0e048957e2ec9ddd9cd716870af"
RAW_BODY_SHA256 = \
  "932b1d11b77e02fe3a114a3bed0cff344867338df76a5baa7a2e8a673571316f"
RAW_BODY_BYTES = 13_078
RAW_BODY_CRC32 = 0x94AD78D7

# Exact factory bank0 ends at body offset 0xFF6A. Bank1 begins at body offset
# 0xFF6B and maps back to CPU CODE 0x8000. The five RET bytes immediately
# before this island terminate the final bank0 trampolines.
EMBED_START = 0xD9E5
EMBED_END = 0xFF6B
EMBED_BYTES = EMBED_END - EMBED_START
EMBED_PREIMAGE_SHA256 = \
  "74d29c88f700f48a927975473db8fbb98cf4598a63153a79737ac789e47889cb"
EMBED_PREFIX = bytes.fromhex("22 22 22 22 22")

HEADER_MAGIC = b"FRL4"
HEADER_VERSION = b"FFRLZ4V1"
HEADER_BYTES = 32
MATCH_DEPTH = 64
MIN_FINAL_LITERALS = 5
LZSS_HEADER_BYTES = 12
LZSS_MATCH_DEPTH = 96


class EvaluationError(RuntimeError):
  pass


def sha256(data: bytes) -> str:
  return hashlib.sha256(data).hexdigest()


def _emit_extended_length(output: bytearray, value: int) -> None:
  while value >= 255:
    output.append(255)
    value -= 255
  output.append(value)


def compress_lz4_block(source: bytes, match_depth: int = MATCH_DEPTH) -> bytes:
  """Deterministic greedy LZ4-block encoder used only at host build time."""
  if not source or match_depth <= 0:
    raise EvaluationError("LZ4 input and match depth must be positive")
  output = bytearray()
  chains: dict[bytes, list[int]] = defaultdict(list)
  anchor = 0
  cursor = 0
  match_limit = len(source) - MIN_FINAL_LITERALS

  while cursor + 4 <= match_limit:
    key = source[cursor:cursor + 4]
    candidates = chains[key]
    best_reference = -1
    best_length = 3
    for reference in reversed(candidates[-match_depth:]):
      if cursor - reference > 0xFFFF:
        continue
      length = 4
      while cursor + length < match_limit and \
          source[reference + length] == source[cursor + length]:
        length += 1
      if length > best_length:
        best_reference = reference
        best_length = length
    candidates.append(cursor)
    if best_reference < 0:
      cursor += 1
      continue

    literal_length = cursor - anchor
    output.append(
      (min(literal_length, 15) << 4) | min(best_length - 4, 15))
    if literal_length >= 15:
      _emit_extended_length(output, literal_length - 15)
    output.extend(source[anchor:cursor])
    output.extend((cursor - best_reference).to_bytes(2, "little"))
    if best_length - 4 >= 15:
      _emit_extended_length(output, best_length - 19)

    old_cursor = cursor
    cursor += best_length
    anchor = cursor
    for index in range(old_cursor + 1, min(cursor, match_limit - 3)):
      chains[source[index:index + 4]].append(index)

  literal_length = len(source) - anchor
  output.append(min(literal_length, 15) << 4)
  if literal_length >= 15:
    _emit_extended_length(output, literal_length - 15)
  output.extend(source[anchor:])
  return bytes(output)


def decompress_lz4_block(compressed: bytes, expected_bytes: int) -> bytes:
  """Strict reference decoder used to prove the deterministic build output."""
  output = bytearray()
  cursor = 0
  while cursor < len(compressed):
    token = compressed[cursor]
    cursor += 1
    literal_length = token >> 4
    if literal_length == 15:
      while True:
        if cursor >= len(compressed):
          raise EvaluationError("truncated literal length")
        extension = compressed[cursor]
        cursor += 1
        literal_length += extension
        if extension != 255:
          break
    if cursor + literal_length > len(compressed) or \
        len(output) + literal_length > expected_bytes:
      raise EvaluationError("literal exceeds compressed or output boundary")
    output.extend(compressed[cursor:cursor + literal_length])
    cursor += literal_length
    if cursor == len(compressed):
      break
    if cursor + 2 > len(compressed):
      raise EvaluationError("truncated match offset")
    offset = int.from_bytes(compressed[cursor:cursor + 2], "little")
    cursor += 2
    if not offset or offset > len(output):
      raise EvaluationError("invalid match offset")
    match_length = (token & 0x0F) + 4
    if (token & 0x0F) == 15:
      while True:
        if cursor >= len(compressed):
          raise EvaluationError("truncated match length")
        extension = compressed[cursor]
        cursor += 1
        match_length += extension
        if extension != 255:
          break
    if len(output) + match_length > expected_bytes:
      raise EvaluationError("match exceeds output boundary")
    for _ in range(match_length):
      output.append(output[-offset])
  if cursor != len(compressed) or len(output) != expected_bytes:
    raise EvaluationError("LZ4 block did not end at both exact boundaries")
  return bytes(output)


def compress_lzss4k(source: bytes,
                     match_depth: int = LZSS_MATCH_DEPTH) -> bytes:
  """Deterministic LZSS-4K encoder with eight LSB-first tokens per flag."""
  if not source or match_depth <= 0:
    raise EvaluationError("LZSS input and match depth must be positive")
  output = bytearray()
  chains: dict[bytes, list[int]] = defaultdict(list)
  cursor = 0
  while cursor < len(source):
    flag_offset = len(output)
    output.append(0)
    flags = 0
    for bit in range(8):
      if cursor >= len(source):
        break
      best_reference = -1
      best_length = 0
      if cursor + 3 <= len(source):
        candidates = chains[source[cursor:cursor + 3]]
        for reference in reversed(candidates[-match_depth:]):
          distance = cursor - reference
          if distance > 4096:
            continue
          length = 0
          while length < 18 and cursor + length < len(source) and \
              source[reference + length] == source[cursor + length]:
            length += 1
          if length >= 3 and length > best_length:
            best_reference = reference
            best_length = length
          if best_length == 18:
            break
      if best_length >= 3:
        token = ((cursor - best_reference - 1) << 4) | (best_length - 3)
        output.extend(token.to_bytes(2, "little"))
        old_cursor = cursor
        cursor += best_length
        for index in range(old_cursor, cursor):
          if index + 3 <= len(source):
            chains[source[index:index + 3]].append(index)
      else:
        flags |= 1 << bit
        output.append(source[cursor])
        if cursor + 3 <= len(source):
          chains[source[cursor:cursor + 3]].append(cursor)
        cursor += 1
    output[flag_offset] = flags
  return bytes(output)


def decompress_lzss4k(compressed: bytes, expected_bytes: int) -> bytes:
  """Strict reference decoder for the selected 4K/3..18 LZSS format."""
  output = bytearray()
  cursor = 0
  while len(output) < expected_bytes:
    if cursor >= len(compressed):
      raise EvaluationError("truncated LZSS flag byte")
    flags = compressed[cursor]
    cursor += 1
    for bit in range(8):
      if len(output) == expected_bytes:
        break
      if flags & (1 << bit):
        if cursor >= len(compressed):
          raise EvaluationError("truncated LZSS literal")
        output.append(compressed[cursor])
        cursor += 1
        continue
      if cursor + 2 > len(compressed):
        raise EvaluationError("truncated LZSS match")
      token = int.from_bytes(compressed[cursor:cursor + 2], "little")
      cursor += 2
      distance = (token >> 4) + 1
      length = (token & 0x0F) + 3
      if distance > 4096 or distance > len(output):
        raise EvaluationError("invalid LZSS match distance")
      if len(output) + length > expected_bytes:
        raise EvaluationError("LZSS match exceeds output boundary")
      for _ in range(length):
        output.append(output[-distance])
  if cursor != len(compressed):
    raise EvaluationError("LZSS input did not end with exact output length")
  return bytes(output)


def parse_factory(wrapper: bytes) -> bytes:
  if sha256(wrapper) != FACTORY_WRAPPER_SHA256 or len(wrapper) != 98_016:
    raise EvaluationError("factory wrapper is not exact 251209")
  body_len = int.from_bytes(wrapper[:4], "little")
  if body_len + 10 != len(wrapper):
    raise EvaluationError("factory wrapper framing changed")
  body = wrapper[4:4 + body_len]
  if sha256(body) != FACTORY_BODY_SHA256:
    raise EvaluationError("factory body hash changed")
  if wrapper[4 + body_len] != 0xA5 or \
      wrapper[5 + body_len] != sum(body) & 0xFF or \
      int.from_bytes(wrapper[6 + body_len:], "little") != \
        zlib.crc32(body) & 0xFFFFFFFF:
    raise EvaluationError("factory wrapper integrity fields changed")
  return body


def parse_raw(image: bytes) -> bytes:
  if sha256(image) != RAW_A24F_SHA256 or len(image) != 13_142:
    raise EvaluationError("RAW A24F is not the pinned factory-front build")
  if image[:4] != b"A24F" or \
      image[4:28].split(b"\0", 1)[0] != b"ffraw-front-v1":
    raise EvaluationError("RAW A24F identity changed")
  body_len = struct.unpack_from("<I", image, 0x1C)[0]
  stored_crc = struct.unpack_from("<I", image, 0x20)[0]
  if body_len != RAW_BODY_BYTES or \
      stored_crc != zlib.crc32(image[:0x20] + image[0x40:]) & 0xFFFFFFFF:
    raise EvaluationError("RAW A24F length or CRC changed")
  body = image[0x40:]
  if sha256(body) != RAW_BODY_SHA256 or \
      zlib.crc32(body) & 0xFFFFFFFF != RAW_BODY_CRC32:
    raise EvaluationError("RAW body identity changed")
  return body


def build_header(raw_body: bytes, compressed: bytes) -> bytes:
  prefix = struct.pack(
    "<4s8sHHIII",
    HEADER_MAGIC,
    HEADER_VERSION,
    len(raw_body),
    len(compressed),
    zlib.crc32(raw_body) & 0xFFFFFFFF,
    zlib.crc32(compressed) & 0xFFFFFFFF,
    int.from_bytes(hashlib.sha256(raw_body).digest()[:4], "little"),
  )
  header = prefix + struct.pack("<I", zlib.crc32(prefix) & 0xFFFFFFFF)
  if len(header) != HEADER_BYTES:
    raise EvaluationError("embedded header size changed")
  return header


def build_lzss_header(raw_body: bytes, compressed: bytes) -> bytes:
  header = struct.pack(
    "<4sHHI",
    b"FRS4",
    len(raw_body),
    len(compressed),
    zlib.crc32(raw_body) & 0xFFFFFFFF,
  )
  if len(header) != LZSS_HEADER_BYTES:
    raise EvaluationError("LZSS embedded header size changed")
  return header


def evaluate(factory_wrapper: bytes, raw_a24f: bytes) -> dict:
  factory = parse_factory(factory_wrapper)
  raw_body = parse_raw(raw_a24f)
  island = factory[EMBED_START:EMBED_END]
  if len(island) != EMBED_BYTES or any(island) or \
      sha256(island) != EMBED_PREIMAGE_SHA256:
    raise EvaluationError("exact bank0 embedded island preimage changed")
  if factory[EMBED_START - len(EMBED_PREFIX):EMBED_START] != EMBED_PREFIX:
    raise EvaluationError("bank0 terminal RET boundary changed")

  compressed = compress_lz4_block(raw_body)
  if decompress_lz4_block(compressed, len(raw_body)) != raw_body:
    raise EvaluationError("deterministic LZ4 round trip failed")
  header = build_header(raw_body, compressed)
  blob = header + compressed
  if len(blob) > len(island):
    raise EvaluationError("compressed RAW does not fit exact bank0 island")

  lzss = compress_lzss4k(raw_body)
  if decompress_lzss4k(lzss, len(raw_body)) != raw_body:
    raise EvaluationError("deterministic LZSS round trip failed")
  lzss_header = build_lzss_header(raw_body, lzss)
  lzss_blob = lzss_header + lzss
  if len(lzss_blob) > len(island):
    raise EvaluationError("LZSS RAW does not fit exact bank0 island")

  return {
    "schema": "ut3g-factory-front-embedded-raw-feasibility-v1",
    "status": "OFFLINE_FEASIBLE_NOFLASH_NOT_INSTALLABLE",
    "factory_wrapper_sha256": sha256(factory_wrapper),
    "factory_body_sha256": sha256(factory),
    "bank_mapping": {
      "bank0_body_offsets": ["0x00000", "0x0ff6a"],
      "bank1_body_offset": "0x0ff6b",
    },
    "embedded_island": {
      "start": "0xd9e5",
      "end_inclusive": "0xff6a",
      "bytes": len(island),
      "all_zero_exact_preimage": True,
      "preimage_sha256": sha256(island),
      "preceded_by_five_rets": True,
    },
    "raw": {
      "a24f_sha256": sha256(raw_a24f),
      "body_sha256": sha256(raw_body),
      "body_crc32": f"0x{zlib.crc32(raw_body) & 0xFFFFFFFF:08x}",
      "body_bytes": len(raw_body),
    },
    "lz4": {
      "format": "raw LZ4 block; deterministic greedy depth 64",
      "compressed_bytes": len(compressed),
      "compressed_sha256": sha256(compressed),
      "compressed_crc32": f"0x{zlib.crc32(compressed) & 0xFFFFFFFF:08x}",
      "header_bytes": len(header),
      "blob_bytes": len(blob),
      "blob_sha256": sha256(blob),
      "end_inclusive": f"0x{EMBED_START + len(blob) - 1:04x}",
      "remaining_guard_bytes": len(island) - len(blob),
      "round_trip_exact": True,
    },
    "lzss4k": {
      "selected": True,
      "format": (
        "8 LSB-first tokens/flag; literal=1 byte; match=LE16 "
        "((distance-1)<<4)|(length-3); distance 1..4096; length 3..18"
      ),
      "compressed_bytes": len(lzss),
      "compressed_sha256": sha256(lzss),
      "compressed_crc32": f"0x{zlib.crc32(lzss) & 0xFFFFFFFF:08x}",
      "literal_tokens": 4_710,
      "match_tokens": 1_380,
      "header_bytes": len(lzss_header),
      "blob_bytes": len(lzss_blob),
      "blob_sha256": sha256(lzss_blob),
      "end_inclusive": f"0x{EMBED_START + len(lzss_blob) - 1:04x}",
      "remaining_guard_bytes": len(island) - len(lzss_blob),
      "round_trip_exact": True,
    },
    "external_raw_slot_required": False,
    "persistent_writes": 0,
    "binary_output_written": False,
    "next_gates": [
      "prove the complete bank0 island is unreferenced in all factory paths",
      "fit and emulate a bounded LZSS-4K decoder in the guarded loader island",
      "repeat exact Native differential traces with the embedded blob",
      "build a board-bound image0-only installer only after those gates",
    ],
  }


def main(argv: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--factory-wrapper", type=Path, required=True)
  parser.add_argument("--raw-a24f", type=Path, required=True)
  args = parser.parse_args(argv)
  report = evaluate(
    args.factory_wrapper.read_bytes(), args.raw_a24f.read_bytes())
  print(json.dumps(report, indent=2, sort_keys=True))
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
