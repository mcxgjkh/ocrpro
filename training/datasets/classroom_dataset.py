"""Unified JSONL dataset loader and versioned charset for stage-4 training.

Works on manifests produced by tools/convert_casia.py (converted HWDB lines/chars):
each line is a JSON object with the unified 16 fields (see tools/datasets/schema.py).
Images load as 3-channel 48-px-high tensors normalized to [-1, 1] with an optional
max width cap; targets are encoded with a versioned character set JSON where
0 = blank, 1..N = characters, N+1 = space, N+2 classes in total.

Unknown characters are never silently dropped: `Charset.encode` returns them and
`UnifiedLineDataset` refuses manifests containing characters outside the charset
(raising with the count) so preprocessing must update the charset explicitly.
"""

from __future__ import annotations

import json
import struct
from pathlib import Path

import numpy as np
import torch
from torch.utils.data import Dataset

from training.datasets.augment import AugmentConfig, augment_gray
from training.datasets.torch_dataset import load_image


def _read_gnt_record(path: Path, offset: int) -> tuple[int, int, bytes]:
    """Reads one GNT record at `offset`: returns (width, height, bitmap)."""
    with path.open("rb") as handle:
        handle.seek(offset)
        header = handle.read(4)
        if len(header) != 4:
            raise ValueError(f"{path.name}: truncated GNT record at offset {offset}")
        size = struct.unpack("<I", header)[0]
        body = handle.read(size - 4)
        if len(body) != size - 4:
            raise ValueError(f"{path.name}: truncated GNT record at offset {offset}")
        width, height = struct.unpack("<HH", body[2:6])
        bitmap = body[6:]
        if len(bitmap) != width * height:
            raise ValueError(f"{path.name}: bad bitmap size at offset {offset}")
    return width, height, bitmap


def _gnt_record_to_image(width: int, height: int, bitmap: bytes, max_width: int | None) -> np.ndarray:
    """Converts a GNT grayscale bitmap (0..254 ink, 255 paper) to a 48-px NCHW tensor array."""
    from PIL import Image

    img = Image.frombytes("L", (width, height), bitmap)
    target_h = 48
    if img.height != target_h:
        new_w = max(8, int(round(img.width * target_h / img.height)))
        if max_width is not None and new_w > max_width:
            new_w = max_width
        img = img.resize((new_w, target_h), Image.BICUBIC)
    arr = np.asarray(img, dtype=np.float32) / 127.5 - 1.0
    return np.repeat(arr[None, :, :], 3, axis=0)  # replicate gray to 3 channels


def resolve_manifest(base_dir: str | Path, split: str) -> Path:
    """Resolves a split manifest under `base_dir`: `{split}.jsonl` or `{split}/manifest.jsonl`."""
    base = Path(base_dir)
    for candidate in (base / f"{split}.jsonl", base / split / "manifest.jsonl"):
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"no manifest for split '{split}' under {base} "
                            "(looked for {split}.jsonl and {split}/manifest.jsonl)")


class Charset:
    def __init__(self, data: dict, path: str = ""):
        self.path = path
        self.name = data.get("name", "unknown")
        self.version = str(data.get("version", "0"))
        self.characters = str(data["characters"])
        self.char_to_index = {ch: i + 1 for i, ch in enumerate(self.characters)}
        self.space_index = len(self.characters) + 1
        self.num_classes = len(self.characters) + 2
        self.index_to_char = [""] + list(self.characters) + [" "]

    @classmethod
    def load(cls, path: str | Path) -> "Charset":
        p = Path(path)
        return cls(json.loads(p.read_text(encoding="utf-8")), str(p))

    def encode(self, text: str) -> tuple[list[int], list[str]]:
        indices: list[int] = []
        unknown: list[str] = []
        for ch in text:
            if ch == " ":
                indices.append(self.space_index)
            elif ch in self.char_to_index:
                indices.append(self.char_to_index[ch])
            else:
                unknown.append(ch)
        return indices, unknown


class UnifiedLineDataset(Dataset):
    def __init__(self, manifest_path: str | Path, charset: Charset,
                 images_root: str | Path | None = None, max_width: int | None = 640,
                 max_samples: int | None = None, augment_config: dict | None = None):
        self.manifest_path = Path(manifest_path)
        self.charset = charset
        self.root = Path(images_root) if images_root else self.manifest_path.parent
        self.max_width = max_width
        # Augmentation applies only to this dataset instance (used for the train
        # split); val/test datasets are constructed without it. The config dict
        # (including the seed) is stored so runs stay reproducible and loggable.
        self.augment_config = AugmentConfig(**augment_config) if augment_config else None
        self.samples: list[dict] = []
        if not self.manifest_path.is_file():
            raise FileNotFoundError(f"manifest not found: {self.manifest_path}")
        unknown_examples: list[str] = []
        unknown_samples = 0
        with self.manifest_path.open("r", encoding="utf-8") as handle:
            for line in handle:
                if not line.strip():
                    continue
                sample = json.loads(line)
                self.samples.append(sample)
                if max_samples is not None and len(self.samples) >= max_samples:
                    break
        for sample in self.samples:
            _, unknown = charset.encode(sample.get("text", ""))
            if unknown:
                unknown_samples += 1
                if len(unknown_examples) < 10:
                    unknown_examples.extend(unknown)
        if unknown_samples:
            raise ValueError(
                f"{self.manifest_path.name}: {unknown_samples} sample(s) contain characters outside "
                f"charset '{charset.name}@{charset.version}' (examples: {sorted(set(unknown_examples))[:10]}); "
                "rebuild the charset instead of silently dropping characters"
            )

    def __len__(self) -> int:
        return len(self.samples)

    def __getitem__(self, index: int):
        sample = self.samples[index]
        if sample.get("image_format") == "gnt":
            # Lazy reference into a raw CASIA GNT file (converted manifest keeps the
            # original format; bitmaps are decoded on demand).
            width, height, bitmap = _read_gnt_record(Path(sample["image_path"]),
                                                     int(sample["image_offset"]))
            gray = np.frombuffer(bitmap, dtype=np.uint8).reshape(height, width)
            if self.augment_config is not None:
                gray, _ = augment_gray(gray, self.augment_config,
                                       rng_seed=(self.augment_config.seed + index))
            image = _gnt_record_to_image(width, height, gray.tobytes(), self.max_width)
        else:
            image = load_image(self.root / sample["image_path"], target_h=48,
                               max_width=self.max_width)
            if self.augment_config is not None:
                gray = np.transpose(image, (1, 2, 0))[:, :, 0]
                gray = ((gray + 1.0) * 127.5).clip(0, 255).astype(np.uint8)
                gray, _ = augment_gray(gray, self.augment_config,
                                       rng_seed=(self.augment_config.seed + index))
                image = np.repeat(gray[None, :, :], 3, axis=0).astype(np.float32) / 127.5 - 1.0
        target, _ = self.charset.encode(sample.get("text", ""))
        return (torch.from_numpy(image), torch.tensor(target, dtype=torch.long),
                sample.get("text", ""))
