#!/usr/bin/env python3
"""Run a real ONNX OCR model (RapidOCR PP-OCRv4) and emit a raw ODM JSON document.

This script uses the optional `rapidocr_onnxruntime` package (Apache-2.0, which bundles
PP-OCRv4 detection/recognition ONNX models). It never uploads anything and does not
commit model binaries. The raw ODM is intended to be passed through `ocrpro_cli layout`
to assign ids/blocks and calibrate confidence.

Install optional runtime:
    pip install rapidocr_onnxruntime==1.4.4
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

MODEL_ID = "rapidocr-ppocrv4-onnx"


def infer_kind(text: str) -> str:
    has_cjk = any("\u4e00" <= ch <= "\u9fff" for ch in text)
    has_latin = any(("a" <= ch.lower() <= "z") for ch in text)
    has_digit = any(ch.isdigit() for ch in text)
    if "=" in text and not has_cjk:
        return "formula"
    if has_cjk and (has_latin or has_digit):
        return "mixed"
    if has_cjk:
        return "zh"
    if has_latin:
        return "en"
    if has_digit:
        return "number"
    return "other"


def box_to_bbox(box) -> dict:
    xs = [float(p[0]) for p in box]
    ys = [float(p[1]) for p in box]
    return {"x": min(xs), "y": min(ys), "w": max(xs) - min(xs), "h": max(ys) - min(ys)}


def build_raw_odm(pages_results: list[list], title: str, source_name: str,
                  model_id: str = MODEL_ID) -> dict:
    """Build a minimal ODM v1.0.0 document from RapidOCR results per page."""
    pages = []
    for page_index, items in enumerate(pages_results):
        nodes = []
        for i, item in enumerate(items or []):
            box, text, score = item[0], item[1], float(item[2])
            bbox = box_to_bbox(box)
            quad = [{"x": float(p[0]), "y": float(p[1])} for p in box]
            nodes.append({
                "id": "",
                "original_text": text,
                "text": text,
                "confidence": max(0.0, min(1.0, score)),
                "calibrated_confidence": max(0.0, min(1.0, score)),
                "confidence_level": "high",
                "kind": infer_kind(text),
                "page_index": page_index,
                "bbox": bbox,
                "quad": quad,
                "block_id": "",
                "heading_level": 0,
                "list_level": -1,
                "ordered_list": False,
                "list_number": 0,
                "style": {"bold": False, "italic": False, "underline": False, "strikethrough": False},
                "original_highlighter": False,
                "human_edited": False,
                "confirmed": False,
                "needs_review": False,
                "model_id": model_id,
                "backend": "onnxruntime",
            })
        pages.append({
            "index": page_index,
            "original_image": "",
            "processed_image": "",
            "width": 0,
            "height": 0,
            "coordinate_map": {
                "original_to_processed": {"a": 1, "b": 0, "c": 0, "d": 1, "e": 0, "f": 0},
                "processed_to_original": {"a": 1, "b": 0, "c": 0, "d": 1, "e": 0, "f": 0},
                "original_width": 0, "original_height": 0,
                "processed_width": 0, "processed_height": 0,
            },
            "layout_blocks": [],
            "ocr_results": nodes,
        })
    return {
        "odm_version": "1.0.0",
        "metadata": {
            "title": title,
            "created_at": "",
            "updated_at": "",
            "app_version": "0.1.0",
            "source_type": "image",
            "source_name": source_name,
        },
        "pages": pages,
        "confidence_info": {"calibrated": False, "calibrator_id": ""},
        "edit_history": [],
        "export_settings": {
            "include_review_highlights": False,
            "preserve_layout": False,
            "formulas_as_objects": True,
            "pdf_font_path": "",
        },
    }


def collect_inputs(inputs: list[str]) -> list[Path]:
    paths: list[Path] = []
    for item in inputs:
        p = Path(item)
        if p.is_dir():
            paths.extend(sorted(p.glob("*.png")) + sorted(p.glob("*.jpg")) + sorted(p.glob("*.jpeg")))
        else:
            paths.append(p)
    return paths


def run_ocr(inputs: list[str], out_path: str, title: str = "", model_id: str = MODEL_ID) -> dict:
    try:
        from rapidocr_onnxruntime import RapidOCR
    except ImportError as exc:  # pragma: no cover - optional dependency
        raise RuntimeError(
            "rapidocr_onnxruntime is not installed. Install with: "
            "pip install rapidocr_onnxruntime==1.4.4"
        ) from exc
    engine = RapidOCR()
    paths = collect_inputs(inputs)
    if not paths:
        raise RuntimeError("no input images found")
    pages_results = []
    timings = []
    for p in paths:
        t0 = time.time()
        res, _elapse = engine(str(p))
        timings.append(round(time.time() - t0, 3))
        pages_results.append(res or [])
    doc = build_raw_odm(pages_results, title or paths[0].stem, paths[0].name, model_id)
    Path(out_path).parent.mkdir(parents=True, exist_ok=True)
    Path(out_path).write_text(json.dumps(doc, ensure_ascii=False, indent=2), encoding="utf-8")
    total_nodes = sum(len(p["ocr_results"]) for p in doc["pages"])
    return {"pages": len(paths), "nodes": total_nodes, "seconds_per_page": timings,
            "out": out_path}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("inputs", nargs="+")
    parser.add_argument("--out", required=True)
    parser.add_argument("--title", default="")
    parser.add_argument("--model-id", default=MODEL_ID)
    args = parser.parse_args(argv)
    try:
        summary = run_ocr(args.inputs, args.out, args.title, args.model_id)
    except Exception as exc:
        print(f"OCR failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
