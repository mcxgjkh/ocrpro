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
    args = parser.parse_args(argv)

    state = torch.load(args.checkpoint, map_location="cpu")
    saved_config = state.get("config", {})
    arch = state.get("arch") or saved_config.get("arch") or "crnn"
    model = build_model(arch, NUM_CLASSES, hidden=saved_config.get("hidden", 192))
    model.load_state_dict(state["model"])
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    model.to(device)
    index_to_char = build_index_to_char()
    report = {"checkpoint": args.checkpoint, "arch": arch, "splits": {}}
    for split in args.splits:
        loader = DataLoader(LineDataset(Path(args.data_root), split), batch_size=args.batch_size,
                            shuffle=False, collate_fn=collate)
        report["splits"][split] = evaluate(model, loader, device, index_to_char)
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
