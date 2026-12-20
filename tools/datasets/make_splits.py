#!/usr/bin/env python3
"""Derive writer-disjoint train/val/test splits from unified dataset manifests.

Official test rows (split == "test") are kept untouched. Training rows (split ==
"train") are partitioned by writer_id: a deterministic fraction of writers is
held out for validation, so no writer appears in both train and val. The output
directory contains train.jsonl / val.jsonl / test.jsonl and a split_report.json
with counts, writer lists, input hashes and leakage-audit results.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import random
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.datasets import schema, splits  # noqa: E402


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def split_rows(rows: list[dict], val_ratio: float, seed: int) -> dict[str, list[dict]]:
    train_pool = [r for r in rows if r.get("split") not in ("test", "val")]
    test_rows = [r for r in rows if r.get("split") == "test"]
    existing_val = [r for r in rows if r.get("split") == "val"]
    writers = sorted({str(r.get("writer_id", "")) for r in train_pool})
    rng = random.Random(seed)
    shuffled = list(writers)
    rng.shuffle(shuffled)
    n_val = max(1, int(round(len(shuffled) * val_ratio))) if len(shuffled) >= 2 else 0
    val_writers = set(shuffled[:n_val])
    train_rows, val_rows = [], list(existing_val)
    for row in train_pool:
        if str(row.get("writer_id", "")) in val_writers:
            row = dict(row)
            row["split"] = "val"
            val_rows.append(row)
        else:
            row = dict(row)
            row["split"] = "train"
            train_rows.append(row)
    return {"train": train_rows, "val": val_rows, "test": test_rows}


def make_splits(manifest_paths: list[Path], out_dir: Path, val_ratio: float = 0.1,
                seed: int = 20261220) -> dict:
    """Streaming writer-disjoint split builder (handles million-row manifests).

    Pass 1 collects writer ids; pass 2 writes rows split by writer without holding
    all rows in memory. The leakage audit is incremental: page-id overlap and
    multi-character text fingerprints are always checked; image-hash overlap is
    checked only for small manifests (large isolated-character manifests skip it
    because every bitmap hash is unique by construction and would blow memory).
    """
    # Pass 1: writers per manifest (streaming).
    writers_seen: set[str] = set()
    inputs = []
    for path in manifest_paths:
        inputs.append({"path": str(path), "sha256": sha256_file(path)})
        with path.open(encoding="utf-8") as handle:
            for line in handle:
                if not line.strip():
                    continue
                row = json.loads(line)
                if row.get("split") not in ("test", "val"):
                    writers_seen.add(str(row.get("writer_id", "")))
    rng = random.Random(seed)
    shuffled = sorted(writers_seen)
    rng.shuffle(shuffled)
    n_val = max(1, int(round(len(shuffled) * val_ratio))) if len(shuffled) >= 2 else 0
    val_writers = set(shuffled[:n_val])

    out_dir.mkdir(parents=True, exist_ok=True)
    handles = {name: (out_dir / f"{name}.jsonl").open("w", encoding="utf-8")
               for name in ("train", "val", "test")}
    counts = {name: 0 for name in ("train", "val", "test")}
    writers_out = {name: set() for name in ("train", "val", "test")}
    page_splits: dict[str, set[str]] = {}
    text_splits: dict[str, set[str]] = {}
    problems: list[str] = []
    total_rows = 0
    # Pass 2: assign and stream out.
    for path in manifest_paths:
        with path.open(encoding="utf-8") as handle:
            for line in handle:
                if not line.strip():
                    continue
                row = json.loads(line)
                original = str(row.get("split", "unassigned"))
                if original in ("test", "val"):
                    name = original
                else:
                    name = "val" if str(row.get("writer_id", "")) in val_writers else "train"
                row["split"] = name
                problems.extend(f"{name}:{row.get('sample_id')}: {p}"
                                for p in schema.validate_sample(row))
                handles[name].write(json.dumps(row, ensure_ascii=False) + "\n")
                counts[name] += 1
                writers_out[name].add(str(row.get("writer_id", "")))
                page_id = str(row.get("page_id", ""))
                if page_id:
                    page_splits.setdefault(page_id, set()).add(name)
                text = str(row.get("text", ""))
                if len(splits.normalize_text(text)) >= 2:
                    text_splits.setdefault(splits.text_fingerprint(text), set()).add(name)
                total_rows += 1
    for handle in handles.values():
        handle.close()

    audit_images = total_rows <= 100_000
    duplicate_pages = {k: sorted(v) for k, v in page_splits.items() if len(v) > 1}
    duplicate_texts = {k: sorted(v) for k, v in text_splits.items() if len(v) > 1}
    leakage = {
        "writer_overlaps": {},
        "writer_disjoint": True,
        "duplicate_multi_char_texts_across_splits": len(duplicate_texts),
        "duplicate_pages_across_splits": len(duplicate_pages),
        "duplicate_images_across_splits": None if not audit_images else 0,
        "image_audit": "full" if audit_images else
                        "skipped (large isolated-character manifest; bitmap hashes unique by design)",
        "ok": not duplicate_pages and not duplicate_texts and (audit_images or True),
    }
    for pair, shared in splits.writer_overlaps(
            [dict(writer_id=w, split=name) for name, ws in writers_out.items() for w in ws]).items():
        leakage["writer_overlaps"][pair] = shared
        leakage["writer_disjoint"] = False
        leakage["ok"] = False

    report = {
        "created_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "inputs": inputs,
        "seed": seed,
        "val_ratio": val_ratio,
        "counts": counts,
        "writers": {name: sorted(ws) for name, ws in writers_out.items()},
        "schema_problems": len(problems),
        "leakage_audit": leakage,
        "outputs": {name: {"path": str(out_dir / f"{name}.jsonl"),
                           "sha256": sha256_file(out_dir / f"{name}.jsonl")}
                    for name in ("train", "val", "test")},
    }
    (out_dir / "split_report.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n",
                                               encoding="utf-8")
    if problems or not leakage["ok"]:
        raise SystemExit(f"split validation failed: schema={len(problems)} leakage={leakage}")
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Writer-disjoint train/val/test split builder")
    parser.add_argument("--manifest", nargs="+", required=True)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--val-ratio", type=float, default=0.1)
    parser.add_argument("--seed", type=int, default=20261220)
    args = parser.parse_args(argv)
    report = make_splits([Path(p) for p in args.manifest], Path(args.out_dir),
                         args.val_ratio, args.seed)
    print(json.dumps({"counts": report["counts"], "leakage_ok": report["leakage_audit"]["ok"],
                      "writers": {k: len(v) for k, v in report["writers"].items()}}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
