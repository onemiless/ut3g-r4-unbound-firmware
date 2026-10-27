#!/usr/bin/env python3
"""Rebuild a bounded, unbound R4-family wrapper without opening hardware."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
SOURCE = HERE / "source"
sys.path.insert(0, str(SOURCE / "scripts"))
import build_factory_front_a31 as composer


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument("--baseline", action="store_true")
  args = parser.parse_args()
  compiler = subprocess.check_output(["sdcc", "--version"], text=True)
  if "4.6.0 #16555" not in compiler:
    raise ValueError("requires previously qualified SDCC 4.6.0 #16555")
  factory = (HERE / "reference/factory.bin").read_bytes()
  r4 = (HERE / "reference/R4.bin").read_bytes()
  def sha(data):
    return hashlib.sha256(data).hexdigest()
  if sha(factory) != "25cc38014b7921309771ed2986c392ba2779c36aa7150a1add4ffd4c9982078b":
    raise ValueError("factory reference changed")
  if sha(r4) != "99db5e2ec62c2b24124385ca7cbab2f9dd63872f773b7c92cb0c483bbc129af4":
    raise ValueError("R4 reference changed")
  if sha((SOURCE / "factory_front/entry.s").read_bytes()) != composer.ENTRY_SOURCE_SHA:
    raise ValueError("factory dispatcher source changed")
  if sha((SOURCE / "factory_front/loader.c").read_bytes()) != "fd2029fa4d6be600a0dae849f36e5e9d840e3e8d1db8ff25ffb26c66e1bcb286":
    raise ValueError("unbound loader source changed")
  composer.VERSION = b"ffraw-a31-r4" if args.baseline else b"ffraw-sp8516-r1"
  output = HERE / ("baseline" if args.baseline else "candidate")
  output.mkdir(exist_ok=True)
  log = []
  def run(command):
    result = subprocess.run(command, cwd=SOURCE, capture_output=True, text=True, timeout=90)
    log.append(repr(command) + "\n" + result.stdout + result.stderr)
    (output / "build.log").write_text("\n".join(log))
    if result.returncode:
      raise RuntimeError("build failed; see " + str(output / "build.log"))
  run(["make", "-C", "handmade", "-B", "FACTORY_FRONT_RAW_VERSION=" + composer.VERSION.decode(), "build/firmware_factory_front_raw.a24f"])
  raw = (SOURCE / "handmade/build/firmware_factory_front_raw.a24f").read_bytes()
  _, config = composer.prepare_config(raw, factory)
  (SOURCE / "factory_front/a31_config.h").write_text(config)
  run(["make", "-C", "factory_front", "-B", "BUILD=build_a31",
       "CFLAGS_EXTRA=-DFACTORY_FRONT_EMBEDDED_RAW=1 -DFACTORY_FRONT_A31=1 '-DFACTORY_FRONT_A31_CONFIG_HEADER=\"a31_config.h\"'",
       "build_a31/factory_front_loader.bin"])
  loader = (SOURCE / "factory_front/build_a31/factory_front_loader.bin").read_bytes()
  wrapper, layout = composer.compose(factory, loader, raw)
  if args.baseline and wrapper != r4:
    raise ValueError("baseline wrapper did not reproduce R4")
  name = "R4_reproduced.bin" if args.baseline else "UT3G_SP8516_UNBOUND_R1_OFFLINE.bin"
  (output / name).write_bytes(wrapper)
  manifest = {"status": "R4_EXACT_REPRODUCTION" if args.baseline else "OFFLINE_CANDIDATE_NOT_FOR_FLASH",
              "firmware": name, "wrapper_sha256": sha(wrapper), "bytes": len(wrapper), "raw": layout,
              "uid_binding": False, "hardware_io": False, "sp_changes": [], "tinygrad_changes": [],
              "official_sp": "a06366ce9246962f313380e4ebe15955e720e7a5",
              "official_tinygrad": "92b742f711c7d216fd3ed7a46a30a959e3c43bd4",
              "usb_product_is_compatibility_alias_not_source_sha": not args.baseline,
              "source_sha256": {str(p.relative_to(SOURCE)): sha(p.read_bytes()) for p in sorted(SOURCE.rglob('*'))
                                if p.is_file() and not any(x.startswith('build') or x == '__pycache__' for x in p.relative_to(SOURCE).parts[:-1])}}
  (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
  print(json.dumps({k: manifest[k] for k in ("status", "firmware", "wrapper_sha256", "bytes")}, indent=2))


if __name__ == "__main__":
  main()
