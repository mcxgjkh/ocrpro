# 模型卡（MODEL_CARD）: stage4-hwdb2all-svtrlite v0.2.1

生成时间：2026-12-20T10:26:07+00:00 · Git commit `97d8750435cbdf1f78edbce4b0af20243dd8e8e4697efd02758c8e36564973a2` · **仅研究/实验状态**

## 基本信息

| 项 | 值 |
| --- | --- |
| 架构 | `svtr_lite`（代码 `training/models/`） |
| 参数量 | 1,755,745 |
| 输出类别数 | 4241 |
| 字符表 | classroom_notes v1.1（4239 字符，SHA-256 5da20da26272994b…） |
| Checkpoint SHA-256 | `960290e8bd24b95f5b8e34ff9eea4bf342ea0e23c4f365e0166d780a5ebe187a`（21168369 B） |
| ONNX | `d86634cce0bc1b883a72312fcdce1dcd9682378132309e2f5371cd23bab12cff` (7418687 B) |
| 训练数据 | casia-hwdb2.0@2.0, casia-hwdb2.1@2.1, casia-hwdb2.2@2.2 |
| 划分 | {'train': 35131, 'val': 3941, 'test': 9838}；泄漏审计 ok=True |
| 许可审查 | `weights_not_cleared`；允许公开发布权重：否 |
| 数据集许可 | CASIA-HWDB-ACADEMIC: model_weights_public_release=not_granted_pending_confirmation, commercial_allowed=False |

## 训练配置摘要

```json
{
 "arch": "svtr_lite",
 "unified_manifest": "datasets/converted/casia-hwdb2-all/splits",
 "line_max_width": 480,
 "samples_per_epoch": 12000,
 "epochs": 20,
 "batch_size": 32,
 "lr": 0.0003,
 "weight_decay": 0.0001,
 "lr_schedule": "cosine",
 "seed": 20261220
}
```

训练运行：epochs_run=4，耗时 994.92 s，设备 cpu。

## 评估结果

| split | samples | CER | line exact |
| --- | ---: | ---: | ---: |
| test | 9838 | 0.2928 | 0.0253 |

## 状态与限制

- 状态：experimental；未通过 `benchmark_verified`/`deployment_ready`（见 `MODEL_GATE_REPORT.md`）。
- 数据许可：CASIA-HWDB 仅学术研究使用，权重公开发布未获授权 → **不得公开发布该权重**，仅本地研究评估。
- 训练环境：Linux 云端 CPU，无 GPU；未做量化与真机部署验证。
- 训练集/测试集按书写者隔离；官方 test 集未参与训练或模型选择。

