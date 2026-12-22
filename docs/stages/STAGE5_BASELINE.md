# 第五阶段基线（STAGE5_BASELINE）

冻结时间：2026-12-20T11:53:03+00:00 · 基线 = 第四阶段最终模型 v0.2.1

## 冻结对象

- 模型：`stage4-hwdb2all-svtrlite@0.2.1`（svtr_lite，1,755,745 参数，4,241 类）
- ONNX：`OCRProData/Models/Custom/stage4-hwdb2all-svtrlite/0.2.1/rec.onnx`（SHA-256 `d86634cc…`，7.4 MB）
- Checkpoint：`OCRProData/TrainingRuns/stage4_hwdb2all_gnt16_aug/best.pt`
- 清单：`../models/BASELINE_MODEL_MANIFEST.json`（哈希与指标已独立复核）

## 基线指标（同条件对比的参照）

| 指标 | 值 | 条件 |
| --- | ---: | --- |
| HWDB2.x 官方 test CER（开发参考集） | 0.2928 | 9,838 行 / 203 书写者 |
| 中文 CER | 0.2913 | 同上 |
| 混合 CER | 0.3697 | 162 行 |
| val CER | 0.2878 | 3,941 行 / 82 书写者 |
| 行完全匹配 | 0.0253 | test |
| Linux 8 页端到端（v6 det + 本模型 rec，4 线程） | 9.15 s / 543 MB | 5 vCPU 沙箱 |

## 对比规则（第五阶段所有新实验遵守）

1. 同一数据版本（HWDB2.x splits SHA 见 split_report）、同一预处理（48px，max_width 480）、同一评估脚本。
2. 新模型必须报告：val CER、test CER（开发参考集）、分语言 CER，并与上表逐项对比。
3. **测试集纪律**：HWDB2.x 官方 test 为开发参考集（已用于开发迭代）；英文 IAM-line 官方 test split 为**锁定测试集**（训练/模型选择全程不接触）；任何新"锁定测试集"一经使用即降级为开发参考并记录。
4. 未经对比验证的模型不得替换基线；v0.2.1 的 ONNX 与 checkpoint 保留可回滚。

## 数据资产版本（引用）

- HWDB1.1：1,172,907 孤立字符（惰性 GNT），划分 844,814/93,865/234,228（216/24/60 writers）
- HWDB2.0–2.2：48,910 行，划分 35,131/3,941/9,838（734/82/203 writers）
- 词表：classroom_notes@1.1（4,239 字符）
- 完整哈希与许可：`../datasets/DATASET_PROVENANCE.json`（第五阶段建立）
