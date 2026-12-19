#!/usr/bin/env python3
"""Download and install a registered model package (wheel) with SHA-256 verification.

Installs into the same layout the C++ ModelStore and Windows ModelDownloadService use:

    <root>/<Category>/<model_id>/<version>/<file>
    <root>/<Category>/<model_id>/CURRENT
    <root>/<Category>/<model_id>/HISTORY

Model binaries are never committed to the repository. The registry SHA-256 values are
the trust anchor; any mismatch aborts the install and leaves no unverified file.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REGISTRY_PATH = ROOT / "ml" / "models" / "model_registry.json"
PYPI_PROJECT = "rapidocr-onnxruntime"
PYPI_VERSION = "1.4.4"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def load_registry(path: Path = REGISTRY_PATH) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def find_model(registry: dict, model_id: str) -> dict:
    for m in registry.get("models", []):
        if m.get("id") == model_id:
            return m
    raise KeyError(f"model not found in registry: {model_id}")


def _activate(base: Path, version: str) -> None:
    current_file = base / "CURRENT"
    if current_file.exists():
        current = current_file.read_text(encoding="utf-8").strip()
        if current and current != version:
            with open(base / "HISTORY", "a", encoding="utf-8") as fh:
                fh.write(current + "\n")
    current_file.write_text(version + "\n", encoding="utf-8")


def install_from_wheel(wheel_path: Path, model: dict, models_root: Path) -> dict:
    """Extract registered files from a wheel, verify SHA-256, install and activate."""
    if model.get("license_checked") is not True:
        raise ValueError("model license_checked is false; refusing to install")
    files = model.get("files", [])
    if not files:
        raise ValueError("model has no registered files")
    base = models_root / (model.get("category") or "General") / model["id"]
    target = base / model["version"]
    target.mkdir(parents=True, exist_ok=True)
    installed = []
    try:
        with zipfile.ZipFile(wheel_path) as zf:
            names = zf.namelist()
            for spec in files:
                name = spec["name"]
                matches = [n for n in names if n.endswith("/" + name) or n == name]
                if not matches:
                    raise FileNotFoundError(f"{name} not found in wheel")
                part = target / (name + ".part")
                with zf.open(matches[0]) as src, open(part, "wb") as dst:
                    shutil.copyfileobj(src, dst)
                actual = sha256_file(part)
                if actual.lower() != spec["sha256"].lower():
                    part.unlink(missing_ok=True)
                    raise ValueError(f"sha256 mismatch for {name}")
                os.replace(part, target / name)
                installed.append({"name": name, "sha256": actual,
                                  "size_bytes": (target / name).stat().st_size})
    except Exception:
        # Never leave an unverified/partial version directory behind.
        if target.exists() and not (base / "CURRENT").exists():
            shutil.rmtree(target, ignore_errors=True)
        raise
    _activate(base, model["version"])
    return {"model_id": model["id"], "version": model["version"],
            "installed": installed, "path": str(target)}


def download_wheel(project: str = PYPI_PROJECT, version: str = PYPI_VERSION,
                   dest_dir: Path | None = None) -> Path:
    api = f"https://pypi.org/pypi/{project}/{version}/json"
    with urllib.request.urlopen(api, timeout=30) as resp:
        data = json.load(resp)
    urls = data.get("urls", [])
    wheel = next((u for u in urls if u["filename"].endswith(".whl")), None)
    if wheel is None:
        raise RuntimeError("no wheel found on PyPI")
    dest = (dest_dir or Path(tempfile.gettempdir())) / wheel["filename"]
    if not dest.exists() or sha256_file(dest) != wheel.get("digests", {}).get("sha256"):
        req = urllib.request.Request(wheel["url"], headers={"User-Agent": "OCRPro/0.1"})
        with urllib.request.urlopen(req, timeout=120) as src, open(dest, "wb") as dst:
            shutil.copyfileobj(src, dst)
    expected = wheel.get("digests", {}).get("sha256")
    if expected and sha256_file(dest) != expected:
        raise ValueError("downloaded wheel sha256 mismatch")
    return dest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default="rapidocr-ppocrv4-onnx")
    parser.add_argument("--out", default="OCRProData/Models")
    parser.add_argument("--wheel", help="use a local wheel instead of downloading")
    parser.add_argument("--registry", default=str(REGISTRY_PATH))
    args = parser.parse_args(argv)
    registry = load_registry(Path(args.registry))
    model = find_model(registry, args.model)
    try:
        if args.wheel:
            wheel = Path(args.wheel)
        else:
            wheel = download_wheel()
        result = install_from_wheel(wheel, model, Path(args.out))
    except Exception as exc:
        print(f"install failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
