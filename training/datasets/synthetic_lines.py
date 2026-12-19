#!/usr/bin/env python3
"""Synthetic text-line rendering utilities for the recognition training pipeline.

Labels are generated from known strings rendered with open-licensed fonts
(Noto Serif CJK for the printed domain; Long Cang / Caveat / Patrick Hand for the
handwriting-style domain). This is SYNTHETIC data: it evaluates font/augmentation
generalisation in the training pipeline and must never be reported as real
handwriting recognition accuracy.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

# Character set: metadata lines = CHARS, model classes = blank + CHARS + space.
CHINESE_CHARS = (
    "的一是了我不人在他有这个上们来到时大地为子中你说生国年着就那和要她出也得里后自以会家可下而过天去"
    "能对小多然于心学么之都好看起发当没成只如事把还用第样道想作种开美总从无情己面最女但现前些所同日手"
    "又行意动方期它头经长儿回位分爱老因很给名法间斯知世什两次使身者被高已亲其进此话常与活正感"
)
LATIN = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
PUNCT = ".,:;!?+-=()/'\"%#"
CHARS: list[str] = []
for ch in CHINESE_CHARS + LATIN + PUNCT:
    if ch not in CHARS and ch not in (" ", "\n", "\t"):
        CHARS.append(ch)

ENGLISH_WORDS = [
    "force", "mass", "acceleration", "energy", "velocity", "momentum", "cell", "plant",
    "water", "light", "sound", "power", "system", "method", "result", "study", "note",
    "function", "limit", "value", "the", "and", "of", "in", "to", "with", "for", "is",
    "Newton", "Einstein", "value", "field", "charge", "current", "voltage", "circuit",
    "gravity", "motion", "friction", "pressure", "temperature", "reaction", "element",
]


def metadata_character() -> str:
    """PP-OCR style `character` metadata: one glyph per line (space appended by engine)."""
    return "\n".join(CHARS)


def num_classes() -> int:
    return len(CHARS) + 2  # blank + chars + space


def sample_text(rng: np.random.Generator, mode: str) -> str:
    if mode == "zh":
        n = int(rng.integers(4, 11))
        text = "".join(CHARS[int(rng.integers(0, len(CHINESE_CHARS)))] for _ in range(n))
        if rng.random() < 0.25:
            text += str(int(rng.integers(10, 999)))
        return text
    if mode == "en":
        words = [ENGLISH_WORDS[int(rng.integers(0, len(ENGLISH_WORDS)))] for _ in range(int(rng.integers(2, 5)))]
        text = " ".join(words)
        if rng.random() < 0.3:
            text = text.capitalize()
        return text
    # mixed
    zh_len = int(rng.integers(2, 5))
    zh = "".join(CHARS[int(rng.integers(0, len(CHINESE_CHARS)))] for _ in range(zh_len))
    word = ENGLISH_WORDS[int(rng.integers(0, len(ENGLISH_WORDS)))]
    num = str(int(rng.integers(1, 100)))
    sep = " " if rng.random() < 0.6 else ""
    return f"{zh}{sep}{word}{sep}{num}"


@dataclass(frozen=True)
class FontSpec:
    path: str
    index: int = 0
    label: str = ""
    handwriting: bool = False


def load_font(spec: FontSpec, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(spec.path, size=size, index=spec.index)


def _augment(image: Image.Image, rng: np.random.Generator) -> Image.Image:
    # Rotation / shear (handwriting slant and baseline wobble).
    angle = float(rng.uniform(-3.8, 3.8))
    shear = float(rng.uniform(-0.18, 0.18))
    w, h = image.size
    # Affine matrix for PIL: (a, b, c, d, e, f) maps output (x,y) -> input.
    image = image.transform((w, h), Image.AFFINE, (1, shear, -shear * h / 2, 0, 1, 0),
                            resample=Image.BICUBIC, fillcolor=(248, 248, 246))
    image = image.rotate(angle, resample=Image.BICUBIC, expand=True, fillcolor=(248, 248, 246))
    # Stroke thickness variation.
    pick = float(rng.random())
    if pick < 0.35:
        image = image.filter(ImageFilter.MaxFilter(3))  # thicker ink
    elif pick > 0.75:
        image = image.filter(ImageFilter.MinFilter(3))  # thinner ink
    if rng.random() < 0.5:
        image = image.filter(ImageFilter.GaussianBlur(radius=float(rng.uniform(0.3, 1.0))))
    arr = np.asarray(image).astype(np.float32)
    noise = rng.normal(0.0, float(rng.uniform(2.0, 9.0)), arr.shape[:2])
    arr += noise[..., None]
    arr = np.clip(arr, 0, 255).astype(np.uint8)
    return Image.fromarray(arr)


def _crop_and_normalize(image: Image.Image, target_h: int = 48) -> Image.Image:
    arr = np.asarray(image.convert("L"))
    ink = arr < 200
    if ink.any():
        ys, xs = np.where(ink)
        pad = 4
        x0, x1 = max(0, xs.min() - pad), min(arr.shape[1], xs.max() + pad + 1)
        y0, y1 = max(0, ys.min() - pad), min(arr.shape[0], ys.max() + pad + 1)
        image = image.crop((int(x0), int(y0), int(x1), int(y1)))
    w, h = image.size
    new_h = target_h
    new_w = max(8, int(round(w * new_h / max(1, h))))
    image = image.resize((new_w, new_h), Image.BICUBIC)
    # Width multiple of 8 for the CNN downsampling.
    canvas_w = max(32, ((new_w + 7) // 8) * 8)
    canvas = Image.new("RGB", (canvas_w, new_h), (255, 255, 255))
    canvas.paste(image.convert("RGB"), (0, 0))
    return canvas


def render_line(text: str, font_spec: FontSpec, rng: np.random.Generator | None = None,
                augment: bool = False, target_h: int = 48) -> Image.Image:
    if not text:
        raise ValueError("text must not be empty")
    size = int(rng.integers(30, 44)) if rng is not None else 36
    font = load_font(font_spec, size)
    if rng is not None and font_spec.handwriting:
        size = int(rng.integers(28, 46))
        font = load_font(font_spec, size)
    measure = ImageDraw.Draw(Image.new("L", (10, 10)))
    bbox = measure.textbbox((0, 0), text, font=font)
    width = max(32, bbox[2] - bbox[0] + 24)
    height = max(target_h, bbox[3] - bbox[1] + 20)
    background = (int(rng.integers(238, 255)) if rng is not None else 255,) * 3
    image = Image.new("RGB", (width, height), background)
    draw = ImageDraw.Draw(image)
    ink_value = int(rng.integers(0, 55)) if rng is not None else 0
    draw.text((12 - bbox[0], 10 - bbox[1]), text, font=font, fill=(ink_value,) * 3)
    if augment and rng is not None:
        image = _augment(image, rng)
    return _crop_and_normalize(image, target_h)


def unique_texts(rng: np.random.Generator, count: int, modes: Iterable[str], seen: set[str]) -> list[str]:
    modes = list(modes)
    texts: list[str] = []
    attempts = 0
    while len(texts) < count and attempts < count * 50:
        attempts += 1
        text = sample_text(rng, modes[int(rng.integers(0, len(modes)))])
        if text in seen or len(text) > 26:
            continue
        seen.add(text)
        texts.append(text)
    if len(texts) < count:
        raise RuntimeError(f"could only sample {len(texts)}/{count} unique texts")
    return texts
