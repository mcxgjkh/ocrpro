#!/usr/bin/env python3
"""Import a user-provided Markdown transcription (`## Page N` sections) as reference.

The resulting JSON keeps an explicit provenance: `reference_status = user_provided`
and `verified = False`, because the file's origin (human transcription vs another
model's output) was not independently verified. Metrics computed against it must be
reported as "user-provided reference" and must not be mixed with `verified_human`
statistics. Note text is written only to local gitignored paths.
"""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

PAGE_RE = re.compile(r"(?m)^##\s+Page\s+(\d+)\s*$")
LIST_MARK_RE = re.compile(r"^\s*(?:[-*+]\s+|•\s*|\d+[.)]\s+)")


def _clean_line(line: str) -> str:
    line = line.strip()
    if not line:
        return ""
    line = re.sub(r"^#{1,6}\s*", "", line)
    line = LIST_MARK_RE.sub("", line)
    return line.strip()


def parse_markdown_pages(markdown: str) -> list[dict]:
    parts = PAGE_RE.split(markdown)
    pages: list[dict] = []
    for i in range(1, len(parts), 2):
        page_no = int(parts[i])
        body = parts[i + 1] if i + 1 < len(parts) else ""
        lines = []
        for raw in body.splitlines():
            cleaned = _clean_line(raw)
            if cleaned:
                lines.append(cleaned)
        pages.append({
            "page": page_no,
            "lines": lines,
            "text": "\n".join(lines),
            "reference_status": "user_provided",
        })
    return pages


def import_reference(markdown_path: Path, out_dir: Path, source_name: str) -> dict:
    pages = parse_markdown_pages(markdown_path.read_text(encoding="utf-8"))
    if not pages:
        raise ValueError("no '## Page N' sections found")
    out_dir.mkdir(parents=True, exist_ok=True)
    index = []
    for p in pages:
        name = f"page-{p['page']}.json"
        payload = {
            "page": p["page"],
            "reference_status": "user_provided",
            "verified": False,
            "provenance": f"user_uploaded:{source_name}",
            "reference_lines": p["lines"],
            "reference_text": p["text"],
            "char_count": len(p["text"]),
        }
        (out_dir / name).write_text(json.dumps(payload, ensure_ascii=False, indent=1), encoding="utf-8")
        index.append({"page": p["page"], "file": name, "lines": len(p["lines"]), "chars": len(p["text"])})
    summary = {"reference_status": "user_provided", "verified": False, "pages": index}
    (out_dir / "index.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding="utf-8")
    return summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--markdown", required=True)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--source-name", default="user_reference.md")
    args = parser.parse_args(argv)
    summary = import_reference(Path(args.markdown), Path(args.out_dir), args.source_name)
    print(json.dumps(summary, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
