# 模型实验日志（MODEL_EXPERIMENT_LOG）

每次训练/微调实验必须记录：数据、配置、指标、checkpoint、是否可部署。
**所有自研模型实验使用合成数据（`verified_synthetic` 标签），不得作为真实手写准确率引用。**

## 实验 1：`pretrain_print_v1`（印刷域预训练）

- 目的：验证训练管线与自研 CTC-CRNN 在印刷域可收敛，作为手写域微调的初始化权重。
- 数据：`OCRProData/TrainingData/handwriting_v1`，`pretrain_train` 3000 行（NotoSerifCJK，zh/en/mixed），`val_print` 200 行。
- 模型：`training/models/ctc_crnn.py`，`count_parameters()` = 2,421,628 参数（backbone 757,920 + BiLSTM 1,579,008 + head 84,700），输入 `[N,3,48,W]`，输出 `[N,T,220]`（blank + 218 字符 + space）。
- 配置：`training/configs/recognition/pretrain_print.json`（AdamW lr 1.5e-3、cosine、batch 24、40 epoch 上限、早停 patience 10、CPU 5 线程）。
- 结果：24 epoch 早停（1625 s），最佳 epoch 13，`val_print` **CER 0.0000 / 行完全匹配 1.0000**。
- 域外基线（同一 checkpoint，未微调）：`val_hand_seen` CER **0.9483**、`val_hand_unseen` CER **0.9338**（`training/experiments/eval_pretrain_print_v1.json`）→ 印刷域模型不能直接用于手写域。
- checkpoint：`OCRProData/TrainingRuns/pretrain_print_v1/{best,last}.pt`（本地，不入库）。

## 实验 2：`finetune_handwriting_v1`（手写风格域全模型微调）

- 初始化：实验 1 的 `best.pt`；数据：`finetune_train` 3000 行（LongCang / Caveat / PatrickHand，带旋转/切变/粗细/模糊/噪声增强）。
- 验证：`val_hand_seen`（训练书写者）、`val_hand_unseen`（**留出书写者** MaShanZheng / ZhiMangXing / Kalam）、`val_print`（防遗忘）。
- 配置：`training/configs/recognition/finetune_handwriting.json`（AdamW lr 4e-4、cosine、batch 24、30 epoch、早停 patience 10）。
- 结果（`best.pt`，epoch 23，1511 s）：`val_hand_seen` **CER 0.0663 / 行完全匹配 0.725**；`val_hand_unseen` **CER 0.4177 / 0.104**；`val_print` CER 0.3072（微调后印刷域遗忘）。
- 对比预训练基线：手写风格域 CER 0.9483 → 0.0663（训练书写者）、0.9338 → 0.4177（留出书写者）。**留出书写者仍高，说明合成字体泛化有限，不能外推到真实手写。**
- checkpoint：`OCRProData/TrainingRuns/finetune_handwriting_v1/{best,last}.pt`；评估：`training/experiments/eval_finetune_handwriting_v1.json`。

## 实验 3：`finetune_handwriting_frozen_v1`（冻结 CNN backbone 对照）

- 初始化同上，`freeze_backbone=true`，可训练参数 1,663,708（对照实验 2 的 2,421,628）。
- 结果（30 epoch，1131 s）：`val_hand_seen` CER 0.1382（最佳）/ 0.1425（末轮），`val_hand_unseen` 0.5323，`val_print` 0.3957。
- 结论：全模型微调在本数据规模下明显优于冻结 backbone（0.0663 vs 0.1382）。

## 实验 4：导出与部署验证（`ocrpro-ctc-crnn-synthetic` 0.1.0）

- 导出：`training/export/export_onnx.py` → `rec.onnx`（9,816,774 B，SHA-256 `0255a999…`，opset 17，220 类，内嵌 `character` 元数据）。
- Python ↔ ONNX Runtime 数值一致性：最大绝对差 **1.3e-05**。
- C++ 引擎（`ocrpro_cli rec-lines`，`onnxruntime:cpu`）在同一批图像上输出与 Python **完全一致**（3/3）。
- 速度（ORT CPU，5 线程）：4.5–5.8 ms/行。

## 实验 5：动态 INT8 量化评估

| 模型 | 大小 | val_hand_seen CER | val_hand_unseen CER | val_print CER | ms/行 |
| --- | --- | --- | --- | --- | --- |
| fp32 | 9.82 MB | 0.0663 | 0.4177 | 0.3072 | 4.5–5.8 |
| 动态 INT8 | 7.29 MB | 0.0766 | 0.4143 | 0.3049 | 14.0–17.1 |

- 结论：本机 CPU 上动态 INT8 **更慢**（14–17 ms/行）且训练书写者 CER 略升，**不采用**；记录在 `training/experiments/quantization_eval.json`。

## 实验 6：`finetune_handwriting_balanced_v1`（域平衡混合采样，缓解印刷域遗忘）

- 目的：规划任务 3 要求比较混合训练/重复采样/域平衡方案。实验 2 全模型微调后印刷域 CER 从 0.0000 退化到 0.3072；本实验在每个 epoch 中把 `finetune_train`（手写风格）与 `pretrain_train`（印刷）以**等期望样本量**混合采样（各约 1500/epoch，总步数不变），其余超参与实验 2 完全相同。
- 数据：同一 `synthetic_handwriting_v1`（manifest 哈希与实验 1-5 相同，无新数据）；评测集不变：`val_hand_seen` 200 / `val_hand_unseen` 240（留出书写者）/ `val_print` 200。
- 配置：`training/configs/recognition/finetune_handwriting_balanced.json`（初始化 `pretrain_print_v1/best.pt`，lr 4e-4 cosine，batch 24，30 epoch，seed 20261219，`mixed_train_splits: ["pretrain_train"]`）。
- 代码：`train/ctc_trainer.py::build_train_loader` 支持 `mixed_train_splits`（`ConcatDataset` + `WeightedRandomSampler`，各 split 权重总和相等，epoch 长度 = 主 split 大小）；`--mix-splits` CLI 参数；新增单测。
- 结果（`best.pt`，epoch 27，1513 s，`training/experiments/eval_finetune_handwriting_balanced_v1.json`）：

| 指标 | 单域微调（实验 2） | 域平衡混合（实验 6） | 变化 |
| --- | ---: | ---: | --- |
| val_hand_seen CER | 0.0663 | 0.0799 | +0.0136（略差） |
| val_hand_unseen CER（留出书写者） | 0.4177 | 0.4188 | ≈ 持平 |
| val_print CER | 0.3072 | **0.0005** | 印刷域遗忘基本消除 |

- 结论：等比例混合回放几乎完全保住印刷域（行完全匹配 0.995），代价是 seen 手写 CER 略升；**跨书写者 CER 仍约 0.42 无改善**，说明瓶颈是书写者泛化而非灾难性遗忘，需要真实/多样书写者数据（受人工标注阻塞）。模型仍为 `experimental`，不得作为真实手写准确率。
- checkpoint：`OCRProData/TrainingRuns/finetune_handwriting_balanced_v1/{best,last}.pt`（本地，不入库）。

## 结论与边界

- 训练闭环（数据→训练→评估→导出→C++ 部署→量化对比）已真实跑通，日志与 checkpoint 均保留在本地 `OCRProData/TrainingRuns/`。
- 自研模型**仅用合成数据**，留出书写者 CER 0.4177、真实样本未评估；状态为 `experimental`，不得设为生产模型，也不得引用为真实手写准确率。
- 实验 6 表明域平衡混合可将印刷域遗忘降到 0.0005，但留出书写者 CER 0.4188 说明合成字体泛化瓶颈未解。
