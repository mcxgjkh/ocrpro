"""Recognition model architectures for controlled comparison (stage 4)."""

from __future__ import annotations

from training.models.ctc_crnn import CtcCrnn, count_parameters as crnn_count_parameters
from training.models.svtr import (SvtrLiteCtc, SvtrTinyCtc,
                                  count_parameters as svtr_count_parameters)
from training.models.transformer_ctc import (TransformerCtc,
                                             count_parameters as transformer_count_parameters)

ARCHITECTURES = ("crnn", "svtr", "svtr_lite", "transformer_ctc")


def build_model(arch: str, num_classes: int, hidden: int = 192):
    name = (arch or "crnn").lower()
    if name == "crnn":
        return CtcCrnn(num_classes, hidden=hidden)
    if name == "svtr":
        return SvtrTinyCtc(num_classes)
    if name == "svtr_lite":
        return SvtrLiteCtc(num_classes)
    if name == "transformer_ctc":
        return TransformerCtc(num_classes)
    raise ValueError(f"unknown architecture: {arch} (choose from {', '.join(ARCHITECTURES)})")


def count_parameters(model) -> int:
    return sum(p.numel() for p in model.parameters())
