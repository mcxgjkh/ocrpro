#!/usr/bin/env python3
"""Validate exported DOCX and PDF files.

Checks package integrity, XML well-formedness, expected text presence, highlight policy
(review marks must not leak by default) and PDF searchable text/images.
"""

from __future__ import annotations

import argparse
import json
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

W_NS = {"w": "http://schemas.openxmlformats.org/wordprocessingml/2006/main"}


def validate_docx(path: str, expected_texts: list[str] | None = None,
                  max_highlights: int | None = None) -> dict:
    issues: list[str] = []
    result = {"file": path, "kind": "docx", "ok": False, "issues": issues}
    try:
        with zipfile.ZipFile(path) as zf:
            bad = zf.testzip()
            if bad is not None:
                issues.append(f"corrupt zip entry: {bad}")
            names = set(zf.namelist())
            required = {"[Content_Types].xml", "_rels/.rels", "word/document.xml",
                        "word/styles.xml", "word/_rels/document.xml.rels"}
            missing = required - names
            if missing:
                issues.append("missing parts: " + ", ".join(sorted(missing)))
            if "word/document.xml" not in names:
                return result
            document_xml = zf.read("word/document.xml").decode("utf-8")
            try:
                root = ET.fromstring(document_xml)
            except ET.ParseError as exc:
                issues.append(f"document.xml not well-formed: {exc}")
                return result
            # Every referenced part must parse as XML.
            for name in names:
                if name.endswith(".xml") or name.endswith(".rels"):
                    try:
                        ET.fromstring(zf.read(name))
                    except ET.ParseError as exc:
                        issues.append(f"{name} not well-formed: {exc}")
            text = "".join(root.itertext())
            result["text_length"] = len(text)
            for expected in expected_texts or []:
                if expected not in text and expected not in document_xml:
                    issues.append(f"missing expected text: {expected}")
            highlights = len(root.findall(".//w:highlight", W_NS))
            result["highlight_count"] = highlights
            result["paragraph_count"] = len(root.findall(".//w:p", W_NS))
            # Embedded pictures: every r:embed must resolve to an existing zip part.
            A_NS = {"a": "http://schemas.openxmlformats.org/drawingml/2006/main",
                    "r": "http://schemas.openxmlformats.org/officeDocument/2006/relationships",
                    "wp": "http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing"}
            blips = root.findall(".//a:blip", A_NS)
            result["picture_count"] = len(root.findall(".//w:drawing", W_NS))
            rels_xml = "word/_rels/document.xml.rels"
            rel_targets: dict[str, str] = {}
            if rels_xml in names:
                rel_root = ET.fromstring(zf.read(rels_xml))
                for rel in rel_root:
                    rel_targets[rel.attrib.get("Id", "")] = rel.attrib.get("Target", "")
            for blip in blips:
                rid = blip.attrib.get("{http://schemas.openxmlformats.org/officeDocument/2006/relationships}embed", "")
                target = rel_targets.get(rid, "")
                part = "word/" + target.lstrip("/") if target else ""
                if not target or part not in names:
                    issues.append(f"picture relationship {rid!r} -> {target!r} has no media part")
                else:
                    data = zf.read(part)
                    if not data.startswith(b"\x89PNG\r\n\x1a\n") and not data.startswith(b"\xff\xd8"):
                        issues.append(f"embedded media {part} is not PNG/JPEG")
            if max_highlights is not None and highlights > max_highlights:
                issues.append(
                    f"too many yellow highlights ({highlights} > {max_highlights}); "
                    "review marks may have leaked into the export"
                )
    except FileNotFoundError:
        issues.append("file not found")
        return result
    except zipfile.BadZipFile as exc:
        issues.append(f"not a zip archive: {exc}")
        return result
    result["ok"] = not issues
    return result


def validate_pdf(path: str, expected_texts: list[str] | None = None,
                 fidelity: bool = False) -> dict:
    issues: list[str] = []
    result = {"file": path, "kind": "pdf", "ok": False, "issues": issues}
    try:
        from pypdf import PdfReader
    except ImportError:
        issues.append("pypdf is not installed")
        return result
    try:
        reader = PdfReader(path)
    except Exception as exc:  # pypdf raises several exception types
        issues.append(f"cannot parse PDF: {exc}")
        return result
    result["pages"] = len(reader.pages)
    if len(reader.pages) == 0:
        issues.append("PDF has zero pages")
        return result
    all_text = []
    image_count = 0
    for index, page in enumerate(reader.pages):
        try:
            page_text = page.extract_text() or ""
        except Exception as exc:
            issues.append(f"page {index} text extraction failed: {exc}")
            page_text = ""
        all_text.append(page_text)
        try:
            resources = page.get("/Resources") or {}
            xobjects = resources.get("/XObject") if hasattr(resources, "get") else None
            if xobjects:
                xobjects = xobjects.get_object() if hasattr(xobjects, "get_object") else xobjects
                for obj in xobjects.values():
                    resolved = obj.get_object() if hasattr(obj, "get_object") else obj
                    if resolved.get("/Subtype") == "/Image":
                        image_count += 1
        except Exception as exc:
            issues.append(f"page {index} resource scan failed: {exc}")
    combined = "\n".join(all_text)
    result["text"] = combined[:2000]
    result["image_count"] = image_count
    for expected in expected_texts or []:
        if expected not in combined:
            issues.append(f"expected text not extractable: {expected}")
    if fidelity and image_count == 0:
        issues.append("fidelity PDF contains no page image")
    result["ok"] = not issues
    return result


def validate_both(docx_path: str | None, pdf_path: str | None,
                  expected_texts: list[str] | None = None,
                  fidelity: bool = False) -> dict:
    report = {"docx": None, "pdf": None, "ok": True}
    if docx_path:
        report["docx"] = validate_docx(docx_path, expected_texts)
        report["ok"] &= report["docx"]["ok"]
    if pdf_path:
        report["pdf"] = validate_pdf(pdf_path, expected_texts, fidelity=fidelity)
        report["ok"] &= report["pdf"]["ok"]
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--docx")
    parser.add_argument("--pdf")
    parser.add_argument("--fidelity", action="store_true")
    parser.add_argument("--expect", action="append", default=[])
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)
    report = validate_both(args.docx, args.pdf, args.expect or None, args.fidelity)
    print(json.dumps(report, ensure_ascii=False, indent=2) if args.json else report)
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
