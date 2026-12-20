#!/usr/bin/env python3
"""Verify an exported recognition ONNX: Python vs ONNX Runtime vs the C++ engine.

Plan 5.7 requires checking model I/O, Python/C++ numerical agreement and that the
native engine can actually load and run the model before it may be registered.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import torch

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.classroom_dataset import Charset  # noqa: E402
from training.datasets.torch_dataset import NUM_CLASSES, load_image  # noqa: E402
from training.models import build_model  # noqa: E402
from training.train.ctc_trainer import build_index_to_char, greedy_decode  # noqa: E402


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--onnx", required=True)
    parser.add_argument("--images", nargs="+", required=True)
    parser.add_argument("--cli", default=str(ROOT / "build" / "ocrpro_cli"))
    args = parser.parse_args(argv)

    import onnxruntime as ort

    state = torch.load(args.checkpoint, map_location="cpu")
    saved = state.get("config", {})
    arch = state.get("arch") or saved.get("arch") or "crnn"
    num_classes = int(state.get("num_classes", NUM_CLASSES))
    charset_path = state.get("charset_path") or saved.get("charset_path") or ""
    if charset_path and Path(charset_path).is_file():
        index_to_char = Charset.load(charset_path).index_to_char
    else:
        index_to_char = build_index_to_char()
    model = build_model(arch, num_classes, hidden=saved.get("hidden", 192))
    model.load_state_dict(state["model"])
    model.eval()
    session = ort.InferenceSession(args.onnx, providers=["CPUExecutionProvider"])
    input_name = session.get_inputs()[0].name

    report = {"onnx": args.onnx, "samples": []}
    max_diff = 0.0
    for path in args.images:
        tensor = torch.from_numpy(load_image(Path(path)))[None]
        with torch.no_grad():
            torch_logits = model(tensor)
        ort_logits = session.run(None, {input_name: tensor.numpy()})[0]
        diff = float(np.abs(torch_logits.numpy() - ort_logits).max())
        max_diff = max(max_diff, diff)
        report["samples"].append({
            "image": path,
            "torch_text": greedy_decode(torch_logits, index_to_char)[0],
            "ort_text": greedy_decode(torch.from_numpy(ort_logits), index_to_char)[0],
            "max_abs_diff": round(diff, 6),
        })
    report["python_vs_ort_max_abs_diff"] = round(max_diff, 6)

    # Native C++ engine on the same images.
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "lines.json"
        proc = subprocess.run([args.cli, "rec-lines", str(out), "--rec", args.onnx, *args.images],
                              capture_output=True, text=True, env=dict(os.environ))
        if proc.returncode != 0 or not out.exists():
            report["cpp_engine"] = {"error": (proc.stderr or proc.stdout)[-400:]}
        else:
            doc = json.loads(out.read_text(encoding="utf-8"))
            cpp_texts = []
            for page, sample in zip(doc.get("pages", []), report["samples"]):
                nodes = page.get("ocr_results", [])
                text = nodes[0]["text"] if nodes else ""
                cpp_texts.append(text)
                sample["cpp_text"] = text
                sample["cpp_matches_python"] = text == sample["ort_text"]
            report["cpp_engine"] = {
                "backend": doc.get("engine_info", {}).get("backend", ""),
                "matches_python": all(s.get("cpp_matches_python") for s in report["samples"]),
            }
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
