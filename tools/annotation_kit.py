#!/usr/bin/env python3
"""Local annotation kit for human-verified handwriting ground truth (stage 3, task 1).

Workflow (everything stays on the local machine; real notes are never uploaded):

  1. `suggest`  - auto pre-annotate a page from ODM JSON: text boxes (detection),
                  block types (layout) and formula regions (formula). Everything is
                  written with `reference_status = pseudo_label`, `source =
                  model_suggestion` and `verified = false`; pseudo labels are never
                  human ground truth.
  2. `verify`   - mark one box/block/formula item as human-verified.
  3. `finalize` - promote a file to `reference_status = verified_human`; requires
                  every item verified and a non-empty `--verified-by`.
  4. `validate` - schema/status/bounds checks over an annotation tree.
  5. `manifest` - content hashes + versions + statuses for a dataset release.

Statuses: verified_human | verified_synthetic | pseudo_label | user_provided_unverified.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from datetime import datetime, timezone
from pathlib import Path

STATUSES = {"verified_human", "verified_synthetic", "pseudo_label", "user_provided_unverified"}
KIND_DIRS = {
    "lines": "verified_human",
    "detection": "detection_annotations",
    "layout": "layout_annotations",
    "formula": "formula_annotations",
}
ITEM_KEY = {"detection": "boxes", "layout": "blocks", "formula": "formulas"}


def now_iso() -> str:
    return datetime.now(timezone.utc).replace(microsecond=0).isoformat()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _box_from_bbox(bbox: dict) -> dict:
    return {
        "x": float(bbox.get("x", 0.0)),
        "y": float(bbox.get("y", 0.0)),
        "w": float(bbox.get("w", 0.0)),
        "h": float(bbox.get("h", 0.0)),
    }


def _base(sample_id: str, page_index: int, image: str, width, height, kind: str) -> dict:
    return {
        "sample_id": sample_id,
        "page_index": int(page_index),
        "image": image,
        "image_width": width,
        "image_height": height,
        "kind": kind,
        "reference_status": "pseudo_label",
        "source": "model_suggestion",
        "created_at": now_iso(),
        "verified_by": "",
        "verified_at": "",
    }


def suggest_from_page(page: dict, sample_id: str) -> dict[str, dict]:
    """Build pseudo-label annotation documents for one ODM page."""
    index = int(page.get("index", 0))
    image = page.get("original_image") or f"pages/page-{index + 1}.png"
    width = page.get("width")
    height = page.get("height")

    detection = _base(sample_id, index, image, width, height, "detection")
    detection["boxes"] = []
    for node in page.get("ocr_results", []):
        box = _box_from_bbox(node.get("bbox") or {})
        if box["w"] <= 0 or box["h"] <= 0:
            continue
        box.update({
            "id": node.get("id", f"box{len(detection['boxes']) + 1}"),
            "text": node.get("text", ""),
            "confidence": node.get("confidence"),
            "verified": False,
        })
        detection["boxes"].append(box)

    layout = _base(sample_id, index, image, width, height, "layout")
    layout["blocks"] = []
    formula = _base(sample_id, index, image, width, height, "formula")
    formula["formulas"] = []
    for block in page.get("layout_blocks", []):
        box = _box_from_bbox(block.get("bbox") or {})
        if box["w"] <= 0 or box["h"] <= 0:
            continue
        block_id = block.get("id", f"b{len(layout['blocks']) + 1}")
        layout["blocks"].append({
            "id": block_id,
            "type": block.get("type", "paragraph"),
            "verified": False,
            **box,
        })
        if block.get("type") == "formula":
            formula["formulas"].append({
                "id": block_id,
                "verified": False,
                "latex": block.get("formula_latex", ""),
                "unrecognized": bool(block.get("unrecognized", False)),
                **box,
            })
    return {"detection": detection, "layout": layout, "formula": formula}


def suggest_from_odm(odm: dict, sample_id: str) -> dict[str, list[dict]]:
    out: dict[str, list[dict]] = {"detection": [], "layout": [], "formula": []}
    for page in odm.get("pages", []):
        docs = suggest_from_page(page, sample_id)
        for kind, doc in docs.items():
            out[kind].append(doc)
    return out


def verify_item(doc: dict, kind: str, item_id: str) -> bool:
    if kind not in ITEM_KEY:
        raise ValueError(f"kind {kind} has no item list")
    for item in doc.get(ITEM_KEY[kind], []):
        if item.get("id") == item_id:
            item["verified"] = True
            return True
    return False


def finalize_doc(doc: dict, kind: str, verified_by: str) -> None:
    if kind not in ITEM_KEY:
        raise ValueError(f"cannot finalize kind {kind}")
    if not verified_by or not verified_by.strip():
        raise ValueError("verified_by is required for verified_human annotations")
    items = doc.get(ITEM_KEY[kind], [])
    if not items:
        raise ValueError(f"no {ITEM_KEY[kind]} to verify")
    unverified = [str(i.get("id")) for i in items if i.get("verified") is not True]
    if unverified:
        raise ValueError("unverified items remain: " + ", ".join(unverified[:5]))
    doc["reference_status"] = "verified_human"
    doc["source"] = "human_annotation"
    doc["verified_by"] = verified_by.strip()
    doc["verified_at"] = now_iso()


def validate_doc(doc: dict, expected_kind: str | None = None) -> list[str]:
    problems: list[str] = []
    kind = doc.get("kind")
    if expected_kind and kind != expected_kind:
        problems.append(f"kind mismatch: expected {expected_kind}, got {kind}")
    status = doc.get("reference_status")
    if status not in STATUSES:
        problems.append(f"invalid reference_status: {status!r}")
    if kind in ITEM_KEY:
        items = doc.get(ITEM_KEY[kind])
        if not isinstance(items, list) or not items:
            problems.append(f"{ITEM_KEY[kind]} must be a non-empty list")
            items = []
        width = doc.get("image_width")
        height = doc.get("image_height")
        for item in items:
            item_id = item.get("id", "?")
            if not item.get("id"):
                problems.append("item without id")
            for key in ("x", "y", "w", "h"):
                value = item.get(key)
                if not isinstance(value, (int, float)):
                    problems.append(f"item {item_id}: {key} missing or not numeric")
            if all(isinstance(item.get(k), (int, float)) for k in ("x", "y", "w", "h")):
                if item["w"] <= 0 or item["h"] <= 0:
                    problems.append(f"item {item_id}: non-positive size")
                if item["x"] < -1 or item["y"] < -1:
                    problems.append(f"item {item_id}: negative origin")
                if isinstance(width, (int, float)) and item["x"] + item["w"] > width + 1:
                    problems.append(f"item {item_id}: exceeds image width")
                if isinstance(height, (int, float)) and item["y"] + item["h"] > height + 1:
                    problems.append(f"item {item_id}: exceeds image height")
        if status == "verified_human":
            if not str(doc.get("verified_by", "")).strip():
                problems.append("verified_human requires verified_by")
            if any(i.get("verified") is not True for i in items):
                problems.append("verified_human requires every item verified")
    return problems


def validate_tree(root: Path) -> dict:
    errors: list[str] = []
    counts = {kind: 0 for kind in KIND_DIRS}
    by_status: dict[str, int] = {}
    for kind, dirname in KIND_DIRS.items():
        directory = root / dirname
        if not directory.is_dir():
            continue
        for path in sorted(directory.rglob("*.json")):
            try:
                doc = json.loads(path.read_text(encoding="utf-8"))
            except Exception as exc:
                errors.append(f"{path}: invalid json: {exc}")
                continue
            problems = validate_doc(doc, expected_kind=kind)
            for problem in problems:
                errors.append(f"{path}: {problem}")
            counts[kind] += 1
            status = str(doc.get("reference_status", "?"))
            by_status[status] = by_status.get(status, 0) + 1
    return {"ok": not errors, "errors": errors, "counts": counts, "by_status": by_status}


def build_manifest(root: Path, dataset: str, version: str, image_dirs: list[Path] | None = None) -> dict:
    entries = []
    counts: dict[str, int] = {}
    for kind, dirname in KIND_DIRS.items():
        directory = root / dirname
        if not directory.is_dir():
            continue
        for path in sorted(directory.rglob("*.json")):
            doc = json.loads(path.read_text(encoding="utf-8"))
            rel = path.relative_to(root).as_posix()
            entries.append({
                "role": kind,
                "path": rel,
                "bytes": path.stat().st_size,
                "sha256": sha256_file(path),
                "reference_status": doc.get("reference_status", ""),
            })
            counts[kind] = counts.get(kind, 0) + 1
    image_count = 0
    for image_dir in image_dirs or []:
        if not image_dir.is_dir():
            continue
        for path in sorted(image_dir.rglob("*")):
            if not path.is_file() or path.suffix.lower() not in (".png", ".jpg", ".jpeg", ".webp", ".bmp"):
                continue
            entries.append({
                "role": "image",
                "path": path.as_posix(),
                "bytes": path.stat().st_size,
                "sha256": sha256_file(path),
            })
            image_count += 1
    return {
        "dataset": dataset,
        "version": version,
        "created_at": now_iso(),
        "privacy": "local_only",
        "annotation_counts": counts,
        "image_count": image_count,
        "entries": entries,
    }


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Local annotation kit (pseudo-label -> verify -> finalize -> manifest).")
    sub = parser.add_subparsers(dest="command", required=True)

    p_suggest = sub.add_parser("suggest", help="write pseudo-label annotations from an ODM json")
    p_suggest.add_argument("--odm", required=True)
    p_suggest.add_argument("--sample", required=True)
    p_suggest.add_argument("--root", default="testdata")
    p_suggest.add_argument("--force", action="store_true")

    p_verify = sub.add_parser("verify", help="mark one item verified")
    p_verify.add_argument("--kind", choices=list(ITEM_KEY), required=True)
    p_verify.add_argument("--file", required=True)
    p_verify.add_argument("--item", required=True)

    p_final = sub.add_parser("finalize", help="promote a file to verified_human")
    p_final.add_argument("--kind", choices=list(ITEM_KEY), required=True)
    p_final.add_argument("--file", required=True)
    p_final.add_argument("--verified-by", required=True)

    p_val = sub.add_parser("validate", help="validate an annotation tree")
    p_val.add_argument("--root", default="testdata")

    p_man = sub.add_parser("manifest", help="build a hashed dataset manifest")
    p_man.add_argument("--root", default="testdata")
    p_man.add_argument("--dataset", required=True)
    p_man.add_argument("--version", required=True)
    p_man.add_argument("--images", action="append", default=[])
    p_man.add_argument("--out", required=True)

    args = parser.parse_args(argv)
    if args.command == "suggest":
        odm = json.loads(Path(args.odm).read_text(encoding="utf-8"))
        root = Path(args.root)
        docs = suggest_from_odm(odm, args.sample)
        written = 0
        for kind, items in docs.items():
            for doc in items:
                path = root / KIND_DIRS[kind] / args.sample / f"page-{doc['page_index'] + 1}.json"
                if path.exists() and not args.force:
                    print(f"exists (use --force): {path}")
                    continue
                write_json(path, doc)
                written += 1
        print(f"wrote {written} pseudo-label annotation file(s)")
        return 0
    if args.command == "verify":
        path = Path(args.file)
        doc = json.loads(path.read_text(encoding="utf-8"))
        if not verify_item(doc, args.kind, args.item):
            print(f"item not found: {args.item}", file=sys.stderr)
            return 1
        write_json(path, doc)
        print(f"verified {args.kind} item {args.item}")
        return 0
    if args.command == "finalize":
        path = Path(args.file)
        doc = json.loads(path.read_text(encoding="utf-8"))
        try:
            finalize_doc(doc, args.kind, args.verified_by)
        except ValueError as exc:
            print(f"cannot finalize: {exc}", file=sys.stderr)
            return 1
        write_json(path, doc)
        print(f"finalized {path} as verified_human")
        return 0
    if args.command == "validate":
        report = validate_tree(Path(args.root))
        print(json.dumps(report, ensure_ascii=False, indent=2))
        return 0 if report["ok"] else 1
    if args.command == "manifest":
        manifest = build_manifest(Path(args.root), args.dataset, args.version,
                                  [Path(p) for p in args.images])
        write_json(Path(args.out), manifest)
        print(f"wrote {args.out} ({len(manifest['entries'])} entries)")
        return 0
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
