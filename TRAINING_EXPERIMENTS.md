# 训练实验记录（TRAINING_EXPERIMENTS）

更新时间：2026-12-20 · 第四阶段 · 对应规划 §5（训练体系与候选模型对照）/ §13（文档要求）

本文件记录第四阶段新增的模型架构与对照实验。合成数据结果仅用于验证训练/导出链路与架构行为，**不得当作真实手写准确率**；真实手写数据结果见 §3（CASIA-HWDB 接入后回填）。

## 1. 候选架构（`training/models/`）

| 架构 ID | 实现 | 结构要点 | 参数量（classes=220） | 输入 48×320 输出步长 T |
| --- | --- | --- | ---: | ---: |
| `crnn`（基线） | `ctc_crnn.py::CtcCrnn` | 5 层 CNN + 2 层 BiLSTM(192×2) + Linear | 2,421,628 | 80（W/4） |
| `svtr` | `svtr.py::SvtrTinyCtc` | 卷积 patch stem + 3 阶段（64/128/192，各含 SVTR-style block：depthwise 局部卷积 + 全局上下文门控 + 通道 MLP）+ LayerNorm + 1×1 分类头；空间网格 [6, W/8] 行主序展平为 CTC 序列 | 999,052 | 240（6×W/8） |
| `transformer_ctc` | `transformer_ctc.py::TransformerCtc` | CNN stem（宽/4、高池化）→ 宽度方向 token 序列 + 可学习位置编码 → 2 层 pre-norm Transformer Encoder（d=192, 4 heads, FFN 384）→ Linear | 1,364,764 | 80（W/4） |

说明：
- 三个架构共享相同的输入归一化（`(v/127.5)-1`，48 高）与 220 类输出（blank + 218 字符 + space），可直接复用现有合成数据集与评估/导出链路。
- `svtr` 为本项目自写的简化 SVTR 风格实现（非官方权重或官方代码移植）；`transformer_ctc` 为 CNN stem + Transformer Encoder + CTC。未使用任何外部预训练权重。
- 参数量由 `training.models.build_model(...)` + `count_parameters()` 实测（非估算）。

## 2. 训练体系增强（迭代 78）

- `TrainConfig.arch`：`crnn | svtr | transformer_ctc`（CLI `--arch`）。
- `TrainConfig.resume_checkpoint`（CLI `--resume-checkpoint`）：保存/恢复 model + optimizer + scheduler + epoch + best + patience；从 `epoch+1` 继续到目标 `epochs`；检查 checkpoint 架构与配置一致（不一致报错）。
- checkpoint 增加 `arch`、`optimizer`、`scheduler`、`best`、`patience` 字段；`evaluate_recognition.py` 从 checkpoint 的 `arch` 自动构建对应模型。
- 既有能力保留：固定 seed、cosine/step 调度、早停、梯度裁剪、CPU 自动回退（CUDA 可用时 AMP）、域平衡混合采样（`mixed_train_splits`）。

## 3. 实验记录

### 3.1 合成数据基线（第三阶段已完成，保留对照）

- 实验 1 `pretrain_print_v1`：val_print CER 0.0000
- 实验 2 `finetune_handwriting_v1`：seen 0.0663 / unseen 0.4177 / print 0.3072
- 实验 3 `finetune_handwriting_frozen_v1`：seen 0.1382 / unseen 0.5323 / print 0.3957
- 实验 6 `finetune_handwriting_balanced_v1`（域平衡混合）：seen 0.0799 / unseen 0.4188 / print 0.0005

### 3.2 候选架构合成数据对照（待执行 → 完成后回填实测数字）

| 实验 | 架构 | 数据 | 训练配置 | seen/unseen/print CER | 训练耗时 | 参数量 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| TBD | crnn / svtr / transformer_ctc | synthetic_handwriting_v1（同划分） | 同一 epoch/lr/batch | 待实测 | 待实测 | 已实测（见 §1） | ⏳ |

### 3.3 真实手写数据（CASIA-HWDB，待下载/转换后回填）

- 数据源：CASIA-HWDB2.0–2.2（连续文本页/行）+ CASIA-HWDB1.1（孤立字符预训练），官方学术下载；
- 许可：仅学术研究、非商业；权重公开发布未获授权 → 基于 CASIA 的模型标记 `local_only` / `weights_not_cleared`，不进入公开发布。
- 待 CASIA 数据解包、统一格式转换、书写者隔离审计完成后补充实验记录。
