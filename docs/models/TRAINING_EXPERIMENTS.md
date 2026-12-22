# 训练实验记录（TRAINING_EXPERIMENTS）

更新时间：2026-12-20 · 第四阶段 · 对应规划 §5（训练体系与候选模型对照）/ §13（文档要求）

本文件记录第四阶段新增的模型架构与对照实验。合成数据结果仅用于验证训练/导出链路与架构行为，**不得当作真实手写准确率**；真实手写数据结果见 §3（CASIA-HWDB 接入后回填）。

## 1. 候选架构（`training/models/`）

| 架构 ID | 实现 | 结构要点 | 参数量（classes=220） | 输入 48×320 输出步长 T |
| --- | --- | --- | ---: | ---: |
| `crnn`（基线） | `ctc_crnn.py::CtcCrnn` | 5 层 CNN + 2 层 BiLSTM(192×2) + Linear | 2,421,628 | 80（W/4） |
| `svtr` | `svtr.py::SvtrTinyCtc` | 卷积 patch stem + 3 阶段（64/128/192，各含 SVTR-style block：depthwise 局部卷积 + 全局上下文门控 + 通道 MLP）+ LayerNorm + 1×1 分类头；空间网格 [6, W/8] 行主序展平为 CTC 序列 | 999,052 | 240（6×W/8） |
| `svtr_lite`（v2，较轻量） | `svtr.py::SvtrLiteCtc` | 两层 stride-2 stem（32/64）→ 64 通道 1 block @H/4 → downsample 128 @H/8 → downsample (2,1) 192 @H/16×W/8 → 同款 mixing block；以降低 CPU 训练成本（同配置批耗时约为 svtr 的 1/4.5） | 979,692（classes=220） | 120（3×W/8） |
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

### 3.2 候选架构合成数据对照（10 epoch、从零训练、同协议，迭代 81 实测完成）

统一协议：`training/configs/recognition/stage4_synth10_{arch}.json`；`finetune_train`（3000 行）训练、`val_hand_seen`（200）/`val_hand_unseen`（240）/`val_print`（200）验证；10 epoch（cosine, lr 1e-3, batch 24, AdamW, seed 20261220, 4 CPU 线程, 无预训练权重、无冻结）。**合成数据仅验证架构行为，不代表真实手写准确率。**

| 架构 | 参数量 | val_hand_seen CER | val_hand_unseen CER | val_print CER | 训练耗时（10 epoch） | 每 epoch 耗时 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `crnn`（基线） | 2,421,628 | 0.9972 | 0.9940 | 0.9963 | 452 s | 45 s |
| `transformer_ctc` | 1,364,764 | 0.7913 | 0.7977 | 0.9249 | 523 s | 52 s |
| `svtr` | 999,052 | 0.2595 | 0.5432 | 0.7229 | 840 s | 84 s |
| `svtr_lite` | 979,692 | **0.1660** | **0.4872** | 0.6529 | **316 s** | 32 s |

观察（本数据、本预算内）：
- 从零训练 10 epoch 的合成手写任务上，`svtr`/`svtr_lite` 显著优于从零训练的 CRNN 基线（CRNN 在 10 epoch 内几乎未收敛，与此前需先做印刷域预训练才在 30 epoch 达 0.0663 的现象一致）。
- `svtr_lite` 相比 `svtr` 收敛更快（0.1660 vs 0.2595）、参数量略小、耗时约 1/2.7；据此选为真实数据主训练候选，`svtr`/`transformer_ctc`/`crnn` 保留对照。
- 所有候选在合成 `val_hand_unseen`（留出书写者字体）上明显更差（0.49–0.99），再次说明合成字体无法代表跨书写者泛化。

### 3.2b 真实数据实验记录（迭代 84-87 实测）

| 实验 | 架构 | 训练量 | val CER | 官方 test CER | 备注 |
| --- | --- | --- | ---: | ---: | --- |
| `stage4_hwdb2all_svtrlite`（从零，连续文本） | svtr_lite | 10×12,000 | 0.2136 | 0.6519（9,838 行） | 欠训练基线 |
| `stage4_gnt11_pretrain_svtrlite`（孤立字符预训练） | svtr_lite | 8×30,000 | 0.7808 | 0.802（234,228 字符，单字符匹配 19.8%） | 3,926 类每类约 61 次曝光，欠训练但提供字符先验；分语言 zh 0.8098 / en 0.6761 / symbols 0.5968 |
| `stage4_hwdb2all_from_gnt_svtrlite`（预训练→微调，resume 至 16 epoch） | svtr_lite | 16×12,000 | 0.2939 | 0.2993（zh 0.2979/mixed 0.3708） | test CER 较从零 −54%，val/test 差距 0.005 |
| `stage4_hwdb2all_gnt16_aug`（+轻度增强续训 4 epoch，**最终 0.2.1**） | svtr_lite | 4×12,000（augment on） | **0.2878** | **0.2928**（zh 0.2913/mixed 0.3697） | §4.3 增强对照：再降 2.2%，累计 −55%；ONNX SHA-256 d86634cc…；`benchmark_verified` |

### 3.3 分阶段训练路线（§5.4，迭代 83 起）

- 第一阶段（孤立字符预训练）：HWDB1.1 lazy manifest（844,814 train / 93,865 val），配置 `stage4_gnt11_pretrain_svtrlite.json`（svtr_lite，4 epoch × 20,000 样本，48×128）。
- 第二阶段（连续文本）：HWDB2.0–2.2 划分集（35,131 train / 3,941 val），从第一阶段 checkpoint 初始化（`stage4_hwdb2all_from_gnt_svtrlite.json`）；并与直接从零训练的 `stage4_hwdb2all_svtrlite` 对照。
- 官方 GNT test 234,228 样本（60 writers）与 HWDB2.x 官方 test 9,838 行（203 writers）仅用于最终评估。

### 3.4 真实手写数据（CASIA-HWDB，结果待训练完成后回填）

- 数据源：CASIA-HWDB2.0–2.2（连续文本页/行）+ CASIA-HWDB1.1（孤立字符预训练），官方学术下载；
- 许可：仅学术研究、非商业；权重公开发布未获授权 → 基于 CASIA 的模型标记 `local_only` / `weights_not_cleared`，不进入公开发布。
- 待 CASIA 数据解包、统一格式转换、书写者隔离审计完成后补充实验记录。
