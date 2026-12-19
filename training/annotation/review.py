#!/usr/bin/env python3
"""Export pseudo labels to a review CSV and import human corrections.

The CSV is the only place where a human decision is recorded; importing it writes a
new file with `label_source = "verified_human"` for corrected/accepted rows. Rows the
reviewer left untouched stay `pseudo_label` and must not be used as ground truth.
"""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path


def export_csv(pseudo_path: Path, csv_path: Path) -> int:
    data = json.loads(pseudo_path.read_text(encoding="utf-8"))
    csv_path.parent.mkdir(parents=True, exist_ok=True)
    with open(csv_path, "w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        writer.writerow(["image", "pseudo_text", "confidence", "accept_1_or_0", "corrected_text"])
        for sample in data["samples"]:
            writer.writerow([sample["image"], sample["text"], sample["confidence"], "", ""])
    return len(data["samples"])


def import_csv(pseudo_path: Path, csv_path: Path, out_path: Path) -> dict:
    data = json.loads(pseudo_path.read_text(encoding="utf-8"))
    by_image = {s["image"]: s for s in data["samples"]}
    verified = []
    rejected = 0
    with open(csv_path, newline="", encoding="utf-8") as fh:
        for row in csv.DictReader(fh):
            sample = by_image.get(row["image"])
            if sample is None:
                continue
            accept = (row.get("accept_1_or_0") or "").strip()
            corrected = (row.get("corrected_text") or "").strip()
            if accept == "0" and not corrected:
                rejected += 1
                continue
            if accept != "1" and not corrected:
                continue  # untouched row stays a pseudo label
            entry = dict(sample)
            entry["text"] = corrected or sample["text"]
            entry["label_source"] = "verified_human"
            entry["verified"] = True
            entry["pseudo_text"] = sample["text"]
            verified.append(entry)
    payload = {
        "label_source": "verified_human",
        "verified": True,
        "samples": verified,
        "rejected": rejected,
    }
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(payload, ensure_ascii=False, indent=1), encoding="utf-8")
    return {"verified": len(verified), "rejected": rejected}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    exp = sub.add_parser("export")
    exp.add_argument("--pseudo", required=True)
    exp.add_argument("--csv", required=True)
    imp = sub.add_parser("import")
    imp.add_argument("--pseudo", required=True)
    imp.add_argument("--csv", required=True)
    imp.add_argument("--out", required=True)
    args = parser.parse_args(argv)
    if args.command == "export":
        count = export_csv(Path(args.pseudo), Path(args.csv))
        print(json.dumps({"rows": count, "csv": args.csv}))
    else:
        print(json.dumps(import_csv(Path(args.pseudo), Path(args.csv), Path(args.out))))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
