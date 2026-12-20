# 模型卡（MODEL_CARD）: stage5-iam-en-svtrlite v0.1.0

生成时间：2026-12-20T13:41:18+00:00 · Git commit `da8a29df21d3e676c96440437be8d41e239a854cb742054f6bade59114783fd8` · **仅研究/实验状态**

## 基本信息

| 项 | 值 |
| --- | --- |
| 架构 | `svtr_lite`（代码 `training/models/`） |
| 参数量 | 1,755,745 |
| 输出类别数 | 4241 |
| 字符表 | classroom_notes v1.1（4239 字符，SHA-256 5da20da26272994b…） |
| Checkpoint SHA-256 | `96e6b6006f02368a407b4bb98a2d0fa4319cc224a136367bcc54bb193dc95211`（21168241 B） |
| ONNX | `f813a343c09c896222aa1245c2eb03296215ea432924764c4b0ba770d9d6b8fb` (7418685 B) |
| 训练数据 | n/a |
| 划分 | n/a；泄漏审计 ok=n/a |
| 许可审查 | `weights_not_cleared`；允许公开发布权重：否 |

## 训练配置摘要

```json
{
 "arch": "svtr_lite",
 "unified_manifest": "datasets/converted/iam-line-teklia/1.0",
 "line_max_width": 1024,
 "samples_per_epoch": 0,
 "epochs": 10,
 "batch_size": 24,
 "lr": 0.001,
 "weight_decay": 0.0001,
 "lr_schedule": "cosine",
 "seed": 20261221
}
```

训练运行：epochs_run=10，耗时 2448.44 s，设备 cpu。

## 评估结果

| split | samples | CER | line exact |
| --- | ---: | ---: | ---: |
| test | 2915 | 0.374 | 0.0007 |

## 状态与限制

- 状态：experimental；未通过 `benchmark_verified`/`deployment_ready`（见 `MODEL_GATE_REPORT.md`）。
- 数据许可：CASIA-HWDB 仅学术研究使用，权重公开发布未获授权 → **不得公开发布该权重**，仅本地研究评估。
- 训练环境：Linux 云端 CPU，无 GPU；未做量化与真机部署验证。
- 训练集/测试集按书写者隔离；官方 test 集未参与训练或模型选择。

