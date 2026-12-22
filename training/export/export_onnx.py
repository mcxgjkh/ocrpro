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

from training.datasets.classroom_dataset import Charset  # noqa: E402
from training.datasets.synthetic_lines import CHARS, metadata_character  # noqa: E402
from training.datasets.torch_dataset import NUM_CLASSES  # noqa: E402
from training.models import build_model  # noqa: E402


def export(checkpoint: Path, out_path: Path, model_id: str, opset: int = 17) -> dict:
    state = torch.load(checkpoint, map_location="cpu")
    saved = state.get("config", {})
    hidden = saved.get("hidden", 192)
    arch = state.get("arch") or saved.get("arch") or "crnn"
    num_classes = int(state.get("num_classes", NUM_CLASSES))
    charset_path = state.get("charset_path") or saved.get("charset_path") or ""
    charset_version = state.get("charset_version") or saved.get("charset_version") or "synthetic_v1"
    if charset_path and Path(charset_path).is_file():
        chars = Charset.load(charset_path)
        if chars.num_classes != num_classes:
            raise ValueError(f"charset num_classes {chars.num_classes} != checkpoint {num_classes}")
        character_metadata = "\n".join(list(chars.characters))
    else:
        if num_classes != NUM_CLASSES:
            raise ValueError("checkpoint uses a non-synthetic class count but charset_path is missing")
        charlist = CHARS
        character_metadata = metadata_character()
    model = build_model(arch, num_classes, hidden=hidden)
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
    meta["character"] = character_metadata
    meta["model_id"] = model_id
    meta["arch"] = arch
    meta["num_classes"] = str(num_classes)
    meta["charset_version"] = str(charset_version)
    meta["trained_by"] = "OCRPro training/ (stage 4; see docs/models/MODEL_CARD.md / docs/models/TRAINING_EXPERIMENTS.md)"
    del graph.metadata_props[:]
    for key, value in meta.items():
        entry = graph.metadata_props.add()
        entry.key = key
        entry.value = value
    onnx.save(graph, str(out_path))
    digest = hashlib.sha256(out_path.read_bytes()).hexdigest()
    return {"path": str(out_path), "sha256": digest, "size_bytes": out_path.stat().st_size,
            "arch": arch, "num_classes": num_classes, "charset_version": str(charset_version),
            "characters": num_classes - 2, "opset": opset,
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
