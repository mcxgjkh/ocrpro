#!/usr/bin/env python3
"""Convert CASIA-HWDB raw files to the unified stage-4 sample format.

  dgrl: CASIA-HWDB2.x pages (*.dgrl) -> line crops (PNG) + unified JSONL manifest
  gnt : CASIA-HWDB1.x isolated characters (*.gnt) -> character crops + JSONL

Raw data stays under datasets/raw/ (gitignored); converted crops and manifests
stay under datasets/converted/ (gitignored). Lines/characters with garbage labels
(0xFF) or empty text are excluded from the training manifest but counted explicitly
in the conversion report (never silently dropped).
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import re
import sys
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.datasets import dgrl, gnt, schema  # noqa: E402

CONVERTER_ID = "tools/convert_casia.py@stage4"


def now_iso() -> str:
    return datetime.now(timezone.utc).replace(microsecond=0).isoformat()


def script_of(text: str) -> tuple[str, str]:
    has_cjk = any("\u3400" <= ch <= "\u9fff" for ch in text)
    has_latin = any(ch.isascii() and ch.isalpha() for ch in text)
    if has_cjk and has_latin:
        return "mixed", "han_latin"
    if has_cjk:
        return "zh", "han"
    if has_latin:
        return "en", "latin"
    return "symbols", "symbols"


def writer_from_dgrl(stem: str) -> str:
    match = re.match(r"^(\d+)", stem)
    return match.group(1) if match else stem.split("-")[0]


def _save_png_gray(bitmap: bytes, width: int, height: int, path: Path) -> tuple[int, str]:
    img = Image.frombytes("L", (width, height), bitmap)
    buffer = io.BytesIO()
    img.save(buffer, format="PNG")
    payload = buffer.getvalue()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(payload)
    return len(payload), hashlib.sha256(payload).hexdigest()


def convert_dgrl_split(raw_split_dir: Path, out_dir: Path, dataset_id: str, dataset_version: str,
                       license_id: str, split: str, max_pages: int | None = None,
                       limit_lines: int | None = None) -> dict:
    files = sorted(raw_split_dir.glob("*.dgrl"))
    if max_pages is not None:
        files = files[:max_pages]
    report = {
        "split": split, "pages": 0, "lines_total": 0, "lines_converted": 0,
        "excluded_garbage_lines": 0, "excluded_empty_lines": 0,
        "characters_converted": 0, "image_bytes": 0, "distinct_chars": 0,
        "parse_errors": 0, "manifest": str(out_dir / "manifest.jsonl"),
        "converted_at": now_iso(), "converter": CONVERTER_ID,
    }
    chars: Counter[str] = Counter()
    manifest_path = out_dir / "manifest.jsonl"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    page_records = []
    with manifest_path.open("w", encoding="utf-8") as out:
        for file_path in files:
            try:
                page = dgrl.read_dgrl(file_path)
            except Exception as exc:  # corrupted file: counted, not hidden
                report["parse_errors"] += 1
                print(f"PARSE ERROR {file_path.name}: {exc}", file=sys.stderr)
                continue
            report["pages"] += 1
            page_stem = file_path.stem
            writer = writer_from_dgrl(page_stem)
            page_records.append({
                "page_id": page_stem, "writer_id": writer, "split": split,
                "width": page.width, "height": page.height, "lines": len(page.lines),
                "source": file_path.name,
            })
            for line in page.lines:
                report["lines_total"] += 1
                if line.has_garbage:
                    report["excluded_garbage_lines"] += 1
                    continue
                text = line.text.strip()
                if not text:
                    report["excluded_empty_lines"] += 1
                    continue
                if limit_lines is not None and report["lines_converted"] >= limit_lines:
                    continue
                rel_image = Path("lines") / split / writer / f"{page_stem}_L{line.index:03d}.png"
                size, sha = _save_png_gray(line.bitmap, line.width, line.height, out_dir / rel_image)
                language, script = script_of(text)
                sample = schema.make_sample(
                    sample_id=f"{dataset_id}:{split}:{page_stem}:L{line.index}",
                    dataset_id=dataset_id, dataset_version=dataset_version,
                    writer_id=writer, page_id=page_stem, image_path=rel_image.as_posix(),
                    text=text, bounding_box=line.bbox, character_labels=line.labels,
                    language=language, script_type=script,
                    document_type="handwritten_text_page", sample_type="text_line",
                    license_id=license_id, split=split,
                    source_reference=f"{split}/{file_path.name}#L{line.index}",
                    image_sha256=sha, converter=CONVERTER_ID,
                )
                out.write(json.dumps(sample, ensure_ascii=False) + "\n")
                report["lines_converted"] += 1
                report["characters_converted"] += len(text)
                report["image_bytes"] += size
                chars.update(text)
    report["distinct_chars"] = len(chars)
    report["top_char_frequency"] = chars.most_common(20)
    (out_dir / "pages.jsonl").write_text(
        "".join(json.dumps(r, ensure_ascii=False) + "\n" for r in page_records), encoding="utf-8")
    report_path = out_dir / f"conversion_report_{split}.json"
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    return report


def convert_gnt_split(raw_split_dir: Path, out_dir: Path, dataset_id: str, dataset_version: str,
                      license_id: str, split: str, max_per_writer: int | None = None,
                      limit: int | None = None, lazy: bool = False) -> dict:
    files = sorted(raw_split_dir.glob("*.gnt"))
    report = {
        "split": split, "writers_seen": 0, "records_total": 0, "records_converted": 0,
        "excluded_garbage": 0, "excluded_empty": 0, "characters_converted": 0,
        "image_bytes": 0, "distinct_chars": 0, "parse_errors": 0,
        "mode": "lazy_gnt_reference" if lazy else "png_export",
        "manifest": str(out_dir / "manifest.jsonl"), "converted_at": now_iso(),
        "converter": CONVERTER_ID,
    }
    chars: Counter[str] = Counter()
    manifest_path = out_dir / "manifest.jsonl"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    with manifest_path.open("w", encoding="utf-8") as out:
        for file_path in files:
            if limit is not None and report["records_converted"] >= limit:
                break
            report["writers_seen"] += 1
            writer = file_path.stem
            converted_here = 0
            try:
                for sample_rec in gnt.open_gnt(file_path):
                    report["records_total"] += 1
                    label = sample_rec.label
                    if not label:
                        report["excluded_garbage"] += 1
                        continue
                    if max_per_writer is not None and converted_here >= max_per_writer:
                        continue
                    if limit is not None and report["records_converted"] >= limit:
                        break
                    language, script = script_of(label)
                    if lazy:
                        # Keep the raw GNT as the storage format: manifest points at the
                        # record offset; images are decoded on demand by the dataset
                        # loader (no PNG duplication of ~1M character bitmaps).
                        sha = hashlib.sha256(sample_rec.bitmap).hexdigest()
                        sample = schema.make_sample(
                            sample_id=f"{dataset_id}:{split}:{file_path.stem}:{sample_rec.record_index}",
                            dataset_id=dataset_id, dataset_version=dataset_version,
                            writer_id=writer, page_id=file_path.stem,
                            image_path=str(file_path.resolve()), text=label, bounding_box=None,
                            character_labels=[label], language=language, script_type=script,
                            document_type="isolated_character_sheet",
                            sample_type="isolated_character", license_id=license_id, split=split,
                            source_reference=f"{split}/{file_path.name}#{sample_rec.record_index}",
                            image_sha256=sha, converter=CONVERTER_ID,
                        )
                        sample["image_offset"] = sample_rec.offset
                        sample["image_size"] = sample_rec.size
                        sample["image_format"] = "gnt"
                        sample["image_width"] = sample_rec.width
                        sample["image_height"] = sample_rec.height
                    else:
                        rel_image = Path("chars") / split / writer / f"{file_path.stem}_{sample_rec.record_index:05d}.png"
                        size, sha = _save_png_gray(sample_rec.bitmap, sample_rec.width, sample_rec.height,
                                                   out_dir / rel_image)
                        sample = schema.make_sample(
                            sample_id=f"{dataset_id}:{split}:{file_path.stem}:{sample_rec.record_index}",
                            dataset_id=dataset_id, dataset_version=dataset_version,
                            writer_id=writer, page_id=file_path.stem,
                            image_path=rel_image.as_posix(), text=label, bounding_box=None,
                            character_labels=[label], language=language, script_type=script,
                            document_type="isolated_character_sheet",
                            sample_type="isolated_character", license_id=license_id, split=split,
                            source_reference=f"{split}/{file_path.name}#{sample_rec.record_index}",
                            image_sha256=sha, converter=CONVERTER_ID,
                        )
                    out.write(json.dumps(sample, ensure_ascii=False) + "\n")
                    report["records_converted"] += 1
                    report["characters_converted"] += 1
                    report["image_bytes"] += sample_rec.size if lazy else size
                    chars.update(label)
                    converted_here += 1
            except gnt.GntFormatError as exc:
                report["parse_errors"] += 1
                print(f"PARSE ERROR {file_path.name}: {exc}", file=sys.stderr)
    report["distinct_chars"] = len(chars)
    report["top_char_frequency"] = chars.most_common(20)
    report_path = out_dir / f"conversion_report_{split}.json"
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Convert CASIA-HWDB raw data to unified stage-4 format")
    sub = parser.add_subparsers(dest="format", required=True)
    for name in ("dgrl", "gnt"):
        p = sub.add_parser(name)
        p.add_argument("--dataset", required=True)
        p.add_argument("--version", required=True)
        p.add_argument("--raw-dir", required=True)
        p.add_argument("--out-dir", required=True)
        p.add_argument("--license-id", default="CASIA-HWDB-ACADEMIC")
        p.add_argument("--splits", nargs="+", default=["train", "test"])
        p.add_argument("--max-pages", type=int, default=0)
        p.add_argument("--limit-lines", type=int, default=0)
        p.add_argument("--max-per-writer", type=int, default=0)
        p.add_argument("--limit", type=int, default=0)
        p.add_argument("--lazy", action="store_true", help="reference raw GNT records instead of exporting PNGs")
    args = parser.parse_args(argv)
    raw_dir = Path(args.raw_dir)
    out_root = Path(args.out_dir)
    for split in args.splits:
        split_dir = raw_dir / split
        if not split_dir.is_dir():
            print(f"SKIP split '{split}': {split_dir} not found")
            continue
        out_dir = out_root / split
        if args.format == "dgrl":
            report = convert_dgrl_split(
                split_dir, out_dir, args.dataset, args.version, args.license_id, split,
                max_pages=args.max_pages or None, limit_lines=args.limit_lines or None)
        else:
            report = convert_gnt_split(
                split_dir, out_dir, args.dataset, args.version, args.license_id, split,
                max_per_writer=args.max_per_writer or None, limit=args.limit or None,
                lazy=args.lazy)
        print(json.dumps({k: report[k] for k in (
            "split", "pages", "writers_seen", "lines_total", "lines_converted", "records_total",
            "records_converted", "excluded_garbage_lines", "excluded_garbage", "excluded_empty_lines",
            "excluded_empty", "characters_converted", "image_bytes", "distinct_chars", "parse_errors",
        ) if k in report}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
