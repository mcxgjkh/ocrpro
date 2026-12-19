"""Compact CRNN-style CTC recognizer used for the project's own training experiments.

The network is intentionally small (about 1.5M parameters) so that a full
pretrain -> finetune cycle runs on CPU. It consumes the same tensor layout as the
PP-OCR ONNX models used in production: NCHW float input normalized to [-1, 1] with
height 48, and emits [N, T, C] logits over `blank + characters + space`.
"""

from __future__ import annotations

import torch
import torch.nn as nn


class ConvBlock(nn.Sequential):
    def __init__(self, in_ch: int, out_ch: int, pool: tuple[int, int] | None = None):
        layers: list[nn.Module] = [
            nn.Conv2d(in_ch, out_ch, 3, padding=1, bias=False),
            nn.BatchNorm2d(out_ch),
            nn.ReLU(inplace=True),
        ]
        if pool is not None:
            layers.append(nn.MaxPool2d(pool))
        super().__init__(*layers)


class CtcCrnn(nn.Module):
    """CNN backbone (height 48 -> 1) + BiLSTM + linear CTC head."""

    def __init__(self, num_classes: int, hidden: int = 192):
        super().__init__()
        self.num_classes = num_classes
        self.backbone = nn.Sequential(
            ConvBlock(3, 32, (2, 2)),      # 24 x W/2
            ConvBlock(32, 64, (2, 2)),     # 12 x W/4
            ConvBlock(64, 128, (2, 1)),    # 6  x W/4
            ConvBlock(128, 192, (2, 1)),   # 3  x W/4
            ConvBlock(192, 256, (3, 1)),   # 1  x W/4
        )
        self.rnn = nn.LSTM(256, hidden, num_layers=2, bidirectional=True, batch_first=True)
        self.head = nn.Linear(hidden * 2, num_classes)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        feat = self.backbone(x)                 # [N, C, 1, W']
        feat = feat.squeeze(2).permute(0, 2, 1)  # [N, T, C]
        seq, _ = self.rnn(feat)
        return self.head(seq)                   # [N, T, num_classes]

    def freeze_backbone(self, freeze: bool = True) -> None:
        for param in self.backbone.parameters():
            param.requires_grad = not freeze


def count_parameters(model: nn.Module) -> int:
    return sum(p.numel() for p in model.parameters())
