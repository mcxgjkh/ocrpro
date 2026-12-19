#!/usr/bin/env python3
"""Formula recognition backend: fills ODM formula blocks with LaTeX.

Uses the optional `rapid_latex_ocr` package (MIT, model files from
RapidAI/RapidLaTeXOCR release v0.0.0, registered in ml/models/model_registry.json
under `rapid-latex-ocr-onnx`). Model binaries are never committed; the tool reads
them from OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 by default.

Only Formula blocks with an empty `formula_latex` and `unrecognized=false` are
processed. If recognition fails or returns empty, the block is marked
`unrecognized=true` so the exporter keeps the original image evidence instead of
inventing a formula.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_MODEL_DIR = ROOT / "OCRProData" / "Models" / "Formula" / "rapid-latex-ocr" / "0.0.9"
REGISTRY_PATH = ROOT / "ml" / "models" / "model_registry.json"


def load_registry(path: Path = REGISTRY_PATH) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


def crop_block(page: dict, block: dict, image_root: Path | None):
    """Crop the block region from the page's original image (PIL.Image or None)."""
    from PIL import Image

    rel = page.get("original_image") or ""
    if not rel:
        return None
    candidates = [Path(rel)]
    if image_root is not None:
        candidates.append(Path(image_root) / rel)
    path = next((p for p in candidates if p.is_file()), None)
    if path is None:
        return None
    image = Image.open(path).convert("RGB")
    bbox = block.get("bbox") or {}
    x = max(0, int(float(bbox.get("x", 0))) - 4)
    y = max(0, int(float(bbox.get("y", 0))) - 4)
    x2 = min(image.width, int(float(bbox.get("x", 0) + float(bbox.get("w", 0))) + 4))
    y2 = min(image.height, int(float(bbox.get("y", 0) + float(bbox.get("h", 0))) + 4))
    if x2 - x < 4 or y2 - y < 4:
        return None
    return image.crop((x, y, x2, y2))


def apply_formulas(
    doc: dict,
    crop_fn: Callable[[dict, dict], object],
    recognize_fn: Callable[[object], str],
    limit: int | None = None,
) -> dict:
    """Fill formula_latex on eligible blocks; returns summary counters (no text)."""
    counters = {"candidates": 0, "recognized": 0, "failed": 0, "no_image": 0}
    for page in doc.get("pages", []):
        for block in page.get("layout_blocks", []):
            if block.get("type") != "formula":
                continue
            if block.get("unrecognized") or block.get("formula_latex"):
                continue
            counters["candidates"] += 1
            if limit is not None and counters["candidates"] > limit:
                counters["candidates"] -= 1
                break
            image = crop_fn(page, block)
            if image is None:
                counters["no_image"] += 1
                continue
            try:
                latex = (recognize_fn(image) or "").strip()
            except Exception:
                latex = ""
            if latex:
                block["formula_latex"] = latex
                counters["recognized"] += 1
            else:
                # Keep image evidence; never fabricate a formula.
                block["unrecognized"] = True
                counters["failed"] += 1
    return counters


def make_backend(model_dir: Path):
    """Build a real LaTeXOCR recognizer from on-disk ONNX models."""
    try:
        from rapid_latex_ocr import LaTeXOCR
    except ImportError as exc:  # pragma: no cover - depends on optional package
        raise SystemExit(
            "rapid_latex_ocr is not installed. Install optional backend: "
            "pip install rapid-latex-ocr==0.0.9"
        ) from exc
    files = {
        "encoder_path": model_dir / "encoder.onnx",
        "decoder_path": model_dir / "decoder.onnx",
        "image_resizer_path": model_dir / "image_resizer.onnx",
        "tokenizer_json": model_dir / "tokenizer.json",
    }
    missing = [str(p) for p in files.values() if not p.is_file()]
    if missing:
        raise SystemExit("missing formula model files: " + ", ".join(missing))
    ocr = LaTeXOCR(**{k: str(v) for k, v in files.items()})

    def recognize(image) -> str:
        import numpy as np
        from PIL import Image

        if isinstance(image, Image.Image):
            # rapid_latex_ocr converts ndarray inputs with cv2 RGB->BGR and then feeds
            # the result to PIL as RGB, which swaps R/B in luma. Pre-swap here so the
            # model receives the intended RGB channels (matches the C++ recognizer).
            image = np.array(image.convert("RGB"))[:, :, ::-1].copy()
        pred, _ = ocr(image)
        return pred

    return recognize


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--odm", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--model-dir", default=str(DEFAULT_MODEL_DIR))
    parser.add_argument("--image-root", default="")
    parser.add_argument("--limit", type=int, default=None)
    args = parser.parse_args(argv)
    doc = json.loads(Path(args.odm).read_text(encoding="utf-8"))
    recognize = make_backend(Path(args.model_dir))
    image_root = Path(args.image_root) if args.image_root else None
    counters = apply_formulas(
        doc,
        lambda page, block: crop_block(page, block, image_root),
        recognize,
        limit=args.limit,
    )
    Path(args.out).write_text(json.dumps(doc, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps(counters, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
