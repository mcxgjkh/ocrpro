#!/usr/bin/env python3
"""Build per-language handwriting-style evaluation sets (synthetic, verified labels).

Each sample is a rendered text line whose label is known by construction, so the
references carry `reference_status = verified_synthetic`. These sets measure the
pipeline on handwriting-STYLE fonts and must never be reported as real handwriting
accuracy (plan 5.5 / 13.2). Output lives under the gitignored OCRProData directory.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.synthetic_lines import (FontSpec, render_line,  # noqa: E402
                                               unique_texts)

PRINT_FONT = "/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc"
NOTO_INDEX = 2

SETS = {
    # name -> (count, modes, handwriting fonts only?)
    "zh": (120, ("zh",), True),
    "en": (120, ("en",), True),
    "mixed": (120, ("mixed",), True),
    "print_control": (60, ("zh", "en", "mixed"), False),
}


def font_specs(fonts_root: Path) -> dict[str, FontSpec]:
    return {
        "print": FontSpec(PRINT_FONT, NOTO_INDEX, "NotoSerifCJK", False),
        "longcang": FontSpec(str(fonts_root / "Training" / "LongCang-Regular.ttf"), 0, "LongCang", True),
        "caveat": FontSpec(str(fonts_root / "Training" / "Caveat[wght].ttf"), 0, "Caveat", True),
        "patrick": FontSpec(str(fonts_root / "Training" / "PatrickHand-Regular.ttf"), 0, "PatrickHand", True),
    }


def pick_font(mode: str, handwriting: bool, rng: np.random.Generator, specs: dict[str, FontSpec]) -> FontSpec:
    if not handwriting:
        return specs["print"]
    if mode == "en":
        return specs["caveat"] if rng.random() < 0.5 else specs["patrick"]
    return specs["longcang"]


def detect_mode(text: str) -> str:
    has_cjk = any("\u4e00" <= ch <= "\u9fff" for ch in text)
    has_latin = any("a" <= ch.lower() <= "z" for ch in text)
    return "mixed" if has_cjk and has_latin else ("zh" if has_cjk else "en")


def build(out_dir: Path, fonts_root: Path, seed: int, scale: float) -> dict:
    specs = font_specs(fonts_root)
    for key in ("print", "longcang", "caveat", "patrick"):
        if not Path(specs[key].path).is_file():
            raise FileNotFoundError(f"font missing: {specs[key].path}")
    rng = np.random.default_rng(seed)
    seen: set[str] = set()
    summary = {"seed": seed, "sets": {}}
    for name, (count, modes, handwriting) in SETS.items():
        wanted = max(1, int(count * scale))
        texts = unique_texts(rng, wanted, modes, seen)
        img_dir = out_dir / name / "images"
        img_dir.mkdir(parents=True, exist_ok=True)
        lines = []
        for i, text in enumerate(texts):
            mode = detect_mode(text)
            font = pick_font(mode, handwriting, rng, specs)
            image = render_line(text, font, rng, augment=handwriting)
            rel = f"{name}/images/{name}_{i:04d}.png"
            path = out_dir / rel
            image.save(path)
            lines.append({"id": f"{name}_{i:04d}", "text": text, "image": rel, "font": font.label,
                          "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        ref = {
            "set": name,
            "reference_status": "verified_synthetic",
            "verified": True,
            "provenance": "synthetic rendering with open-licensed fonts; not real handwriting",
            "reference_lines": [entry["text"] for entry in lines],
            "samples": lines,
        }
        (out_dir / name / "reference.json").write_text(json.dumps(ref, ensure_ascii=False, indent=1),
                                                      encoding="utf-8")
        summary["sets"][name] = {"samples": len(lines), "handwriting_fonts": handwriting,
                                 "modes": list(modes)}
    (out_dir / "index.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding="utf-8")
    return summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(ROOT / "OCRProData" / "EvalData" / "language_v1"))
    parser.add_argument("--fonts-root", default=str(ROOT / "OCRProData" / "Fonts"))
    parser.add_argument("--seed", type=int, default=20261219)
    parser.add_argument("--scale", type=float, default=1.0, help="multiply sample counts (for quick runs)")
    args = parser.parse_args(argv)
    summary = build(Path(args.out), Path(args.fonts_root), args.seed, args.scale)
    print(json.dumps(summary, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
