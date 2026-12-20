#!/usr/bin/env python3
"""Dataset registry, license gate, downloader and unpacker (stage 4).

Policy (stage 4 plan §2.2/§3.2):
  * Only datasets whose registry `access_mode` is `academic_direct_download` and whose
    license allows academic research may be fetched. Datasets that require an
    application/registration are refused: this tool never auto-applies, never fakes
    authorization and never bypasses access control.
  * Fetching requires explicit `--academic-research` acknowledgement: data is used for
    non-commercial research only and stays local (raw/converted data are gitignored).
  * Downloads go to `datasets/download/<dataset_id>/`, are resumable via HTTP Range,
    size-checked and hashed (SHA-256); state is written to `datasets/registry/downloaded.yaml`
    (hashes, sizes, timestamps, paths; no sample content).
  * `unpack` extracts archives under `datasets/raw/<dataset_id>/<version>/` rejecting
    path traversal / absolute members.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REGISTRY = ROOT / "datasets" / "registry" / "datasets.yaml"
DEFAULT_LICENSES = ROOT / "datasets" / "registry" / "licenses.yaml"
DEFAULT_STATE = ROOT / "datasets" / "registry" / "downloaded.yaml"

REQUIRED_DATASET_FIELDS = [
    "id", "name", "version", "modality", "sample_type", "languages", "official_page",
    "license_id", "access_mode", "requires_application", "files", "storage",
]
REQUIRED_LICENSE_FIELDS = [
    "name", "copyright_holder", "source_url", "terms_summary", "academic_research_allowed",
    "commercial_allowed", "requires_application", "raw_redistribution_allowed",
    "converted_redistribution_allowed", "model_weights_public_release",
    "attribution_required", "citation", "checked_at",
]


def now_iso() -> str:
    return datetime.now(timezone.utc).replace(microsecond=0).isoformat()


def load_yaml(path: Path) -> dict:
    return yaml.safe_load(Path(path).read_text(encoding="utf-8")) or {}


def write_yaml(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(yaml.safe_dump(data, allow_unicode=True, sort_keys=False), encoding="utf-8")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def validate_registry(registry: dict, licenses: dict) -> list[str]:
    problems: list[str] = []
    license_map = licenses.get("licenses") or {}
    datasets = registry.get("datasets") or []
    if not datasets:
        problems.append("registry has no datasets")
    seen: set[str] = set()
    for entry in datasets:
        did = str(entry.get("id", ""))
        if not did:
            problems.append("dataset without id")
            continue
        if did in seen:
            problems.append(f"duplicate dataset id: {did}")
        seen.add(did)
        for field in REQUIRED_DATASET_FIELDS:
            if field not in entry:
                problems.append(f"{did}: missing field {field}")
        lid = entry.get("license_id")
        if lid not in license_map:
            problems.append(f"{did}: unknown license_id {lid}")
        mode = entry.get("access_mode")
        if mode not in ("academic_direct_download", "mirror_direct_download", "application_required", "registration_required"):
            problems.append(f"{did}: invalid access_mode {mode}")
        if entry.get("requires_application") and mode == "academic_direct_download":
            problems.append(f"{did}: requires_application=true conflicts with direct download")
        for f in entry.get("files") or []:
            if not f.get("name") or not isinstance(f.get("bytes"), int) or f["bytes"] <= 0:
                problems.append(f"{did}: invalid file entry {f}")
            if not str(f.get("url", "")).startswith(("https://", "http://")):
                problems.append(f"{did}: file {f.get('name')} has no http(s) url")
    for lid, lic in license_map.items():
        for field in REQUIRED_LICENSE_FIELDS:
            if field not in lic:
                problems.append(f"license {lid}: missing field {field}")
        if not isinstance(lic.get("academic_research_allowed"), bool):
            problems.append(f"license {lid}: academic_research_allowed must be bool")
        if lic.get("requires_application") and lic.get("academic_research_allowed") is False:
            problems.append(f"license {lid}: inconsistent access flags")
    return problems


def check_fetch_allowed(dataset: dict, lic: dict, academic_research: bool) -> str:
    """Returns an error message or '' when fetch may proceed."""
    did = dataset.get("id", "?")
    if dataset.get("requires_application") or lic.get("requires_application"):
        return (
            f"{did}: manual authorization is required (application/registration via the official "
            f"channel). Automatic download refused; see {dataset.get('official_page')}"
        )
    mode = dataset.get("access_mode")
    if mode != "academic_direct_download":
        return f"{did}: access_mode '{mode}' does not allow automatic download"
    if not lic.get("academic_research_allowed"):
        return f"{did}: license does not allow academic research use"
    if not academic_research:
        return (
            f"{did}: academic research use only (non-commercial, local). "
            "Re-run with --academic-research to confirm this use."
        )
    if not dataset.get("files"):
        return f"{did}: no downloadable files registered"
    return ""


def _clean_partial_or_restart(dest: Path, expected_bytes: int | None) -> Path:
    part = dest.with_name(dest.name + ".part")
    if expected_bytes and part.exists() and part.stat().st_size > expected_bytes:
        part.unlink()
    return part


def download_file(url: str, dest: Path, expected_bytes: int | None, retries: int = 3) -> dict:
    """Resumable download; returns {sha256, bytes, resumed}. Idempotent when complete."""
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and (expected_bytes is None or dest.stat().st_size == expected_bytes):
        return {"sha256": sha256_file(dest), "bytes": dest.stat().st_size, "resumed": True,
                "already_complete": True}
    part = _clean_partial_or_restart(dest, expected_bytes)
    last_error: Exception | None = None
    for attempt in range(retries):
        try:
            offset = part.stat().st_size if part.exists() else 0
            headers = {"User-Agent": "OCRPro-dataset-manager/1.0 (academic research)"}
            if offset > 0:
                headers["Range"] = f"bytes={offset}-"
            request = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(request, timeout=90) as response:
                status = getattr(response, "status", response.getcode())
                mode = "ab"
                if offset > 0 and status == 200:
                    mode = "wb"  # server ignored Range -> restart from zero
                with part.open(mode) as handle:
                    while True:
                        chunk = response.read(256 * 1024)
                        if not chunk:
                            break
                        handle.write(chunk)
            if expected_bytes is not None and part.stat().st_size != expected_bytes:
                raise IOError(
                    f"size mismatch for {dest.name}: got {part.stat().st_size}, expected {expected_bytes}"
                )
            part.replace(dest)
            return {"sha256": sha256_file(dest), "bytes": dest.stat().st_size,
                    "resumed": offset > 0, "already_complete": False}
        except Exception as exc:  # network errors -> bounded retry, resume from .part
            last_error = exc
            if attempt + 1 < retries:
                time.sleep(3 * (attempt + 1))
    raise RuntimeError(f"download failed after {retries} attempts: {last_error}")


def load_state(state_path: Path) -> dict:
    if state_path.is_file():
        data = load_yaml(state_path)
        if isinstance(data, dict):
            data.setdefault("downloads", [])
            data.setdefault("unpacked", [])
            return data
    return {"updated_at": now_iso(), "downloads": [], "unpacked": []}


def _upsert(entries: list[dict], key: dict, value: dict) -> None:
    for existing in entries:
        if all(existing.get(k) == v for k, v in key.items()):
            existing.update(value)
            return
    entry = dict(key)
    entry.update(value)
    entries.append(entry)


def fetch_dataset(registry: dict, licenses: dict, dataset_id: str, academic_research: bool,
                  workers: int, state_path: Path, download_root: Path) -> dict:
    dataset = next((d for d in registry.get("datasets", []) if d.get("id") == dataset_id), None)
    if dataset is None:
        raise SystemExit(f"unknown dataset id: {dataset_id}")
    lic = (licenses.get("licenses") or {}).get(dataset.get("license_id"), {})
    refusal = check_fetch_allowed(dataset, lic, academic_research)
    if refusal:
        raise SystemExit(refusal)

    state = load_state(state_path)
    target_dir = download_root / dataset_id

    def run(file_spec: dict):
        dest = target_dir / file_spec["name"]
        result = download_file(file_spec["url"], dest, file_spec.get("bytes"))
        return file_spec, dest, result

    failures: list[str] = []
    with ThreadPoolExecutor(max_workers=max(1, min(workers, len(dataset["files"])))) as pool:
        futures = {pool.submit(run, f): f for f in dataset["files"]}
        for future in as_completed(futures):
            spec = futures[future]
            try:
                file_spec, dest, result = future.result()
                _upsert(state["downloads"],
                        {"dataset": dataset_id, "file": file_spec["name"]},
                        {
                            "url": file_spec["url"],
                            "bytes": result["bytes"],
                            "expected_bytes": file_spec.get("bytes"),
                            "sha256": result["sha256"],
                            "sha256_source": "computed_on_download",
                            "split": file_spec.get("split", ""),
                            "path": str(dest.relative_to(download_root.parent.parent))
                            if dest.is_relative_to(download_root.parent.parent) else str(dest),
                            "downloaded_at": now_iso(),
                            "license_id": dataset.get("license_id"),
                        })
                state["updated_at"] = now_iso()
                write_yaml(state_path, state)
                print(f"OK {dataset_id}/{file_spec['name']}: {result['bytes']} bytes sha256={result['sha256'][:16]}...")
            except Exception as exc:
                failures.append(f"{spec['name']}: {exc}")
                print(f"FAIL {dataset_id}/{spec['name']}: {exc}", file=sys.stderr)
    return {"dataset": dataset_id, "failures": failures, "files": len(dataset["files"])}


def safe_extract_zip(archive: Path, dest: Path) -> int:
    dest = dest.resolve()
    dest.mkdir(parents=True, exist_ok=True)
    count = 0
    with zipfile.ZipFile(archive) as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            name = info.filename.replace("\\", "/")
            parts = Path(name).parts
            if name.startswith("/") or ".." in parts or re.match(r"^[A-Za-z]:", name):
                raise ValueError(f"unsafe zip member path: {info.filename}")
            target = (dest / name).resolve()
            if not target.is_relative_to(dest):
                raise ValueError(f"zip member escapes destination: {info.filename}")
            target.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(info) as src, target.open("wb") as out:
                out.write(src.read())
            count += 1
    return count


def unpack_dataset(registry: dict, dataset_id: str, state_path: Path,
                   download_root: Path, raw_root: Path) -> dict:
    dataset = next((d for d in registry.get("datasets", []) if d.get("id") == dataset_id), None)
    if dataset is None:
        raise SystemExit(f"unknown dataset id: {dataset_id}")
    state = load_state(state_path)
    download_dir = download_root / dataset_id
    raw_dir = raw_root / dataset_id / str(dataset.get("version", "v1"))
    marker_dir = raw_dir / ".unpacked"
    total_files = 0
    for file_spec in dataset.get("files", []):
        archive = download_dir / file_spec["name"]
        if not archive.is_file():
            print(f"SKIP not downloaded: {file_spec['name']}")
            continue
        split = str(file_spec.get("split") or "unspecified")
        target_dir = raw_dir / split
        marker = marker_dir / (archive.name + ".unpacked")
        legacy_marker = raw_dir / (archive.name + ".unpacked")
        if marker.is_file() or legacy_marker.is_file():
            print(f"SKIP already unpacked: {archive.name}")
            continue
        extracted = safe_extract_zip(archive, target_dir)
        marker_dir.mkdir(parents=True, exist_ok=True)
        marker.write_text(now_iso() + "\n", encoding="utf-8")
        total_files += extracted
        print(f"UNPACKED {archive.name}: {extracted} files -> {target_dir}")
    bytes_total = sum(p.stat().st_size for p in raw_dir.rglob("*") if p.is_file())
    _upsert(state["unpacked"], {"dataset": dataset_id},
            {"dir": str(raw_dir), "files": total_files, "bytes": bytes_total,
             "unpacked_at": now_iso()})
    state["updated_at"] = now_iso()
    write_yaml(state_path, state)
    return {"dataset": dataset_id, "dir": str(raw_dir), "new_files": total_files}


def print_dataset_list(registry: dict, licenses: dict) -> None:
    license_map = licenses.get("licenses") or {}
    print(f"{'dataset':22} {'access':26} {'license':30} {'modality':14} files")
    for d in registry.get("datasets", []):
        lic = license_map.get(d.get("license_id"), {})
        print(f"{d.get('id', ''):22} {str(d.get('access_mode', '')):26} "
              f"{str(d.get('license_id', '')):30} {str(d.get('modality', '')):14} "
              f"{len(d.get('files') or [])}  weights_release={lic.get('model_weights_public_release', '?')}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="OCR Pro dataset registry / license gate / downloader")
    parser.add_argument("--registry", default=str(DEFAULT_REGISTRY))
    parser.add_argument("--licenses", default=str(DEFAULT_LICENSES))
    parser.add_argument("--state", default=str(DEFAULT_STATE))
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("list")
    sub.add_parser("validate")
    p_fetch = sub.add_parser("fetch")
    p_fetch.add_argument("--dataset", required=True)
    p_fetch.add_argument("--academic-research", action="store_true",
                         help="confirm non-commercial academic research use (data stays local)")
    p_fetch.add_argument("--workers", type=int, default=3)
    p_fetch.add_argument("--download-root", default=str(ROOT / "datasets" / "download"))
    p_unpack = sub.add_parser("unpack")
    p_unpack.add_argument("--dataset", required=True)
    p_unpack.add_argument("--download-root", default=str(ROOT / "datasets" / "download"))
    p_unpack.add_argument("--raw-root", default=str(ROOT / "datasets" / "raw"))
    args = parser.parse_args(argv)

    registry = load_yaml(Path(args.registry))
    licenses = load_yaml(Path(args.licenses))
    state_path = Path(args.state)

    if args.command == "list":
        print_dataset_list(registry, licenses)
        return 0
    if args.command == "validate":
        problems = validate_registry(registry, licenses)
        if problems:
            for p in problems:
                print("PROBLEM:", p)
            return 1
        print(f"registry ok: {len(registry.get('datasets', []))} datasets, "
              f"{len((licenses.get('licenses') or {}))} licenses")
        return 0
    if args.command == "fetch":
        result = fetch_dataset(registry, licenses, args.dataset, args.academic_research,
                               args.workers, state_path, Path(args.download_root))
        return 1 if result["failures"] else 0
    if args.command == "unpack":
        unpack_dataset(registry, args.dataset, state_path, Path(args.download_root),
                       Path(args.raw_root))
        return 0
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
