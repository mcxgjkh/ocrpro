#!/usr/bin/env python3
"""Download open-licensed CJK fonts used for PDF TrueType subset embedding.

Fonts are stored under OCRProData/Fonts (gitignored) and verified by SHA-256.
Currently only WenQuanYi Micro Hei (Apache-2.0) is registered.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "OCRProData" / "Fonts"
FONTS = {
    "wqy-microhei": {
        "filename": "wqy-microhei.ttc",
        "url": "https://github.com/anthonyfok/fonts-wqy-microhei/raw/master/wqy-microhei.ttc",
        "sha256": "e4bca8df123ce01b104780f576ea1a58b9a5ff1662a91124b6d3180cb6c88212",
        "license": "Apache-2.0",
    },
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def install_font(name: str, out_dir: Path) -> Path:
    spec = FONTS[name]
    out_dir.mkdir(parents=True, exist_ok=True)
    target = out_dir / spec["filename"]
    if target.exists() and sha256_file(target) == spec["sha256"]:
        return target
    part = target.with_suffix(target.suffix + ".part")
    req = urllib.request.Request(spec["url"], headers={"User-Agent": "OCRPro/0.2"})
    with urllib.request.urlopen(req, timeout=180) as resp, open(part, "wb") as dst:
        while True:
            chunk = resp.read(1 << 16)
            if not chunk:
                break
            dst.write(chunk)
    actual = sha256_file(part)
    if actual != spec["sha256"]:
        part.unlink(missing_ok=True)
        raise ValueError(f"sha256 mismatch for {spec['filename']}")
    part.replace(target)
    return target


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--font", default="wqy-microhei", choices=sorted(FONTS))
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args(argv)
    if args.list:
        print(json.dumps(FONTS, ensure_ascii=False, indent=2))
        return 0
    target = install_font(args.font, Path(args.out))
    print(f"installed {target} ({target.stat().st_size} bytes, sha256 verified)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
