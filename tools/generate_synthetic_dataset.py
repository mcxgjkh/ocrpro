#!/usr/bin/env python3
"""Generate deterministic synthetic note samples with verified references.

These samples are SYNTHETIC (rendered from known text). They are labelled
`verified_synthetic` so they can be used for pipeline regression and layout tests,
but they must never be reported as real student-handwriting accuracy.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
TESTDATA = ROOT / "testdata"

FONT_CJK_CANDIDATES = [
    ("/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc", 2),
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 2),
]
FONT_LATIN_CANDIDATES = [
    ("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf", 0),
    ("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", 0),
]


def load_font(candidates, size: int) -> ImageFont.FreeTypeFont:
    for path, index in candidates:
        if os.path.exists(path):
            return ImageFont.truetype(path, size, index=index)
    raise RuntimeError("no suitable font found; checked: " + ", ".join(p for p, _ in candidates))


SAMPLES = [
    {
        "id": "zh_notes_01",
        "scenario": "chinese",
        "kind": "cjk",
        "lines": [
            "一、牛顿运动定律",
            "物体在不受外力作用时保持静止或匀速直线运动。",
            "质量越大，加速度越小。",
        ],
    },
    {
        "id": "zh_notes_02",
        "scenario": "chinese",
        "kind": "cjk",
        "lines": [
            "课堂笔记",
            "函数在某点连续的定义。",
            "极限存在且等于函数值。",
        ],
    },
    {
        "id": "en_notes_01",
        "scenario": "english",
        "kind": "latin",
        "lines": [
            "Newton's Second Law",
            "Force equals mass times acceleration.",
            "F = m a is valid for constant mass systems.",
        ],
    },
    {
        "id": "en_notes_02",
        "scenario": "english",
        "kind": "latin",
        "lines": [
            "Lecture 3 - Kinematics",
            "Velocity is the rate of change of position.",
            "Acceleration is the rate of change of velocity.",
        ],
    },
    {
        "id": "mixed_notes_01",
        "scenario": "mixed",
        "kind": "mixed",
        "lines": [
            "今天学习 Newton's second law，",
            "其基本表达式为 F = ma。",
            "注意 unit 必须统一。",
        ],
    },
    {
        "id": "mixed_notes_02",
        "scenario": "mixed",
        "kind": "mixed",
        "lines": [
            "实验记录 Experiment log",
            "温度 temperature = 25 C",
            "记录 time 与 distance 的关系。",
        ],
    },
    {
        "id": "formula_notes_01",
        "scenario": "formula",
        "kind": "latin",
        "lines": ["F = ma", "E = mc^2", "v = s / t", "a = (v2 - v1) / t"],
    },
    {
        "id": "layout_two_column",
        "scenario": "complex_layout",
        "kind": "mixed",
        "two_column": {
            "left": ["一、左边栏", "Left column line one.", "Left column line two."],
            "right": ["二、右边栏", "Right column line one.", "Right column line two."],
        },
    },
]


def render_plain(sample: dict, seed: int) -> tuple[Image.Image, list[dict], list[str]]:
    rng = random.Random(seed)
    width, height = 900, 620
    image = Image.new("RGB", (width, height), (250, 249, 245))
    draw = ImageDraw.Draw(image)
    cjk_font = load_font(FONT_CJK_CANDIDATES, 34)
    latin_font = load_font(FONT_LATIN_CANDIDATES, 32)
    font = cjk_font if sample["kind"] in ("cjk", "mixed") else latin_font

    boxes = []
    y = 70
    for i, line in enumerate(sample["lines"]):
        x = 70 + rng.randint(-4, 6)
        draw.text((x, y), line, font=font, fill=(24, 24, 28))
        bbox = draw.textbbox((x, y), line, font=font)
        boxes.append({"x": bbox[0] - 4, "y": bbox[1] - 4, "w": bbox[2] - bbox[0] + 8,
                      "h": bbox[3] - bbox[1] + 8})
        y += 110 if i == 0 else 95
    # Faint scanner noise (deterministic).
    for _ in range(600):
        px, py = rng.randint(0, width - 1), rng.randint(0, height - 1)
        image.putpixel((px, py), (238, 236, 230))
    return image, boxes, list(sample["lines"])


def render_two_column(sample: dict, seed: int) -> tuple[Image.Image, list[dict], list[str]]:
    rng = random.Random(seed)
    width, height = 1000, 560
    image = Image.new("RGB", (width, height), (250, 249, 245))
    draw = ImageDraw.Draw(image)
    mixed_font = load_font(FONT_CJK_CANDIDATES, 30)
    boxes = []
    lines = []
    for col_index, (key, start_x) in enumerate((("left", 60), ("right", 560))):
        y = 70
        for line in sample["two_column"][key]:
            x = start_x + rng.randint(-3, 3)
            draw.text((x, y), line, font=mixed_font, fill=(22, 22, 26))
            bbox = draw.textbbox((x, y), line, font=mixed_font)
            boxes.append({"x": bbox[0] - 4, "y": bbox[1] - 4, "w": bbox[2] - bbox[0] + 8,
                          "h": bbox[3] - bbox[1] + 8})
            lines.append(line)
            y += 95
    return image, boxes, lines


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(TESTDATA))
    args = parser.parse_args()
    out_root = Path(args.out)
    manifest = {"dataset": "synthetic-baseline-v1", "source": "synthetic_generated",
                "note": "Rendered with system fonts; verified_synthetic references. "
                        "Not real handwriting.", "samples": []}

    for index, sample in enumerate(SAMPLES):
        seed = 1000 + index
        if "two_column" in sample:
            image, boxes, lines = render_two_column(sample, seed)
        else:
            image, boxes, lines = render_plain(sample, seed)

        scenario_dir = out_root / "original" / sample["scenario"]
        scenario_dir.mkdir(parents=True, exist_ok=True)
        image_path = scenario_dir / f"{sample['id']}.png"
        image.save(image_path)

        reference = {
            "id": sample["id"],
            "scenario": sample["scenario"],
            "image": str(image_path.relative_to(out_root)),
            "reference_status": "verified_synthetic",
            "source": "synthetic_generated",
            "reference_lines": lines,
            "reference_text": "\n".join(lines),
            "boxes": boxes,
        }
        ref_dir = out_root / "references"
        ref_dir.mkdir(parents=True, exist_ok=True)
        (ref_dir / f"{sample['id']}.json").write_text(
            json.dumps(reference, ensure_ascii=False, indent=2), encoding="utf-8"
        )
        digest = hashlib.sha256(image_path.read_bytes()).hexdigest()
        manifest["samples"].append({
            "id": sample["id"],
            "scenario": sample["scenario"],
            "image": str(image_path.relative_to(out_root)),
            "reference": f"references/{sample['id']}.json",
            "sha256": digest,
            "width": image.width,
            "height": image.height,
        })

    # A scanned-style PDF sample built from one rendered page.
    pdf_dir = out_root / "original" / "pdf"
    pdf_dir.mkdir(parents=True, exist_ok=True)
    pdf_image = Image.open(out_root / "original" / "mixed" / "mixed_notes_01.png").convert("RGB")
    pdf_image.save(pdf_dir / "scan_note.pdf", "PDF", resolution=150.0)
    manifest["pdf_samples"] = [{"id": "scan_note", "path": "original/pdf/scan_note.pdf",
                                "reference": "references/mixed_notes_01.json"}]

    (out_root / "manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    print(f"generated {len(manifest['samples'])} samples + 1 PDF into {out_root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
