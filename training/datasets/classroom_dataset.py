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
from pathlib import Path

import torch
from torch.utils.data import Dataset

from training.datasets.torch_dataset import load_image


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
                 max_samples: int | None = None):
        self.manifest_path = Path(manifest_path)
        self.charset = charset
        self.root = Path(images_root) if images_root else self.manifest_path.parent
        self.max_width = max_width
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
        image = load_image(self.root / sample["image_path"], target_h=48, max_width=self.max_width)
        target, _ = self.charset.encode(sample.get("text", ""))
        return (torch.from_numpy(image), torch.tensor(target, dtype=torch.long),
                sample.get("text", ""))
