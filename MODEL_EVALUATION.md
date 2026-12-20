# 模型评估规范与结果（MODEL_EVALUATION）

更新时间：2026-12-20（第四阶段进行中） · 依据：第四阶段规划 §6（模型评估体系）/ §13

## 1. 指标定义（统一口径）

### 1.1 文本识别

| 指标 | 定义 |
| --- | --- |
| CER | 字符错误率：`edit_distance(参考字符序列, 预测字符序列) / 参考字符数`；训练/评估脚本约定去除空白字符后按 Unicode 字符计算（NFKC 不改变语义；原始文本保留）。 |
| 行完全匹配率 | 归一化后预测与参考完全相同的样本数 / 样本数。 |
| 字符准确率 | `1 - CER`（仅在字符集合可解释时报告，未知字符单独统计）。 |
| 未知字符比例（unknown_char_rate） | 参考文本中不在当前模型字符表的字符数 / 参考字符总数；由 `tools/char_inventory.py::encode_text_with_unknowns` 显式计算，**不允许静默丢弃或替换空格**。 |
| WER | 词错误率。**分词规则**：中文按“单字 = 一个词”（与 CER 同粒度，除非显式使用分词器时须在报告中注明）；英文按空白分隔的单词/数字块；中英混合时英文按空白词、CJK 按单字；公式/符号串按字符。不同实验必须使用同一规则，报告须记录本规则版本 `wer-convention-v1`。 |
| 分语言 CER | 按参考文本的字符脚本（CJK / 拉丁 / 数字符号）过滤出对应字符后再计算编辑距离比例（与 `tools/evaluate_language.py` 一致）。 |

### 1.2 版面与结构（需独立标注）

文本区域检测准确率、文本行检测 F1、边界框 IoU、阅读顺序准确率、段落/列表/表格结构恢复准确率 —— 定义与计算将在具备人工标注（`layout_annotations/` 等）后启用；没有标注时不填数字。

### 1.3 公式（需公式标注）

公式区域检测准确率、公式识别 CER、公式完全匹配率、LaTeX 解析成功率、数学结构正确率 —— 依赖 `verified_human` 公式标注；没有标注前不得用模型自身输出作为真值。

### 1.4 泛化分项

按书写者、数据集、书写风格、页面质量、语言（中/英/混合）、公式/普通文本、低频/常用字符分别统计；官方 writer-independent 测试集与自行划分的 train/val 必须保持书写者隔离（`tools/datasets/splits.py` 审计）。

## 2. 数据集与划分（第四阶段）

- 真实数据：CASIA-HWDB2.0–2.2（离线连续手写页/行）+ CASIA-HWDB1.1（离线孤立字符，预训练），官方学术下载；官方 train/test 保存；从官方 train 中按书写者再切分 val（`tools/datasets/make_splits.py`，默认 10% writers，seed 20261220）。
- 划分审计：`split_report.json` 中 `leakage_audit.ok` 必须为 true（书写者无重叠、无跨集重复页/图像、无多字文本重复）。
- 训练集/测试集统计与文件哈希见 `datasets/registry/downloaded.yaml`、`datasets/converted/*/split_report.json`（本地生成，数据不入库）。

## 3. 当前结果

### 3.1 合成数据基线（仅工程验证，不是真实手写准确率）

| 实验 | 数据 | val_hand_seen CER | val_hand_unseen CER | val_print CER | 说明 |
| --- | --- | ---: | ---: | ---: | --- |
| 预训练 `pretrain_print_v1` | synthetic | 0.9483 | 0.9338 | 0.0000 | 无手写微调 |
| 微调 `finetune_handwriting_v1` | synthetic | 0.0663 | 0.4177 | 0.3072 | 第三阶段，CRNN |
| 冻结 `finetune_handwriting_frozen_v1` | synthetic | 0.1382 | 0.5323 | 0.3957 | 仅 BiLSTM/head 可训练 |
| 域平衡 `finetune_handwriting_balanced_v1` | synthetic | 0.0799 | 0.4188 | 0.0005 | CRNN + 印刷/手写等比例混合 |
| 候选架构 `stage4_synth10_crnn` | synthetic | 0.9972 | 0.9940 | 0.9963 | 从零 10 epoch，2,421,628 参数，452 s |
| 候选架构 `stage4_synth10_transformer_ctc` | synthetic | 0.7913 | 0.7977 | 0.9249 | 从零 10 epoch，1,364,764 参数，523 s |
| 候选架构 `stage4_synth10_svtr` | synthetic | 0.2595 | 0.5432 | 0.7229 | 从零 10 epoch，999,052 参数，840 s |
| 候选架构 `stage4_synth10_svtr_lite` | synthetic | **0.1660** | **0.4872** | 0.6529 | 从零 10 epoch，979,692 参数，316 s（最佳候选） |

