"""Torch dataset over the synthetic line manifest (CTC targets, PP-OCR normalization)."""

from __future__ import annotations

import json
from pathlib import Path

import numpy as np
import torch
from PIL import Image
from torch.utils.data import Dataset

from training.datasets.synthetic_lines import CHARS

CHAR_TO_INDEX = {ch: i + 1 for i, ch in enumerate(CHARS)}  # 0 = CTC blank
SPACE_INDEX = len(CHARS) + 1
NUM_CLASSES = len(CHARS) + 2


def encode_text(text: str) -> list[int]:
    indices = []
    for ch in text:
        if ch == " ":
            indices.append(SPACE_INDEX)
        elif ch in CHAR_TO_INDEX:
            indices.append(CHAR_TO_INDEX[ch])
        # Unknown characters are dropped; the manifest alphabet covers the corpus.
    return indices


def load_image(path: Path, target_h: int = 48, max_width: int | None = None) -> np.ndarray:
    """Loads a line image as NCHW float32 normalized like PP-OCR ((v/127.5)-1)."""
    img = Image.open(path).convert("RGB")
    new_w = img.width
    if img.height != target_h:
        new_w = max(8, int(round(img.width * target_h / img.height)))
    if max_width is not None and new_w > max_width:
        new_w = max_width
    if img.height != target_h or new_w != img.width:
        img = img.resize((new_w, target_h), Image.BICUBIC)
    arr = np.asarray(img, dtype=np.float32) / 127.5 - 1.0
    return np.transpose(arr, (2, 0, 1))


class LineDataset(Dataset):
    def __init__(self, root: Path, split: str, manifest: dict | None = None):
        self.root = Path(root)
        if manifest is None:
            manifest = json.loads((self.root / "manifest.json").read_text(encoding="utf-8"))
        self.samples = [s for s in manifest["samples"] if s["split"] == split]
        if not self.samples:
            raise ValueError(f"split '{split}' has no samples")

    def __len__(self) -> int:
        return len(self.samples)

    def __getitem__(self, index: int):
        sample = self.samples[index]
        image = load_image(self.root / sample["image"])
        target = encode_text(sample["text"])
        return torch.from_numpy(image), torch.tensor(target, dtype=torch.long), sample["text"]


def collate(batch):
    images, targets, texts = zip(*batch)
    max_w = max(img.shape[2] for img in images)
    max_w = ((max_w + 7) // 8) * 8  # keep the CNN width stride aligned
    # Pad with the paper-background value (+1.0 == white after (v/127.5)-1
    # normalization); zeros are mid-gray and create artificial dark strips when
    # batches mix line widths of very different lengths (zh-en mixed training).
    padded = torch.full((len(images), 3, images[0].shape[1], max_w), 1.0)
    for i, img in enumerate(images):
        padded[i, :, :, : img.shape[2]] = img
    lengths = torch.tensor([len(t) for t in targets], dtype=torch.long)
    flat = torch.cat(targets) if targets else torch.zeros(0, dtype=torch.long)
    return padded, flat, lengths, list(texts)
