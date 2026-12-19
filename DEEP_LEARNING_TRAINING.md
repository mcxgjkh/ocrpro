# 深度学习训练工程（DEEP_LEARNING_TRAINING）

对应规划第五部分。工程位于 `training/`，全部脚本可在 CPU 上运行（当前沙箱无 GPU）。

## 1. 目录

```
training/
├── datasets/          合成行渲染、manifest 构建、Torch 数据集
│   ├── synthetic_lines.py            字体/字符集/渲染/增强
│   ├── build_synthetic_recognition.py 数据集构建（按书写者隔离）
│   ├── torch_dataset.py              CTC 目标编码与批处理
│   └── manifests/                    数据集清单副本（哈希、划分、书写者分组）
├── annotation/        预标注与人工复核
│   ├── auto_label.py                 用原生引擎生成伪标注（标记来源/置信度）
│   └── review.py                     导出 CSV、回收人工更正
├── models/ctc_crnn.py  自研 CTC 识别网络
├── train/             ctc_trainer.py + train_recognition.py
├── evaluate/          evaluate_recognition.py
├── export/            export_onnx.py（PP-OCR 契约 + character 元数据）
├── quantization/      量化评估（待补）
├── configs/recognition/  预训练/微调实验配置
├── experiments/       实验记录（JSON）
└── tests/             训练管线与标注单测
```

## 2. 数据

- 合成数据由 `tools/fetch_fonts.py` 登记的开源字体渲染：印刷域 NotoSerifCJK；手写风格训练书写者 LongCang / Caveat / PatrickHand；**留出书写者** MaShanZheng / ZhiMangXing / Kalam（仅评估）。
- 划分：`pretrain_train`（印刷）、`finetune_train`（手写风格）、`val_print`、`val_hand_seen`（训练书写者）、`val_hand_unseen`（留出书写者）。文本在所有划分间唯一，manifest 记录每张图的 SHA-256、字体与书写者分组。
- 防泄漏（规划 5.6）：留出书写者字体不出现在任何训练划分；清单随数据集保存。
- 用户真实样本：仅本地只读，不进入训练集；伪标注必须标 `label_source=pseudo_label`、`verified=false`。

## 3. 训练能力（规划 5.4）

`training/train/ctc_trainer.py` 支持：模型初始化、预训练权重加载（`init_checkpoint`）、冻结 backbone（`freeze_backbone`）、全模型微调、**域平衡混合采样**（`mixed_train_splits` / `--mix-splits`：`ConcatDataset` + `WeightedRandomSampler`，各 split 期望样本量相等，epoch 长度不变）、AdamW + cosine/step 学习率调度、CUDA 下混合精度（CPU 自动关闭）、梯度裁剪、checkpoint（`last.pt`/`best.pt`）、JSONL 训练日志、验证集 CER/行完全匹配、早停、多实验对比（`summary.json`）。

## 4. 导出与部署（规划 5.7）

`training/export/export_onnx.py` 导出 `[N,3,48,W] → [N,T,C]` 动态宽度 ONNX，并写入 `character` 元数据；随后必须执行：
1. Python 与 C++ 数值一致性检查；
2. `ocrpro_cli rec-lines` 用 C++ 引擎加载同一模型推理；
3. 量化前后准确率对比（`training/quantization/`，待补）；
4. 生成模型注册记录（`ml/models/model_registry.json`，状态 Experimental/Training/Validated/DeploymentReady/Production）。

未通过独立核实评估的模型不得设为生产默认。
