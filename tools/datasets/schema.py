"""Unified dataset sample schema (stage 4 plan §3.3) and validation."""

from __future__ import annotations

REQUIRED_SAMPLE_FIELDS = [
    "sample_id", "dataset_id", "dataset_version", "writer_id", "page_id", "image_path",
    "text", "bounding_box", "character_labels", "language", "script_type",
    "document_type", "sample_type", "license_id", "split", "source_reference",
]
ALLOWED_SAMPLE_TYPES = {
    "isolated_character", "text_line", "document_page", "online_stroke", "formula",
    "layout_element",
}
ALLOWED_SPLITS = {"train", "val", "test", "unassigned"}


def make_sample(
    *,
    sample_id: str,
    dataset_id: str,
    dataset_version: str,
    writer_id: str,
    page_id: str,
    image_path: str,
    text: str,
    bounding_box: dict | None,
    character_labels: list[str] | None,
    language: str,
    script_type: str,
    document_type: str,
    sample_type: str,
    license_id: str,
    split: str,
    source_reference: str,
    image_sha256: str = "",
    converter: str = "",
) -> dict:
    if sample_type not in ALLOWED_SAMPLE_TYPES:
        raise ValueError(f"unsupported sample_type: {sample_type}")
    return {
        "sample_id": sample_id,
        "dataset_id": dataset_id,
        "dataset_version": dataset_version,
        "writer_id": str(writer_id),
        "page_id": str(page_id),
        "image_path": image_path,
        "text": text,
        "bounding_box": bounding_box,
        "character_labels": character_labels or [],
        "language": language,
        "script_type": script_type,
        "document_type": document_type,
        "sample_type": sample_type,
        "license_id": license_id,
        "split": split,
        "source_reference": source_reference,
        "image_sha256": image_sha256,
        "converter": converter,
    }


def validate_sample(sample: dict) -> list[str]:
    problems: list[str] = []
    for field in REQUIRED_SAMPLE_FIELDS:
        if field not in sample:
            problems.append(f"missing field {field}")
    if sample.get("sample_type") not in ALLOWED_SAMPLE_TYPES:
        problems.append(f"invalid sample_type {sample.get('sample_type')!r}")
    if sample.get("split") not in ALLOWED_SPLITS:
        problems.append(f"invalid split {sample.get('split')!r}")
    bbox = sample.get("bounding_box")
    if bbox is not None:
        if not isinstance(bbox, dict) or not all(k in bbox for k in ("x", "y", "w", "h")):
            problems.append("bounding_box must be null or {x,y,w,h}")
        elif any(not isinstance(bbox[k], (int, float)) for k in ("x", "y", "w", "h")):
            problems.append("bounding_box values must be numeric")
        elif bbox["w"] < 0 or bbox["h"] < 0:
            problems.append("bounding_box has negative size")
    labels = sample.get("character_labels")
    if labels is not None and not isinstance(labels, list):
        problems.append("character_labels must be a list")
    for field in ("sample_id", "dataset_id", "license_id", "image_path"):
        value = sample.get(field)
        if not isinstance(value, str) or not value.strip():
            problems.append(f"{field} must be a non-empty string")
    return problems