### 3.2 真实手写（CASIA-HWDB）结果

- 数据规模：HWDB2.0–2.2 连续文本行合并（train 39,072 / test 9,838 行，126.1 万字符；词表 4,239 类）；HWDB1.1 孤立字符 1,172,907（惰性 GNT 引用）。划分均为书写者隔离且泄漏审计通过。
- 实验（真实标注来自 CASIA 官方标注，不混入合成数据）：

| 实验 | 架构 | 训练量 | val CER | 官方 test CER | 说明 |
| --- | --- | --- | ---: | ---: | --- |
| `stage4_hwdb2all_svtrlite`（从零） | svtr_lite（979,692 参数） | 10 epoch × 12,000 | 0.2136 | 0.6519 | 从零欠训练；val/test 差距 0.44 |
| `stage4_gnt11_pretrain_svtrlite`（孤立字符预训练） | svtr_lite | 8 × 30,000 | 0.7808 | 0.802（234,228 字符） | 字符先验 |
| `stage4_hwdb2all_from_gnt_svtrlite`（预训练→微调 16 epoch） | svtr_lite | 16 × 12,000 | 0.2939 | 0.2993（zh 0.2979 / mixed 0.3708；行完全匹配 2.38%） | test CER 较从零 −54%；val/test 差距 0.005 |
| `stage4_hwdb2all_gnt16_aug`（+轻度增强续训，**最终 0.2.1**） | svtr_lite | 4 × 12,000 | **0.2878** | **0.2928**（zh 0.2913 / mixed 0.3697；行完全匹配 2.53%） | 增强对照再降 2.2%，累计较从零 **−55%**；首个 benchmark_verified 模型（官方标注） |

- 观察与结论：**孤立字符预训练（HWDB1.1）显著改善跨书写者泛化**——官方 test CER 从 0.6519（从零 10 epoch）降至 0.2993（预训练→微调 16 epoch），再加 §4.3 轻度数据增强续训 4 epoch 至 **0.2928**（累计 −55%）；val/test 差距 0.005（无过拟合）。规划 §5.4 分阶段路线与 §4.3 增强均得到实测支持。最终模型 `stage4-hwdb2all-svtrlite@0.2.1` 已注册（`benchmark_verified`，`weights_not_cleared` 不得公开发布；ONNX SHA-256 `d86634cc…`）。
- 训练环境与可复现：Linux 沙箱 5 vCPU CPU-only；checkpoint SHA-256 `a27ba85e…`、ONNX SHA-256 `9b9a171a…`（完整见 `MODEL_PROVENANCE.json`）；配置 `training/configs/recognition/stage4_hwdb2all_from_gnt_svtrlite.json`（seed 20261220）。
- 许可限制：CASIA 学术协议未授予模型权重公开许可 → 所有基于 CASIA 训练的 checkpoint 标记 `local_only`、`weights_not_cleared`，不得进入公开发布，只报告本地研究结果。

### 3.3 公式与版面

- 第三阶段：真实 8 页样本 13 个 Formula 块，C++ 运行时与修正通道顺序的 Python 参考 13/13 逐字符一致（仅实现一致性，不是准确率）。
- 公式准确率：无 `verified_human` 公式标注，**未评估**。
- 版面：无人工标注，mAP/阅读顺序等**未评估**。

## 4. 报告要求

- 每次模型评估必须写明：模型 ID/架构/参数量、checkpoint SHA-256、数据集 ID/版本/文件 SHA-256、划分报告、字符表版本、评估脚本与命令、运行环境（CPU/GPU、线程数）、原始指标 JSON 路径。
- 不得只展示训练集成绩；不得用 `user_provided`/`pseudo_label`/`verified_synthetic` 参考冒充 `verified_human` 准确率。
