#!/usr/bin/env python3
"""Merge unified JSONL manifests from multiple converted datasets.

Image paths are rewritten to absolute paths (resolved against each manifest's
directory) so the merged manifest can live in a separate split directory while
unified samples keep their dataset_id/dataset_version/license_id fields.
Schema validation runs on every row; duplicates sample_ids are rejected.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.datasets import schema  # noqa: E402


def merge_manifests(inputs: list[tuple[Path, Path | None]], out_path: Path) -> dict:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    seen: set[str] = set()
    counts: dict[str, int] = {}
    problems = 0
    with out_path.open("w", encoding="utf-8") as out:
        for manifest, base_override in inputs:
            base = base_override or manifest.parent
            added = 0
            with manifest.open(encoding="utf-8") as handle:
                for line in handle:
                    if not line.strip():
                        continue
                    row = json.loads(line)
                    errs = schema.validate_sample(row)
                    if errs:
                        problems += len(errs)
                        print(f"schema error in {manifest}: {errs[:2]}", file=sys.stderr)
                        continue
                    if row["sample_id"] in seen:
                        raise SystemExit(f"duplicate sample_id: {row['sample_id']}")
                    seen.add(row["sample_id"])
                    image = Path(row["image_path"])
                    if not image.is_absolute():
                        row["image_path"] = str((base / image).resolve())
                    out.write(json.dumps(row, ensure_ascii=False) + "\n")
                    added += 1
            counts[str(manifest)] = added
    return {"out": str(out_path), "samples": len(seen), "per_input": counts,
            "schema_problems": problems}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Merge unified manifests with absolute image paths")
    parser.add_argument("--manifest", nargs="+", action="append", required=True,
                        help="manifest path or 'manifest::base_dir'")
    parser.add_argument("--out", required=True)
    args = parser.parse_args(argv)
    inputs = []
    for item in args.manifest[0]:
        if "::" in item:
            path, base = item.split("::", 1)
            inputs.append((Path(path), Path(base)))
        else:
            inputs.append((Path(item), None))
    report = merge_manifests(inputs, Path(args.out))
    print(json.dumps(report, ensure_ascii=False))
    return 0 if report["schema_problems"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
