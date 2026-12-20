#!/usr/bin/env python3
"""Evaluate a trained checkpoint on one or more manifest splits (CER / exact match)."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import torch
from torch.utils.data import DataLoader

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.classroom_dataset import (Charset, UnifiedLineDataset,  # noqa: E402
                                                 resolve_manifest)
from training.datasets.torch_dataset import NUM_CLASSES, LineDataset, collate  # noqa: E402
from training.models import build_model  # noqa: E402
from training.train.ctc_trainer import build_index_to_char, evaluate  # noqa: E402


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--data-root", default="OCRProData/TrainingData/handwriting_v1")
    parser.add_argument("--splits", nargs="+", required=True)
    parser.add_argument("--batch-size", type=int, default=16)
    parser.add_argument("--out", default="")
    parser.add_argument("--unified-dir", default="", help="override unified manifest dir")
    parser.add_argument("--charset", default="", help="override charset JSON")
    parser.add_argument("--predictions-out", default="", help="write per-sample predictions JSONL")
    args = parser.parse_args(argv)

    state = torch.load(args.checkpoint, map_location="cpu")
    saved_config = state.get("config", {})
    arch = state.get("arch") or saved_config.get("arch") or "crnn"
    num_classes = int(state.get("num_classes", NUM_CLASSES))
    unified_dir = args.unified_dir or saved_config.get("unified_manifest", "")
    charset_path = args.charset or saved_config.get("charset_path", "")
    charset = None
    if unified_dir:
        charset = Charset.load(charset_path)
        index_to_char = charset.index_to_char
    else:
        index_to_char = build_index_to_char()
    model = build_model(arch, num_classes, hidden=saved_config.get("hidden", 192))
    model.load_state_dict(state["model"])
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    model.to(device)
    pred_writer = (lambda split: open(Path(args.predictions_out).parent / f"{Path(args.predictions_out).stem}_{split}.jsonl", "w", encoding="utf-8")) if args.predictions_out else (lambda split: None)
    report = {"checkpoint": args.checkpoint, "arch": arch, "num_classes": num_classes,
              "charset_version": charset.version if charset else "synthetic_v1", "splits": {}}
    for split in args.splits:
        if charset is not None:
            dataset = UnifiedLineDataset(resolve_manifest(unified_dir, split), charset,
                                         max_width=int(saved_config.get("line_max_width", 640)))
        else:
            dataset = LineDataset(Path(args.data_root), split)
        loader = DataLoader(dataset, batch_size=args.batch_size,
                            shuffle=False, collate_fn=collate)
        report["splits"][split] = evaluate(model, loader, device, index_to_char,
                                           predictions_out=pred_writer(split))
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
