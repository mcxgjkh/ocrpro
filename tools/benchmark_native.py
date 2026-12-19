#!/usr/bin/env python3
"""End-to-end native OCR benchmark using ocrpro_cli and the shared model registry.

Loads each model's det/rec files once per process, runs the CLI over the given page
images and records wall time, per-model node counts, and peak RSS (Linux `/usr/bin/time`).
Model binaries and benchmark outputs stay local; reports contain no recognized text.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REGISTRY = ROOT / "ml" / "models" / "model_registry.json"
DEFAULT_MODELS = ["ppocrv6-tiny-onnx", "ppocrv6-small-onnx", "ppocrv5-mobile-onnx", "rapidocr-ppocrv4-onnx"]


def resolve_model_dir(models_root: Path, model: dict) -> Path | None:
    """Locate `<root>/<category>/<id>/<version>` preferring the CURRENT pointer."""
    base = models_root / model.get("category", "General") / model["id"]
    current = base / "CURRENT"
    version = current.read_text(encoding="utf-8").strip() if current.is_file() else model.get("version", "")
    target = base / version
    return target if target.is_dir() else None


def pick_det_rec(model: dict, model_dir: Path) -> tuple[Path, Path] | None:
    names = [f["name"] for f in model.get("files", [])]
    det = next((n for n in names if "det" in n.lower()), None)
    rec = next((n for n in names if "rec" in n.lower()), None)
    if not det or not rec:
        return None
    det_path, rec_path = model_dir / det, model_dir / rec
    if det_path.is_file() and rec_path.is_file():
        return det_path, rec_path
    return None


def run_cli(cli: str, det: Path, rec: Path, images: list[Path], out_json: Path,
            ort_lib: str = "") -> dict:
    env = dict(os.environ)
    if ort_lib:
        env["OCRPRO_ONNXRUNTIME_LIB"] = ort_lib
    cmd = [cli, "recognize", str(out_json), "--det", str(det), "--rec", str(rec), "--title", "benchmark"]
    cmd += [str(p) for p in images]
    use_time = Path("/usr/bin/time").exists()
    if use_time:
        cmd = ["/usr/bin/time", "-f", "OCRPRO_METRICS elapsed=%e maxrss_kb=%M"] + cmd
    start = time.perf_counter()
    proc = subprocess.run(cmd, capture_output=True, text=True, env=env)
    wall = time.perf_counter() - start
    if proc.returncode != 0:
        raise RuntimeError("ocrpro_cli failed: " + (proc.stderr or proc.stdout)[-400:])
    elapsed = wall
    maxrss_kb = None
    m = re.search(r"OCRPRO_METRICS elapsed=([\d.]+) maxrss_kb=(\d+)", proc.stderr)
    if m:
        elapsed, maxrss_kb = float(m.group(1)), int(m.group(2))
    nodes = pages = 0
    if out_json.is_file():
        try:
            doc = json.loads(out_json.read_text(encoding="utf-8"))
            pages = len(doc.get("pages", []))
            nodes = sum(len(p.get("ocr_results", [])) for p in doc.get("pages", []))
        except Exception:
            pass
    return {"elapsed_s": round(elapsed, 3), "maxrss_mb": round(maxrss_kb / 1024, 1) if maxrss_kb else None,
            "pages": pages, "nodes": nodes, "ms_per_page": round(elapsed * 1000 / max(1, pages), 1)}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--images", nargs="+", default=[])
    parser.add_argument("--models", nargs="+", default=DEFAULT_MODELS)
    parser.add_argument("--models-root", default=str(ROOT / "OCRProData" / "Models"))
    parser.add_argument("--cli", default=str(ROOT / "build" / "ocrpro_cli"))
    parser.add_argument("--ort-lib", default=os.environ.get("OCRPRO_ONNXRUNTIME_LIB", ""))
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    if shutil.which(args.cli) is None and not Path(args.cli).is_file():
        print("ocrpro_cli not found; build the project first", file=sys.stderr)
        return 1
    images = [Path(p) for p in args.images]
    if not images:
        print("no images supplied", file=sys.stderr)
        return 1
    registry = json.loads(REGISTRY.read_text(encoding="utf-8"))
    by_id = {m["id"]: m for m in registry.get("models", [])}
    report = {"images": len(images), "models": {}}
    with tempfile.TemporaryDirectory() as tmp:
        for model_id in args.models:
            model = by_id.get(model_id)
            if model is None:
                report["models"][model_id] = {"error": "not in registry"}
                continue
            model_dir = resolve_model_dir(Path(args.models_root), model)
            pair = pick_det_rec(model, model_dir) if model_dir else None
            if pair is None:
                report["models"][model_id] = {"error": "models not installed locally (run tools/fetch_models.py)"}
                continue
            try:
                stats = run_cli(args.cli, pair[0], pair[1], images, Path(tmp) / f"{model_id}.json", args.ort_lib)
                stats["hardware"] = "local CPU (see environment)"
                report["models"][model_id] = stats
            except Exception as exc:
                report["models"][model_id] = {"error": str(exc)}
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
