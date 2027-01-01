#!/usr/bin/env python3
"""
Reproducible generator for src/phone_studio.h's kPhoneStudioHtmlGz array from tools/phone_studio.html.
- Validates embedded <script> blocks via `node --check` (when Node.js is available).
- Compresses deterministically with gzip level 9 (mtime=0) and updates ONLY the kPhoneStudioHtmlGz array.
- Verifies lossless round-trip decompression and checks required B29/B30 endpoints/UI hooks.
"""
import gzip
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HTML_PATH = os.path.join(ROOT, "tools", "phone_studio.html")
HEADER_PATH = os.path.join(ROOT, "src", "phone_studio.h")


def validate_js(html: str) -> None:
    scripts = re.findall(r"<script[^>]*>(.*?)</script>", html, re.S)
    if not scripts:
        raise RuntimeError("No <script> block found in tools/phone_studio.html")
    js = "\n".join(scripts)
    with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False, encoding="utf-8") as tf:
        tf.write(js)
        tmp_path = tf.name
    try:
        res = subprocess.run(["node", "--check", tmp_path], capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"node --check failed:\n{res.stderr}")
    finally:
        os.unlink(tmp_path)


def verify_required_tokens(html: str) -> None:
    required = [
        "/gallery_recovery",
        "/gallery_recovery_preview",
        "/gallery_recovery_export",
        "/gallery_recovery_restore",
        "/gallery_recovery_free_slot",
        "相册需要恢复",
        "待恢复照片",
        "导出照片",
        "恢复至相册",
        "read_fails",
        "transient_fails",
        "pending_cleanup",
    ]
    missing = [tok for tok in required if tok not in html]
    if missing:
        raise RuntimeError(f"Missing required Phone Studio tokens: {missing}")


def main() -> int:
    html = open(HTML_PATH, "r", encoding="utf-8").read()
    validate_js(html)
    verify_required_tokens(html)

    raw_bytes = html.encode("utf-8")
    gz_bytes = gzip.compress(raw_bytes, compresslevel=9, mtime=0)

    # Round-trip lossless check
    roundtrip = gzip.decompress(gz_bytes).decode("utf-8")
    if roundtrip != html:
        raise RuntimeError("Gzip round-trip mismatch!")

    lines = []
    for i in range(0, len(gz_bytes), 16):
        chunk = gz_bytes[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    arr_body = "\n".join(lines)

    hdr = open(HEADER_PATH, "r", encoding="utf-8").read()
    pat = re.compile(
        r"(static const uint8_t kPhoneStudioHtmlGz\[\] PROGMEM = \{)\n.*?\n(\};)",
        re.S,
    )
    if not pat.search(hdr):
        raise RuntimeError("Could not locate kPhoneStudioHtmlGz array in src/phone_studio.h")

    new_hdr = pat.sub(lambda m: f"{m.group(1)}\n{arr_body}\n{m.group(2)}", hdr, count=1)
    open(HEADER_PATH, "w", encoding="utf-8").write(new_hdr)
    print(f"build_phone_studio.py: OK (html={len(raw_bytes)} B -> gz={len(gz_bytes)} B, JS syntax + roundtrip verified)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
