#!/usr/bin/env python3
"""CLI entry point for CTC recognition pretraining / finetuning experiments."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.train.ctc_trainer import TrainConfig, run_training  # noqa: E402


def load_config(path: str) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", default="", help="JSON config file")
    parser.add_argument("--experiment", default="")
    parser.add_argument("--arch", default="", choices=["crnn", "svtr", "svtr_lite", "transformer_ctc"])
    parser.add_argument("--resume-checkpoint", default="")
    parser.add_argument("--unified-manifest", default="", help="dir with train/val/test.jsonl")
    parser.add_argument("--mix-unified-manifests", nargs="*", default=[],
                        help="extra unified dirs mixed with equal share (dir or dir:weight)")
    parser.add_argument("--charset", default="", help="character set JSON for unified manifests")
    parser.add_argument("--line-max-width", type=int, default=0)
    parser.add_argument("--samples-per-epoch", type=int, default=0)
    parser.add_argument("--augment-train", action="store_true")
    parser.add_argument("--train-split", default="")
    parser.add_argument("--val-splits", nargs="*", default=None)
    parser.add_argument("--mix-splits", nargs="*", default=None,
                        help="extra training splits mixed with equal share per epoch")
    parser.add_argument("--epochs", type=int, default=0)
    parser.add_argument("--batch-size", type=int, default=0)
    parser.add_argument("--lr", type=float, default=0.0)
    parser.add_argument("--init-checkpoint", default="")
    parser.add_argument("--freeze-backbone", action="store_true")
    parser.add_argument("--num-threads", type=int, default=0)
    parser.add_argument("--out-dir", default="")
    args = parser.parse_args(argv)

    values = load_config(args.config) if args.config else {}
    for key, value in (("experiment", args.experiment), ("arch", args.arch),
                       ("train_split", args.train_split),
                       ("init_checkpoint", args.init_checkpoint),
                       ("resume_checkpoint", args.resume_checkpoint),
                       ("unified_manifest", args.unified_manifest),
                       ("mixed_unified_manifests", args.mix_unified_manifests or None),
                       ("charset_path", args.charset),
                       ("out_dir", args.out_dir)):
        if value:
            values[key] = value
    if args.val_splits:
        values["val_splits"] = args.val_splits
    if args.mix_splits:
        values["mixed_train_splits"] = args.mix_splits
    if args.epochs:
        values["epochs"] = args.epochs
    if args.batch_size:
        values["batch_size"] = args.batch_size
    if args.lr:
        values["lr"] = args.lr
    if args.freeze_backbone:
        values["freeze_backbone"] = True
    if args.num_threads:
        values["num_threads"] = args.num_threads
    if args.line_max_width:
        values["line_max_width"] = args.line_max_width
    if args.samples_per_epoch:
        values["samples_per_epoch"] = args.samples_per_epoch
    if args.augment_train:
        values["augment_train"] = True

    config = TrainConfig(**values)
    summary = run_training(config)
    print(json.dumps({k: summary[k] for k in
                      ("experiment", "arch", "device", "parameters", "trainable_parameters",
                       "epochs_run", "best", "elapsed_s")}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
