#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
OUT_DIR="$ROOT_DIR/docs/firmware"
POLAROID_HEADER="$ROOT_DIR/src/polaroid_store.h"
BOOT_APP0_DEFAULT="$HOME/esp32/tools/arduino-data/packages/esp32/hardware/esp32/3.0.7-cn/tools/partitions/boot_app0.bin"
BOOT_APP0_PATH="${BOOT_APP0_PATH:-$BOOT_APP0_DEFAULT}"

NO_BUILD=0
NOTES=""

usage() {
  cat <<'EOF'
Usage: ./tools/publish-web-flasher.sh [--no-build] [--notes "<changelog>"]

Packages Pocket Crayon Aquarium ESP32-S3 firmware binaries into docs/firmware/
and generates docs/firmware/manifest.json for the self-hosted Web Serial Flasher.

Options:
  --no-build          Skip ./build.sh and reuse existing build/ artifacts
  --notes "<text>"    Changelog notes written into docs/firmware/manifest.json
  -h, --help          Show this help message

Note: This script NEVER runs git commit or git push.
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --no-build)
      NO_BUILD=1
      shift
      ;;
    --notes)
      if [[ $# -lt 2 ]]; then
        echo "Error: --notes requires a value" >&2
        exit 1
      fi
      NOTES="$2"
      shift 2
      ;;
    --notes=*)
      NOTES="${1#*=}"
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Error: unknown argument: $1" >&2
      usage >&2
      exit 1
      ;;
  esac
done

if [[ "$NO_BUILD" -eq 0 ]]; then
  echo "[1/4] Building firmware via ./build.sh ..."
  "$ROOT_DIR/build.sh"
else
  echo "[1/4] Skipping build (--no-build), reusing build/ ..."
fi

APP_BIN="$BUILD_DIR/aquarium.ino.bin"
BOOTLOADER_BIN="$BUILD_DIR/aquarium.ino.bootloader.bin"
PARTITIONS_BIN="$BUILD_DIR/aquarium.ino.partitions.bin"

for f in "$POLAROID_HEADER" "$APP_BIN" "$BOOTLOADER_BIN" "$PARTITIONS_BIN" "$BOOT_APP0_PATH"; do
  if [[ ! -f "$f" ]]; then
    echo "Error: required file not found: $f" >&2
    exit 1
  fi
done

PYTHON_BIN="/usr/bin/python3"
if [[ ! -x "$PYTHON_BIN" ]]; then
  PYTHON_BIN="$(command -v python3)"
fi

echo "[2/4] Copying firmware images into docs/firmware/ ..."
mkdir -p "$OUT_DIR"
cp -f "$BOOTLOADER_BIN" "$OUT_DIR/aquarium.ino.bootloader.bin"
cp -f "$PARTITIONS_BIN" "$OUT_DIR/aquarium.ino.partitions.bin"
cp -f "$BOOT_APP0_PATH" "$OUT_DIR/boot_app0.bin"
cp -f "$APP_BIN" "$OUT_DIR/aquarium.ino.bin"

echo "[3/4] Validating ESP32-S3 headers and generating docs/firmware/manifest.json ..."
"$PYTHON_BIN" - "$POLAROID_HEADER" "$OUT_DIR" "$NOTES" <<'PY'
import datetime
import hashlib
import json
import os
import re
import struct
import sys

header_path, out_dir, notes = sys.argv[1], sys.argv[2], sys.argv[3]

with open(header_path, "r", encoding="utf-8") as fh:
    header_text = fh.read()

ver_match = re.search(r'FirmwareVersion\s*\[\s*\]\s*=\s*"([^"]+)"', header_text)
if not ver_match:
    sys.stderr.write(f"Error: could not extract FirmwareVersion from {header_path}\n")
    sys.exit(1)
version = ver_match.group(1)

MAX_APP_BYTES = 3145728  # 0x300000 (3 MB app0 partition)
ESP_MAGIC = 0xE9
ESP32_S3_CHIP_ID = 9

part_specs = [
    {
        "id": "bootloader",
        "label": "二级引导程序 (bootloader)",
        "file": "aquarium.ino.bootloader.bin",
        "offset": 0x0,
        "offsetHex": "0x0",
        "inUpgrade": False,
    },
    {
        "id": "partitions",
        "label": "16MB 分区表 (partitions)",
        "file": "aquarium.ino.partitions.bin",
        "offset": 0x8000,
        "offsetHex": "0x8000",
        "inUpgrade": False,
    },
    {
        "id": "otadata",
        "label": "OTA 引导槽位重置 (boot_app0)",
        "file": "boot_app0.bin",
        "offset": 0xE000,
        "offsetHex": "0xe000",
        "inUpgrade": True,
    },
    {
        "id": "app0",
        "label": "主程序固件 (app0)",
        "file": "aquarium.ino.bin",
        "offset": 0x10000,
        "offsetHex": "0x10000",
        "inUpgrade": True,
    },
]

parts_out = []
upgrade_parts_out = []

for spec in part_specs:
    fpath = os.path.join(out_dir, spec["file"])
    with open(fpath, "rb") as bf:
        data = bf.read()
    size = len(data)
    if size == 0:
        sys.stderr.write(f"Error: {spec['file']} is empty\n")
        sys.exit(1)

    if spec["id"] == "app0":
        if size > MAX_APP_BYTES:
            sys.stderr.write(
                f"Error: {spec['file']} size {size} exceeds app0 limit {MAX_APP_BYTES} bytes\n"
            )
            sys.exit(1)
        if size < 65536:
            sys.stderr.write(f"Error: {spec['file']} size {size} is unexpectedly small\n")
            sys.exit(1)
        magic = data[0]
        chip_id = struct.unpack_from("<H", data, 12)[0]
        if magic != ESP_MAGIC:
            sys.stderr.write(
                f"Error: {spec['file']} magic byte is 0x{magic:02x}, expected 0x{ESP_MAGIC:02x}\n"
            )
            sys.exit(1)
        if chip_id != ESP32_S3_CHIP_ID:
            sys.stderr.write(
                f"Error: {spec['file']} chip_id is {chip_id}, expected {ESP32_S3_CHIP_ID} (ESP32-S3)\n"
            )
            sys.exit(1)
    elif spec["id"] == "bootloader":
        if size > 0x8000:
            sys.stderr.write(f"Error: {spec['file']} size {size} exceeds 32768 bytes\n")
            sys.exit(1)
        magic = data[0]
        chip_id = struct.unpack_from("<H", data, 12)[0]
        if magic != ESP_MAGIC or chip_id != ESP32_S3_CHIP_ID:
            sys.stderr.write(
                f"Error: {spec['file']} header invalid (magic=0x{magic:02x}, chip_id={chip_id})\n"
            )
            sys.exit(1)
    elif spec["id"] == "partitions":
        if size > 0x1000 or data[:2] != b"\xaa\x50":
            sys.stderr.write(f"Error: {spec['file']} is not a valid ESP32 partition table\n")
            sys.exit(1)
    elif spec["id"] == "otadata":
        if size != 8192:
            sys.stderr.write(f"Error: {spec['file']} size {size} != 8192 bytes\n")
            sys.exit(1)

    md5_hex = hashlib.md5(data).hexdigest()
    sha256_hex = hashlib.sha256(data).hexdigest()
    cache_hash = sha256_hex[:12]

    entry = {
        "id": spec["id"],
        "label": spec["label"],
        "file": spec["file"],
        "path": f"firmware/{spec['file']}",
        "offset": spec["offset"],
        "offsetHex": spec["offsetHex"],
        "size": size,
        "md5": md5_hex,
        "sha256": sha256_hex,
        "cacheHash": cache_hash,
    }
    parts_out.append(entry)
    if spec["inUpgrade"]:
        upgrade_parts_out.append(entry)

built_at = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
resolved_notes = notes.strip() or version
manifest = {
    "name": "Pocket Crayon Aquarium",
    "version": version,
    "builtAt": built_at,
    "notes": resolved_notes,
    "chipFamily": "ESP32-S3",
    "board": "Waveshare ESP32-S3-Touch-LCD-2.8 V2",
    "partitionScheme": "app3M_fat9M_16MB",
    "maxAppBytes": MAX_APP_BYTES,
    "upgradeParts": upgrade_parts_out,
    "parts": parts_out,
}

manifest_path = os.path.join(out_dir, "manifest.json")
with open(manifest_path, "w", encoding="utf-8") as mf:
    json.dump(manifest, mf, ensure_ascii=False, indent=2)
    mf.write("\n")

print(f"Published Pocket Crayon Aquarium {version} ({built_at})")
print(f"Notes: {notes}")
for item in parts_out:
    tag = "[upgrade+full]" if item["id"] in ("otadata", "app0") else "[full-only]   "
    print(
        f"  {tag} {item['offsetHex']:<7} {item['file']:<30} "
        f"{item['size']:>9,} B  md5={item['md5']}  v={item['cacheHash']}"
    )
PY

echo "[4/4] Done! Output written to docs/firmware/manifest.json"
echo "Reminder: review changes with 'git status' and commit/push manually when ready."
