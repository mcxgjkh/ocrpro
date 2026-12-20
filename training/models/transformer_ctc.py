"""CNN stem + Transformer encoder + CTC recognizer (stage 4 candidate architecture).

The convolutional stem maps a 48-px line to a column sequence (width / 4, 80 steps
for a 320-px line) with d_model features; a standard Transformer encoder (pre-norm,
GELU feed-forward) models long-range context along the writing direction and a linear
head emits CTC logits. No external weights are used.
"""

from __future__ import annotations

import torch
import torch.nn as nn


class TransformerCtc(nn.Module):
    def __init__(self, num_classes: int, d_model: int = 192, nhead: int = 4, num_layers: int = 2,
                 dim_feedforward: int = 384, dropout: float = 0.1, max_len: int = 512):
        super().__init__()
        self.num_classes = num_classes
        self.stem = nn.Sequential(
            nn.Conv2d(3, 64, 3, stride=(2, 2), padding=1, bias=False),
            nn.BatchNorm2d(64),
            nn.GELU(),
            nn.Conv2d(64, 128, 3, stride=(2, 1), padding=1, bias=False),
            nn.BatchNorm2d(128),
            nn.GELU(),
            nn.Conv2d(128, 192, 3, stride=(2, 1), padding=1, bias=False),
            nn.BatchNorm2d(192),
            nn.GELU(),
            nn.Conv2d(192, d_model, 3, stride=(1, 2), padding=1, bias=False),
            nn.BatchNorm2d(d_model),
            nn.GELU(),
        )
        self.pos_embedding = nn.Parameter(torch.randn(1, max_len, d_model) * 0.02)
        layer = nn.TransformerEncoderLayer(
            d_model=d_model, nhead=nhead, dim_feedforward=dim_feedforward, dropout=dropout,
            activation="gelu", batch_first=True, norm_first=True,
        )
        self.encoder = nn.TransformerEncoder(layer, num_layers=num_layers, enable_nested_tensor=False)
        self.norm = nn.LayerNorm(d_model)
        self.head = nn.Linear(d_model, num_classes)
        self.max_len = max_len

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        feat = self.stem(x)                 # N, d, H', W/4
        tokens = feat.mean(dim=2).transpose(1, 2)   # N, T, d
        if tokens.shape[1] > self.max_len:
            raise ValueError(f"sequence length {tokens.shape[1]} exceeds max_len {self.max_len}")
        tokens = tokens + self.pos_embedding[:, :tokens.shape[1]]
        encoded = self.encoder(tokens)
        return self.head(self.norm(encoded))        # N, T, classes

    def freeze_backbone(self, freeze: bool = True) -> None:
        for name, param in self.named_parameters():
            param.requires_grad = (not freeze) or name.startswith("head")


def count_parameters(model: nn.Module) -> int:
    return sum(p.numel() for p in model.parameters())
