#!/usr/bin/env python3
"""Validate ODM JSON invariants (schema version, ids, block refs, confidence policy)."""

from __future__ import annotations

import argparse
import json
import sys
from collections import Counter

VALID_LEVELS = {"high", "medium", "low", "very_low"}
VALID_BLOCK_TYPES = {"heading", "paragraph", "list", "formula", "table", "image", "annotation"}


def validate_odm(doc: dict) -> list[str]:
    issues: list[str] = []
    version = str(doc.get("odm_version", ""))
    if not version.startswith("1."):
        issues.append(f"unexpected odm_version: {version}")
    engine = doc.get("engine_info")
    if engine is not None and not isinstance(engine, dict):
        issues.append("engine_info must be an object when present")
    pages = doc.get("pages")
    if not isinstance(pages, list):
        return issues + ["pages must be a list"]

    all_ids: Counter[str] = Counter()
    for pi, page in enumerate(pages):
        nodes = page.get("ocr_results", [])
        blocks = page.get("layout_blocks", [])
        node_ids = set()
        for n in nodes:
            nid = n.get("id", "")
            if not nid:
                issues.append(f"page {pi}: node with empty id")
            all_ids[nid] += 1
            node_ids.add(nid)
            if "original_text" not in n:
                issues.append(f"page {pi} node {nid}: missing original_text")
            if n.get("confidence_level") not in VALID_LEVELS:
                issues.append(f"page {pi} node {nid}: bad confidence_level")
            q = n.get("quad", [])
            if q and len(q) != 4:
                issues.append(f"page {pi} node {nid}: quad must have 4 points")
            bbox = n.get("bbox", {})
            if not isinstance(bbox, dict) or any(k not in bbox for k in ("x", "y", "w", "h")):
                issues.append(f"page {pi} node {nid}: invalid bbox")
            elif bbox["w"] < 0 or bbox["h"] < 0:
                issues.append(f"page {pi} node {nid}: negative bbox size")
            c = n.get("confidence", 0.0)
            if not (0.0 <= c <= 1.0):
                issues.append(f"page {pi} node {nid}: confidence out of range")
        for b in blocks:
            bid = b.get("id", "")
            if not bid:
                issues.append(f"page {pi}: block with empty id")
            if b.get("type") not in VALID_BLOCK_TYPES:
                issues.append(f"page {pi} block {bid}: unknown type {b.get('type')}")
            for nid in b.get("node_ids", []):
                if nid not in node_ids:
                    issues.append(f"page {pi} block {bid}: references missing node {nid}")
        for n in nodes:
            bid = n.get("block_id", "")
            if bid and not any(b.get("id") == bid for b in blocks):
                issues.append(f"page {pi} node {n.get('id')}: block_id {bid} not found")
    for nid, count in all_ids.items():
        if nid and count > 1:
            issues.append(f"node id duplicated: {nid} x{count}")

    # Confidence summary consistency.
    info = doc.get("confidence_info", {})
    review = sum(1 for p in pages for n in p.get("ocr_results", []) if n.get("needs_review"))
    if info and "review_count" in info and info["review_count"] != review:
        issues.append(f"confidence_info.review_count {info['review_count']} != actual {review}")
    return issues


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("path")
    args = parser.parse_args(argv)
    doc = json.loads(open(args.path, encoding="utf-8").read())
    issues = validate_odm(doc)
    print(json.dumps({"ok": not issues, "issues": issues[:50], "issue_count": len(issues)},
                     ensure_ascii=False, indent=2))
    return 0 if not issues else 1


if __name__ == "__main__":
    raise SystemExit(main())
