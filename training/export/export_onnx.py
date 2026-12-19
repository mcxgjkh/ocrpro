#!/usr/bin/env python3
"""Export a trained CTC checkpoint to ONNX compatible with the C++ recognition engine.

The exported graph matches the PP-OCR contract used by `OnnxRecognitionEngine`:
input `[N,3,48,W]` (dynamic width, values in [-1,1]) and output `[N,T,C]` where
`C = blank + characters + space`; the character table is embedded as the `character`
custom metadata so no external dictionary file is needed.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

import torch

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.synthetic_lines import CHARS, metadata_character  # noqa: E402
from training.datasets.torch_dataset import NUM_CLASSES  # noqa: E402
from training.models.ctc_crnn import CtcCrnn  # noqa: E402


def export(checkpoint: Path, out_path: Path, model_id: str, opset: int = 17) -> dict:
    state = torch.load(checkpoint, map_location="cpu")
    hidden = state.get("config", {}).get("hidden", 192)
    model = CtcCrnn(NUM_CLASSES, hidden=hidden)
    model.load_state_dict(state["model"])
    model.eval()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    dummy = torch.randn(1, 3, 48, 320)
    torch.onnx.export(
        model, dummy, str(out_path),
        input_names=["x"], output_names=["softmax"],
        dynamic_axes={"x": {0: "batch", 3: "width"}, "softmax": {0: "batch", 1: "time"}},
        opset_version=opset, do_constant_folding=True,
    )
    # Append PP-OCR style metadata so the C++ engine can build the alphabet.
    import onnx
    graph = onnx.load(str(out_path))
    meta = {entry.key: entry.value for entry in graph.metadata_props}
    meta["character"] = metadata_character()
    meta["model_id"] = model_id
    meta["trained_by"] = "OCRPro training/ (synthetic data; not real handwriting accuracy)"
    del graph.metadata_props[:]
    for key, value in meta.items():
        entry = graph.metadata_props.add()
        entry.key = key
        entry.value = value
    onnx.save(graph, str(out_path))
    digest = hashlib.sha256(out_path.read_bytes()).hexdigest()
    return {"path": str(out_path), "sha256": digest, "size_bytes": out_path.stat().st_size,
            "num_classes": NUM_CLASSES, "characters": len(CHARS), "opset": opset,
            "source_checkpoint": str(checkpoint), "model_id": model_id}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--model-id", default="ocrpro-ctc-crnn-synthetic")
    args = parser.parse_args(argv)
    info = export(Path(args.checkpoint), Path(args.out), args.model_id)
    print(json.dumps(info, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
