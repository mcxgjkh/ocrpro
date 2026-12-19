#!/usr/bin/env python3
"""Build the deterministic synthetic line dataset used by the CRNN experiment.

Outputs images + manifest under a gitignored data directory (default
`OCRProData/TrainingData/handwriting_v1`) and optionally copies the manifest into
`training/datasets/manifests/` for reproducibility. All labels are synthetic
(rendered from known text); see synthetic_lines.py for licensing/font provenance.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.synthetic_lines import (FontSpec, metadata_character,  # noqa: E402
                                               num_classes, render_line, unique_texts)

DEFAULT_FONTS_ROOT = ROOT / "OCRProData" / "Fonts"
PRINT_FONT = "/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc"
NOTO_INDEX = 2  # Simplified Chinese face inside the TTC

SPLIT_SPECS = [
    # name, count, domain, modes, augment, writer_group
    ("pretrain_train", 3000, "print", ("zh", "en", "mixed"), False, "print"),
    ("finetune_train", 3000, "handwriting", ("zh", "en", "mixed"), True, "train_writers"),
    ("val_print", 200, "print", ("zh", "en", "mixed"), False, "print"),
    ("val_hand_seen", 200, "handwriting", ("zh", "en", "mixed"), True, "train_writers"),
    # Held-out writers: never used for training, so this measures writer generalization.
    ("val_hand_unseen", 240, "handwriting", ("zh", "en", "mixed"), True, "heldout_writers"),
]


def font_specs(fonts_root: Path) -> dict[str, FontSpec]:
    training = fonts_root / "Training"
    return {
        "print": FontSpec(PRINT_FONT, NOTO_INDEX, "NotoSerifCJK", False),
        # training writers
        "longcang": FontSpec(str(training / "LongCang-Regular.ttf"), 0, "LongCang", True),
        "caveat": FontSpec(str(training / "Caveat[wght].ttf"), 0, "Caveat", True),
        "patrick": FontSpec(str(training / "PatrickHand-Regular.ttf"), 0, "PatrickHand", True),
        # held-out writers (evaluation only)
        "mashanzheng": FontSpec(str(training / "MaShanZheng-Regular.ttf"), 0, "MaShanZheng", True),
        "zhimangxing": FontSpec(str(training / "ZhiMangXing-Regular.ttf"), 0, "ZhiMangXing", True),
        "kalam": FontSpec(str(training / "Kalam-Regular.ttf"), 0, "Kalam", True),
    }


def pick_font(mode: str, domain: str, rng: np.random.Generator, specs: dict[str, FontSpec],
              writer_group: str = "train_writers") -> FontSpec:
    if domain == "print":
        return specs["print"]
    if writer_group == "heldout_writers":
        if mode == "en":
            return specs["kalam"]
        return specs["mashanzheng"] if rng.random() < 0.5 else specs["zhimangxing"]
    if mode == "en":
        return specs["caveat"] if rng.random() < 0.5 else specs["patrick"]
    return specs["longcang"]


def detect_mode(text: str) -> str:
    has_cjk = any("\u4e00" <= ch <= "\u9fff" for ch in text)
    has_latin = any(("a" <= ch.lower() <= "z") for ch in text)
    return "mixed" if has_cjk and has_latin else ("zh" if has_cjk else "en")


def build(out_dir: Path, manifest_copy: Path | None, fonts_root: Path, seed: int,
          scale: float = 1.0) -> dict:
    out_dir.mkdir(parents=True, exist_ok=True)
    specs = font_specs(fonts_root)
    for required in ("print", "longcang", "caveat", "patrick", "mashanzheng", "zhimangxing", "kalam"):
        if not Path(specs[required].path).is_file():
            raise FileNotFoundError(f"font missing: {specs[required].path}")
    rng = np.random.default_rng(seed)
    seen: set[str] = set()
    entries = []
    started = time.perf_counter()
    for split, count, domain, modes, augment, writer_group in SPLIT_SPECS:
        count = max(8, int(count * scale))
        # Keep drawing mode tags and text unique across all splits.
        split_rng = np.random.default_rng(seed + abs(hash(split)) % 100003)
        texts = unique_texts(split_rng, count, modes, seen)
        img_dir = out_dir / "images" / split
        img_dir.mkdir(parents=True, exist_ok=True)
        for i, text in enumerate(texts):
            mode = detect_mode(text)
            font = pick_font(mode, domain, split_rng, specs, writer_group)
            image = render_line(text, font, split_rng, augment=augment)
            rel = f"images/{split}/{split}_{i:04d}.png"
            path = out_dir / rel
            image.save(path, optimize=False)
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            entries.append({
                "id": f"{split}_{i:04d}",
                "split": split,
                "domain": domain,
                "mode": mode,
                "font": font.label,
                "writer_group": writer_group,
                "text": text,
                "image": rel,
                "width": image.width,
                "height": image.height,
                "sha256": digest,
            })
    manifest = {
        "dataset": "synthetic_handwriting_v1",
        "source": "synthetic_generated",
        "note": "Rendered with NotoSerifCJK (print) and LongCang/Caveat/PatrickHand (handwriting-style, OFL-1.1). Synthetic data only; never report as real handwriting accuracy.",
        "seed": seed,
        "alphabet_size": num_classes(),
        "character_metadata": metadata_character(),
        "images": len(entries),
        "splits": {split: sum(1 for e in entries if e["split"] == split) for split, *_ in SPLIT_SPECS},
        "writer_groups": {
            "train_writers": ["LongCang", "Caveat", "PatrickHand"],
            "heldout_writers": ["MaShanZheng", "ZhiMangXing", "Kalam"],
            "print": ["NotoSerifCJK"],
        },
        "leakage_policy": ("Texts are unique across splits; held-out writer fonts never appear in "
                           "training splits, so val_hand_unseen measures writer generalization."),
        "elapsed_s": round(time.perf_counter() - started, 2),
        "samples": entries,
    }
    manifest_path = out_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding="utf-8")
    if manifest_copy is not None:
        manifest_copy.parent.mkdir(parents=True, exist_ok=True)
        manifest_copy.write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding="utf-8")
    return manifest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(ROOT / "OCRProData" / "TrainingData" / "handwriting_v1"))
    parser.add_argument("--manifest-copy", default="")
    parser.add_argument("--fonts-root", default=str(DEFAULT_FONTS_ROOT))
    parser.add_argument("--seed", type=int, default=20261219)
    parser.add_argument("--scale", type=float, default=1.0,
                        help="multiply split sizes (CI smoke runs use a small scale)")
    args = parser.parse_args(argv)
    manifest = build(Path(args.out), Path(args.manifest_copy) if args.manifest_copy else None,
                     Path(args.fonts_root), args.seed, args.scale)
    print(json.dumps({"images": manifest["images"], "splits": manifest["splits"],
                      "alphabet_size": manifest["alphabet_size"], "elapsed_s": manifest["elapsed_s"]},
                     ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
