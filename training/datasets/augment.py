"""Offline handwriting augmentation (stage 4 plan §4.3).

Light, structure-preserving transforms for line images: small rotation,
perspective jitter, mild blur, brightness/contrast shifts, Gaussian noise and
morphological stroke-width variation. Every augmentation records its parameters
and RNG seed so runs stay reproducible; destructive strength is capped so CJK
glyph structure, formulas and stroke shapes are not destroyed.

All transforms work on uint8 grayscale arrays (background 255, ink dark) which
is the storage convention of the converted datasets (GNT/DGRL) and rendered PNGs.
"""

from __future__ import annotations

import random
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageEnhance, ImageFilter


@dataclass
class AugmentParams:
    rotate_deg: float = 0.0
    perspective_jitter: float = 0.0
    blur_radius: float = 0.0
    brightness: float = 1.0
    contrast: float = 1.0
    noise_sigma: float = 0.0
    stroke_dilate: int = 0
    seed: int = 0

    def to_dict(self) -> dict:
        return {
            "rotate_deg": round(self.rotate_deg, 3),
            "perspective_jitter": round(self.perspective_jitter, 3),
            "blur_radius": round(self.blur_radius, 3),
            "brightness": round(self.brightness, 4),
            "contrast": round(self.contrast, 4),
            "noise_sigma": round(self.noise_sigma, 3),
            "stroke_dilate": self.stroke_dilate,
            "seed": self.seed,
        }


@dataclass
class AugmentConfig:
    """Probability/bound knobs; per-sample draws use a seeded RNG."""
    p_rotate: float = 0.5
    rotate_max_deg: float = 1.5
    p_perspective: float = 0.3
    perspective_max: float = 0.03
    p_blur: float = 0.3
    blur_max_radius: float = 1.0
    p_brightness: float = 0.5
    brightness_range: tuple[float, float] = (0.85, 1.1)
    p_contrast: float = 0.3
    contrast_range: tuple[float, float] = (0.85, 1.1)
    p_noise: float = 0.3
    noise_max_sigma: float = 6.0
    p_stroke: float = 0.2
    stroke_max_dilate: int = 1
    seed: int = 0

    def to_dict(self) -> dict:
        return {
            "p_rotate": self.p_rotate, "rotate_max_deg": self.rotate_max_deg,
            "p_perspective": self.p_perspective, "perspective_max": self.perspective_max,
            "p_blur": self.p_blur, "blur_max_radius": self.blur_max_radius,
            "p_brightness": self.p_brightness, "brightness_range": list(self.brightness_range),
            "p_contrast": self.p_contrast, "contrast_range": list(self.contrast_range),
            "p_noise": self.p_noise, "noise_max_sigma": self.noise_max_sigma,
            "p_stroke": self.p_stroke, "stroke_max_dilate": self.stroke_max_dilate,
            "seed": self.seed,
        }


def _perspective_points(width: int, height: int, jitter: float) -> list:
    j = lambda: jitter * random.uniform(-1.0, 1.0)
    return [
        (j(), j()), (width + j(), j()),
        (width + j(), height + j()), (j(), height + j()),
    ]


def augment_gray(image: np.ndarray, config: AugmentConfig,
                 rng_seed: int | None = None) -> tuple[np.ndarray, AugmentParams]:
    """Applies light augmentation to a H×W uint8 grayscale array.

    Returns (augmented, params) where params records every drawn value plus the
    effective seed (for reproducibility/logging).
    """
    rng = random.Random(rng_seed if rng_seed is not None else config.seed)
    params = AugmentParams(seed=rng_seed if rng_seed is not None else config.seed)
    img = Image.fromarray(image, mode="L")
    width, height = img.size

    if rng.random() < config.p_rotate:
        deg = rng.uniform(-config.rotate_max_deg, config.rotate_max_deg)
        params.rotate_deg = deg
        img = img.rotate(deg, resample=Image.BICUBIC, fillcolor=255)

    if rng.random() < config.p_perspective:
        jitter = rng.uniform(0.2, 1.0) * config.perspective_max
        params.perspective_jitter = jitter
        coeffs = _find_coeffs(_perspective_points(width, height, jitter * min(width, height)))
        if coeffs is not None:
            img = img.transform((width, height), Image.PERSPECTIVE, coeffs,
                                resample=Image.BICUBIC, fillcolor=255)

    if rng.random() < config.p_blur:
        radius = rng.uniform(0.2, config.blur_max_radius)
        params.blur_radius = radius
        img = img.filter(ImageFilter.GaussianBlur(radius))

    if rng.random() < config.p_brightness:
        factor = rng.uniform(*config.brightness_range)
        params.brightness = factor
        img = ImageEnhance.Brightness(img).enhance(factor)

    if rng.random() < config.p_contrast:
        factor = rng.uniform(*config.contrast_range)
        params.contrast = factor
        img = ImageEnhance.Contrast(img).enhance(factor)

    if rng.random() < config.p_stroke and config.stroke_max_dilate > 0:
        dilate = rng.randint(1, config.stroke_max_dilate)
        params.stroke_dilate = dilate
        img = img.filter(ImageFilter.MaxFilter(2 * dilate + 1))

    arr = np.asarray(img, dtype=np.float32)
    if rng.random() < config.p_noise:
        sigma = rng.uniform(0.2, config.noise_max_sigma)
        params.noise_sigma = sigma
        noise = np.random.default_rng(rng.randrange(2**32)).normal(0.0, sigma, arr.shape)
        arr = np.clip(arr + noise, 0.0, 255.0)

    return arr.astype(np.uint8), params


def _find_coeffs(target: list) -> list | None:
    """Computes PIL perspective coefficients mapping unit square to `target` quad."""
    try:
        matrix = []
        for (tx, ty), (x, y) in zip(target, [(0, 0), (1, 0), (1, 1), (0, 1)]):
            matrix.append([x, y, 1, 0, 0, 0, -x * tx, -y * tx])
            matrix.append([0, 0, 0, x, y, 1, -x * ty, -y * ty])
        import numpy as np
        a = np.array(matrix, dtype=np.float64)
        b = np.array([c for point in target for c in point], dtype=np.float64)
        coeffs = np.linalg.solve(a, b)
        return coeffs.tolist()
    except Exception:
        return None
