#!/usr/bin/env python3
"""Evaluate an exported recognition ONNX (fp32 or quantized) on manifest splits.

Uses ONNX Runtime directly with the same preprocessing and CTC greedy decoding as
the training loop, so fp32 vs INT8 comparisons are apples to apples.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np
import torch

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.classroom_dataset import Charset, UnifiedLineDataset  # noqa: E402
from training.datasets.torch_dataset import LineDataset, collate  # noqa: E402
from training.train.ctc_trainer import build_index_to_char, edit_distance, greedy_decode  # noqa: E402


def evaluate_onnx(onnx_path: Path, data_root: Path, split: str, batch_size: int = 16,
                  unified_dir: str = "", charset_path: str = "",
                  max_width: int = 640) -> dict:
    import onnxruntime as ort
    session = ort.InferenceSession(str(onnx_path), providers=["CPUExecutionProvider"])
    input_name = session.get_inputs()[0].name
    if unified_dir:
        charset = Charset.load(charset_path)
        dataset = UnifiedLineDataset(Path(unified_dir) / f"{split}.jsonl", charset,
                                     max_width=max_width)
        index_to_char = charset.index_to_char
    else:
        dataset = LineDataset(data_root, split)
        index_to_char = build_index_to_char()
    total_chars = total_edits = exact = samples = 0
    started = time.perf_counter()
    for start in range(0, len(dataset), batch_size):
        batch = collate([dataset[i] for i in range(start, min(len(dataset), start + batch_size))])
        images, _, _, texts = batch
        logits = session.run(None, {input_name: images.numpy()})[0]
        preds = greedy_decode(torch.from_numpy(np.asarray(logits)), index_to_char)
        for pred, ref in zip(preds, texts):
            samples += 1
            ref_n, pred_n = ref.replace(" ", ""), pred.replace(" ", "")
            total_chars += len(ref_n)
            total_edits += edit_distance(ref_n, pred_n)
            if ref_n == pred_n:
                exact += 1
    elapsed = time.perf_counter() - started
    return {
        "split": split,
        "samples": samples,
        "cer": round(total_edits / total_chars, 4) if total_chars else None,
        "line_exact_match": round(exact / samples, 4) if samples else None,
        "seconds": round(elapsed, 2),
        "ms_per_line": round(elapsed * 1000 / samples, 2) if samples else None,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--onnx", nargs="+", required=True, help="one or more ONNX paths")
    parser.add_argument("--data-root", default="OCRProData/TrainingData/handwriting_v1")
    parser.add_argument("--splits", nargs="+", required=True)
    parser.add_argument("--out", default="")
    parser.add_argument("--unified-dir", default="")
    parser.add_argument("--charset", default="")
    args = parser.parse_args(argv)
    report = {"models": {}}
    for path in args.onnx:
        report["models"][path] = {
            split: evaluate_onnx(Path(path), Path(args.data_root), split,
                                 unified_dir=args.unified_dir, charset_path=args.charset)
            for split in args.splits
        }
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
