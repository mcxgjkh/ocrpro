#!/usr/bin/env python3
"""Run the native CLI over the synthetic language eval sets and report CER per set.

References are `verified_synthetic` (labels known by construction). Results describe
handwriting-STYLE font rendering only and must never be reported as real handwriting
accuracy.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from evaluate_language import filter_script, levenshtein  # noqa: E402

LATIN_WORD_RE = re.compile(r"[A-Za-z0-9']+")


def normalize(text: str) -> str:
    return "".join(ch for ch in unicodedata.normalize("NFKC", text or "") if not ch.isspace())


def run_set_ort(rec: Path, set_dir: Path) -> dict:
    """Line-level evaluation with the Python ONNX Runtime (used when the C++ runtime
    cannot load a model, e.g. quantized graphs needing ConvInteger support)."""
    import numpy as np
    import onnxruntime as ort
    from PIL import Image

    sys.path.insert(0, str(ROOT))
    from training.train.ctc_trainer import build_index_to_char, greedy_decode  # noqa: E402

    ref = json.loads((set_dir / "reference.json").read_text(encoding="utf-8"))
    session = ort.InferenceSession(str(rec), providers=["CPUExecutionProvider"])
    input_name = session.get_inputs()[0].name
    index_to_char = build_index_to_char()
    totals = {lang: {"ref": 0, "edits": 0} for lang in ("zh", "en", "all")}
    exact = samples = 0
    word_edits = ref_words = 0
    import torch
    for sample in ref["samples"]:
        img = Image.open(set_dir.parent / sample["image"]).convert("RGB")
        arr = np.transpose(np.asarray(img, dtype=np.float32) / 127.5 - 1.0, (2, 0, 1))[None]
        logits = session.run(None, {input_name: arr})[0]
        hyp = greedy_decode(torch.from_numpy(np.asarray(logits)), index_to_char)[0]
        ref_text = sample["text"]
        samples += 1
        if normalize(hyp) == normalize(ref_text):
            exact += 1
        for lang, g in totals.items():
            r = filter_script(ref_text, lang)
            h = filter_script(hyp, lang)
            g["ref"] += len(r)
            g["edits"] += levenshtein(r, h)
        rw = LATIN_WORD_RE.findall(ref_text.lower())
        hw = LATIN_WORD_RE.findall(hyp.lower())
        ref_words += len(rw)
        word_edits += levenshtein(rw, hw)
    result = {"set": ref["set"], "reference_status": ref["reference_status"], "samples": samples,
              "line_exact_match": round(exact / samples, 4) if samples else None,
              "latin_wer": round(word_edits / ref_words, 4) if ref_words else None}
    for lang, g in totals.items():
        result[f"cer_{lang}"] = round(g["edits"] / g["ref"], 4) if g["ref"] else None
    return result


def run_set(cli: Path, det: Path | None, rec: Path, set_dir: Path, extra: list[str]) -> dict:
    ref = json.loads((set_dir / "reference.json").read_text(encoding="utf-8"))
    samples = ref["samples"]
    images = [str(set_dir.parent / s["image"]) for s in samples]
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "odm.json"
        if det is None:
            # Line-level mode: each image is one text line, so detector granularity
            # cannot distort the recognition metric.
            cmd = [str(cli), "rec-lines", str(out), "--rec", str(rec),
                   "--title", ref["set"], *extra, *images]
        else:
            cmd = [str(cli), "recognize", str(out), "--det", str(det), "--rec", str(rec),
                   "--title", ref["set"], *extra, *images]
        env = dict(os.environ)
        proc = subprocess.run(cmd, capture_output=True, text=True, env=env)
        if proc.returncode != 0 or not out.exists():
            return {"error": (proc.stderr or proc.stdout)[-500:]}
        doc = json.loads(out.read_text(encoding="utf-8"))
    totals = {lang: {"ref": 0, "edits": 0} for lang in ("zh", "en", "all")}
    ref_words = hyp_words = 0
    word_edits = 0
    exact = 0
    for page, sample in zip(doc.get("pages", []), samples):
        nodes = sorted(page.get("ocr_results", []),
                       key=lambda n: (n["bbox"]["y"] + n["bbox"]["h"] / 2, n["bbox"]["x"]))
        hyp = "".join((n.get("text") or "") for n in nodes)
        ref_text = sample["text"]
        if normalize(hyp) == normalize(ref_text):
            exact += 1
        for lang, g in totals.items():
            r = filter_script(ref_text, lang)
            h = filter_script(hyp, lang)
            g["ref"] += len(r)
            g["edits"] += levenshtein(r, h)
        rw = LATIN_WORD_RE.findall(ref_text.lower())
        hw = LATIN_WORD_RE.findall(hyp.lower())
        ref_words += len(rw)
        hyp_words += len(hw)
        word_edits += levenshtein(rw, hw)
    result = {
        "set": ref["set"],
        "reference_status": ref["reference_status"],
        "samples": len(samples),
        "line_exact_match": round(exact / len(samples), 4) if samples else None,
        "latin_wer": round(word_edits / ref_words, 4) if ref_words else None,
    }
    for lang, g in totals.items():
        result[f"cer_{lang}"] = round(g["edits"] / g["ref"], 4) if g["ref"] else None
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", default=str(ROOT / "build" / "ocrpro_cli"))
    parser.add_argument("--det", default="", help="detector model; omit for line-level recognition")
    parser.add_argument("--rec", required=True)
    parser.add_argument("--data", default=str(ROOT / "OCRProData" / "EvalData" / "language_v1"))
    parser.add_argument("--out", default="")
    parser.add_argument("--extra", nargs="*", default=[])
    parser.add_argument("--ort-python", action="store_true",
                        help="evaluate with the Python ONNX Runtime instead of the C++ CLI")
    args = parser.parse_args(argv)
    data = Path(args.data)
    report = {"note": "verified_synthetic references (rendered fonts); not real handwriting accuracy",
              "mode": "line-level recognition" if not args.det else "detect+recognize",
              "det": args.det, "rec": args.rec, "sets": {}}
    for set_dir in sorted(p for p in data.iterdir() if (p / "reference.json").exists()):
        if args.ort_python:
            report["sets"][set_dir.name] = run_set_ort(Path(args.rec), set_dir)
        else:
            report["sets"][set_dir.name] = run_set(
                Path(args.cli), Path(args.det) if args.det else None, Path(args.rec), set_dir,
                list(args.extra))
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
