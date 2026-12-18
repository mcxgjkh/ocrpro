#!/usr/bin/env python3
"""Import a PDF sample: prefer native text layer, otherwise render pages to PNG.

Privacy: the output directory is meant for local-only storage (testdata/real/ is
gitignored). This tool never uploads anything.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path


def text_layer_pages(pdf_path: str) -> list[str]:
    from pypdf import PdfReader

    reader = PdfReader(pdf_path)
    pages = []
    for page in reader.pages:
        try:
            pages.append(page.extract_text() or "")
        except Exception:
            pages.append("")
    return pages


def meaningful_chars(text: str) -> int:
    return sum(1 for c in text if not c.isspace())


def render_pages(pdf_path: str, out_dir: Path, prefix: str, dpi: int) -> list[Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    tool = shutil.which("pdftoppm")
    if not tool:
        raise RuntimeError("pdftoppm (poppler-utils) is required to render scanned PDF pages")
    base = out_dir / prefix
    subprocess.run([tool, "-r", str(dpi), "-png", pdf_path, str(base)], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    pages = sorted(out_dir.glob(f"{prefix}-*.png"))
    if not pages:
        raise RuntimeError("pdftoppm produced no pages")
    return pages


def image_size(path: Path) -> tuple[int, int]:
    from PIL import Image

    with Image.open(path) as im:
        return im.width, im.height


def import_pdf(input_pdf: str, out_root: str, sample_id: str, scenario: str = "mixed",
               dpi: int = 150, force_render: bool = False) -> dict:
    src = Path(input_pdf)
    if not src.exists():
        raise FileNotFoundError(input_pdf)
    out_dir = Path(out_root) / sample_id
    pages_dir = out_dir / "pages"
    out_dir.mkdir(parents=True, exist_ok=True)

    texts = text_layer_pages(str(src))
    native = not force_render and any(meaningful_chars(t) >= 10 for t in texts)
    record: dict = {
        "id": sample_id,
        "scenario": scenario,
        "source_pdf": str(src.name),
        "source_sha256": hashlib.sha256(src.read_bytes()).hexdigest(),
        "page_count": len(texts),
        "mode": "text" if native else "image",
        "reference_status": "unverified",
        "privacy": "local_only_not_for_commit_or_upload",
    }
    if native:
        (out_dir / "native_text.json").write_text(
            json.dumps(texts, ensure_ascii=False, indent=2), encoding="utf-8"
        )
        record["pages"] = []
        record["native_text"] = "native_text.json"
    else:
        if pages_dir.exists():
            for old in pages_dir.glob("*.png"):
                old.unlink()
        rendered = render_pages(str(src), pages_dir, "page", dpi)
        pages = []
        for i, page_path in enumerate(rendered):
            w, h = image_size(page_path)
            pages.append({
                "index": i,
                "image": str(page_path.relative_to(out_root)),
                "width": w,
                "height": h,
            })
        record["pages"] = pages
    manifest = {"dataset": f"local-{sample_id}", "source": "user_sample_local_only",
                "note": "Local sample; do not commit or upload. reference_status=unverified.",
                "samples": [record]}
    (out_dir / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2),
                                           encoding="utf-8")
    return record


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("input_pdf")
    parser.add_argument("--out", default="testdata/real")
    parser.add_argument("--id", required=True)
    parser.add_argument("--scenario", default="mixed")
    parser.add_argument("--dpi", type=int, default=150)
    parser.add_argument("--force-render", action="store_true")
    args = parser.parse_args(argv)
    record = import_pdf(args.input_pdf, args.out, args.id, args.scenario, args.dpi,
                        args.force_render)
    print(json.dumps({k: record[k] for k in ("id", "mode", "page_count", "scenario")},
                     ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
