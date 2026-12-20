#!/usr/bin/env python3
"""Convert the Teklia/IAM-line parquet release to the unified stage-5 format.

Source: Teklia/IAM-line (Hugging Face), which republishes the IAM Handwriting
Database line-level images with the official writer-independent train/validation/
test splits. Access channel: hf-mirror.com mirror because fki.tic.heia-fr.ch is
unreachable from this network (user-provided channel; recorded in the license
registry). The parquet rows contain only {text, image(JPEG bytes)} - writer ids
are not included, so isolation relies on Teklia preserving the official IAM
writer-independent splits (recorded explicitly; no writer_id column available).

IAM underlying license: non-commercial research (University of Bern / FKI).
Therefore weights trained on IAM stay local (weights_not_cleared); images are
never committed.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import sys
from datetime import datetime, timezone
from pathlib import Path

import pyarrow.parquet as pq
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.datasets import schema  # noqa: E402

CONVERTER_ID = "tools/convert_iam.py@stage5"
DATASET_ID = "iam-line-teklia"
DATASET_VERSION = "1.0"
LICENSE_ID = "IAM-ACADEMIC-VIA-TEKLIA"


def script_of(text: str) -> tuple[str, str]:
    has_cjk = any("\u3400" <= ch <= "\u9fff" for ch in text)
    if has_cjk:
        return "mixed", "han_latin"
    return "en", "latin"


def convert_split(parquet_path: Path, out_dir: Path, split: str) -> dict:
    table = pq.read_table(parquet_path)
    rows = table.to_pylist()
    report = {
        "split": split, "rows": len(rows), "converted": 0, "skipped_empty_text": 0,
        "image_bytes": 0, "distinct_chars": 0, "parse_errors": 0,
        "converted_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "converter": CONVERTER_ID, "manifest": str(out_dir / split / "manifest.jsonl"),
        "writer_id_policy": "not available in parquet; official IAM writer-independent split preserved by publisher",
    }
    chars: dict[str, int] = {}
    split_dir = out_dir / split
    manifest_path = split_dir / "manifest.jsonl"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    with manifest_path.open("w", encoding="utf-8") as out:
        for index, row in enumerate(rows):
            text = str(row.get("text", "")).strip()
            image_payload = (row.get("image") or {}).get("bytes")
            if not text:
                report["skipped_empty_text"] += 1
                continue
            if not image_payload:
                report["parse_errors"] += 1
                continue
            try:
                img = Image.open(io.BytesIO(image_payload)).convert("L")
            except Exception:
                report["parse_errors"] += 1
                continue
            rel = Path("lines") / f"{split}_{index:05d}.png"
            target = split_dir / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            buffer = io.BytesIO()
            img.save(buffer, format="PNG")
            payload = buffer.getvalue()
            target.write_bytes(payload)
            sha = hashlib.sha256(payload).hexdigest()
            language, script = script_of(text)
            sample = schema.make_sample(
                sample_id=f"{DATASET_ID}:{split}:{index}",
                dataset_id=DATASET_ID, dataset_version=DATASET_VERSION,
                writer_id=f"iam_split_{split}", page_id=f"{split}_{index}",
                image_path=rel.as_posix(), text=text, bounding_box=None,
                character_labels=list(text), language=language, script_type=script,
                document_type="english_handwritten_line", sample_type="text_line",
                license_id=LICENSE_ID, split=split,
                source_reference=f"Teklia/IAM-line data/{split}.parquet#{index}",
                image_sha256=sha, converter=CONVERTER_ID,
            )
            sample["image_width"] = img.width
            sample["image_height"] = img.height
            out.write(json.dumps(sample, ensure_ascii=False) + "\n")
            report["converted"] += 1
            report["image_bytes"] += len(payload)
            for ch in text:
                if not ch.isspace():
                    chars[ch] = chars.get(ch, 0) + 1
    report["distinct_chars"] = len(chars)
    (out_dir / f"conversion_report_{split}.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Convert Teklia/IAM-line parquet to unified JSONL")
    parser.add_argument("--download-dir", default=str(ROOT / "datasets/download/iam-line"))
    parser.add_argument("--out-dir", default=str(ROOT / "datasets/converted/iam-line-teklia/1.0"))
    args = parser.parse_args()
    for split in ("train", "validation", "test"):
        source = Path(args.download_dir) / f"{split}.parquet"
        if not source.is_file():
            print(f"SKIP {split}: {source} missing")
            continue
        report = convert_split(source, Path(args.out_dir), split)
        print(json.dumps({k: report[k] for k in ("split", "rows", "converted", "skipped_empty_text",
                                                 "image_bytes", "distinct_chars", "parse_errors")},
                         ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
