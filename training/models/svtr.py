"""SVTR-style CTC recognizer (stage 4 candidate architecture).

A compact SVTR-inspired network for CPU experiments: convolutional patch stem,
multi-stage downsampling (stride 8 in both axes -> 6 x W/8 tokens for 48-px lines),
and mixing blocks combining depthwise local convolution, a global-context gate
(SE-style channel mixing over the whole feature map) and a channel MLP. The final
1x1 linear head predicts classes for every spatial position; the [H', W'] grid is
flattened row-major into a CTC sequence (240 steps for a 320-px line).

This is a simplified SVTR-style implementation written for controlled comparison,
not a port of any official weights.
"""

from __future__ import annotations

import torch
import torch.nn as nn


class LayerNorm2d(nn.Module):
    def __init__(self, channels: int, eps: float = 1e-6):
        super().__init__()
        self.weight = nn.Parameter(torch.ones(channels))
        self.bias = nn.Parameter(torch.zeros(channels))
        self.eps = eps

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        mean = x.mean(1, keepdim=True)
        var = (x - mean).pow(2).mean(1, keepdim=True)
        normed = (x - mean) / torch.sqrt(var + self.eps)
        return self.weight[None, :, None, None] * normed + self.bias[None, :, None, None]


class SVTRBlock(nn.Module):
    def __init__(self, channels: int, expansion: int = 2):
        super().__init__()
        self.norm1 = LayerNorm2d(channels)
        self.local = nn.Sequential(
            nn.Conv2d(channels, channels, 3, padding=1, groups=channels),
            nn.Conv2d(channels, channels, 1),
            nn.GELU(),
        )
        hidden = max(8, channels // 4)
        self.gate = nn.Sequential(
            nn.AdaptiveAvgPool2d(1),
            nn.Conv2d(channels, hidden, 1),
            nn.SiLU(),
            nn.Conv2d(hidden, channels, 1),
            nn.Sigmoid(),
        )
        self.norm2 = LayerNorm2d(channels)
        self.mlp = nn.Sequential(
            nn.Conv2d(channels, channels * expansion, 1),
            nn.GELU(),
            nn.Conv2d(channels * expansion, channels, 1),
        )

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        x = x + self.local(self.norm1(x))
        x = x + x * self.gate(x)
        x = x + self.mlp(self.norm2(x))
        return x


def _downsample(in_ch: int, out_ch: int) -> nn.Sequential:
    return nn.Sequential(
        nn.Conv2d(in_ch, out_ch, 3, stride=2, padding=1, bias=False),
        nn.BatchNorm2d(out_ch),
        nn.GELU(),
    )


class SvtrTinyCtc(nn.Module):
    def __init__(self, num_classes: int, stem_channels: int = 64, embed_dim: int = 192,
                 depths: tuple[int, int, int] = (1, 2, 2)):
        super().__init__()
        self.num_classes = num_classes
        self.stem = nn.Sequential(
            nn.Conv2d(3, stem_channels, 3, stride=2, padding=1, bias=False),
            nn.BatchNorm2d(stem_channels),
            nn.GELU(),
            nn.Conv2d(stem_channels, stem_channels, 3, padding=1, bias=False),
            nn.BatchNorm2d(stem_channels),
            nn.GELU(),
        )
        self.stage1 = nn.Sequential(*[SVTRBlock(stem_channels) for _ in range(depths[0])])
        self.down1 = _downsample(stem_channels, 128)
        self.stage2 = nn.Sequential(*[SVTRBlock(128) for _ in range(depths[1])])
        self.down2 = _downsample(128, embed_dim)
        self.stage3 = nn.Sequential(*[SVTRBlock(embed_dim) for _ in range(depths[2])])
        self.norm = nn.LayerNorm(embed_dim)
        self.head = nn.Linear(embed_dim, num_classes)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        feat = self.stem(x)          # H/2,  W/2
        feat = self.stage1(feat)
        feat = self.down1(feat)      # H/4,  W/4
        feat = self.stage2(feat)
        feat = self.down2(feat)      # H/8,  W/8
        feat = self.stage3(feat)
        tokens = feat.permute(0, 2, 3, 1)   # N, H', W', C
        tokens = self.norm(tokens)
        logits = self.head(tokens)          # N, H', W', classes
        n, h, w, c = logits.shape
        return logits.reshape(n, h * w, c)

    def freeze_backbone(self, freeze: bool = True) -> None:
        for name, param in self.named_parameters():
            param.requires_grad = (not freeze) or name.startswith("head")


def count_parameters(model: nn.Module) -> int:
    return sum(p.numel() for p in model.parameters())


class SvtrLiteCtc(nn.Module):
    """Lighter SVTR-style variant (stage 4 v2): two stride-2 stem convolutions,
    one stage at H/4, then two downsampling stages ending at H/16 x W/8
    (48x320 -> 3x40 = 120 CTC steps). Replaces the costly 64->64 stride-1 stem
    convolution of SvtrTinyCtc to cut CPU training cost while keeping the same
    local/global/MLP mixing blocks.
    """

    def __init__(self, num_classes: int, depths: tuple[int, int, int] = (1, 2, 2)):
        super().__init__()
        self.num_classes = num_classes
        self.stem = nn.Sequential(
            nn.Conv2d(3, 32, 3, stride=2, padding=1, bias=False),
            nn.BatchNorm2d(32),
            nn.GELU(),
            nn.Conv2d(32, 64, 3, stride=2, padding=1, bias=False),
            nn.BatchNorm2d(64),
            nn.GELU(),
        )
        self.stage1 = nn.Sequential(*[SVTRBlock(64) for _ in range(depths[0])])
        self.down1 = _downsample(64, 128)
        self.stage2 = nn.Sequential(*[SVTRBlock(128) for _ in range(depths[1])])
        self.down2 = nn.Sequential(
            nn.Conv2d(128, 192, 3, stride=(2, 1), padding=1, bias=False),
            nn.BatchNorm2d(192),
            nn.GELU(),
        )
        self.stage3 = nn.Sequential(*[SVTRBlock(192) for _ in range(depths[2])])
        self.norm = nn.LayerNorm(192)
        self.head = nn.Linear(192, num_classes)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        feat = self.stage3(self.down2(self.stage2(self.down1(self.stage1(self.stem(x))))))
        tokens = self.norm(feat.permute(0, 2, 3, 1))
        logits = self.head(tokens)
        n, h, w, c = logits.shape
        return logits.reshape(n, h * w, c)

    def freeze_backbone(self, freeze: bool = True) -> None:
        for name, param in self.named_parameters():
            param.requires_grad = (not freeze) or name.startswith("head")


def count_lite_parameters(model: nn.Module) -> int:
    return sum(p.numel() for p in model.parameters())
