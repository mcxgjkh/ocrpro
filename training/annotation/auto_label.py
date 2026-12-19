#!/usr/bin/env python3
"""Auto-label line images with the native OCR engine to produce PSEUDO labels.

Pseudo labels are model output, not ground truth (plan 5.3 / 13.2). Every entry is
written with `label_source = "pseudo_label"`, the model id and the raw confidence so
downstream training can filter or weight them, and evaluation must never treat them
as verified references.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def run_cli(cli: Path, rec_model: Path, images: list[Path], extra: list[str]) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "lines.json"
        cmd = [str(cli), "rec-lines", str(out), "--rec", str(rec_model), *extra,
               *[str(p) for p in images]]
        proc = subprocess.run(cmd, capture_output=True, text=True, env=dict(os.environ))
        if proc.returncode != 0 or not out.exists():
            raise RuntimeError((proc.stderr or proc.stdout)[-400:])
        return json.loads(out.read_text(encoding="utf-8"))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--images", nargs="+", required=True)
    parser.add_argument("--rec", required=True)
    parser.add_argument("--cli", default=str(ROOT / "build" / "ocrpro_cli"))
    parser.add_argument("--model-id", default="")
    parser.add_argument("--out", required=True)
    parser.add_argument("--min-confidence", type=float, default=0.0)
    args = parser.parse_args(argv)

    images = [Path(p) for p in args.images]
    doc = run_cli(Path(args.cli), Path(args.rec), images,
                  ["--model-id", args.model_id] if args.model_id else [])
    entries = []
    kept = 0
    for page, path in zip(doc.get("pages", []), images):
        nodes = page.get("ocr_results", [])
        if not nodes:
            continue
        node = nodes[0]
        text = node.get("text", "")
        confidence = float(node.get("confidence", 0.0))
        if not text.strip() or confidence < args.min_confidence:
            continue
        kept += 1
        entries.append({
            "image": str(path),
            "text": text,
            "confidence": round(confidence, 4),
            "label_source": "pseudo_label",
            "verified": False,
            "model_id": node.get("model_id", ""),
            "backend": node.get("backend", ""),
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        })
    payload = {
        "label_source": "pseudo_label",
        "verified": False,
        "warning": "Model output, not ground truth. Usable for experimental training only; "
                   "never for accuracy claims.",
        "rec_model": args.rec,
        "images": len(images),
        "kept": kept,
        "samples": entries,
    }
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(payload, ensure_ascii=False, indent=1), encoding="utf-8")
    print(json.dumps({"images": len(images), "kept": kept, "out": str(out)}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
