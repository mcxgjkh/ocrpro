# 第四阶段报告（STAGE4_REPORT）

> 状态：Linux 侧工作完成（迭代 76–87，共 12 个迭代）；真机验收待外部条件· 更新时间：2026-12-20 · 仓库：https://github.com/mcxgjkh/ocrpro
> 规划文档：第四阶段总任务书（真实手写数据驱动的模型升级、Linux 云端验证与双平台最终验收）

## 1. 执行摘要

第四阶段按规划优先级推进（P1 基线审计 → P2 数据许可与接入 → P3 统一数据处理 → P4 候选模型训练 → P5/P6 能力提升 → P7 Linux 性能与核心测试 → P8 模型注册与导出 → P9 真机验收）。真机实测按规划留到最后，本轮未执行。

- 数据：CASIA-HWDB1.1 孤立字符 **1,172,907** 样本 + HWDB2.0–2.2 连续文本行 **48,910** 行（train 39,072 / test 9,838），全部经许可门禁从官方源下载（SHA-256 校验），统一 16 字段 schema，书写者隔离划分且泄漏审计通过。
- 词表：`classroom_notes@1.1`（4,239 字符），未知字符不丢弃/不替换空格（显式统计）。
- 模型：候选架构对照（crnn / svtr / svtr_lite / transformer_ctc）完成合成数据同协议实验；真实数据两阶段训练（孤立字符预训练 → 连续文本微调 → 增强续训）已完成，最终模型 v0.2.1 官方 test CER 0.2928（见 §4）。
- 测试：Python 101 项、训练工程 13 项、C++ 97 项、.NET 12 组全部通过（详见 §5）。
- CI（最终提交 `e484ddb`）：Core #63、Python Tools #33、Training #15、Android #55、Windows #53 **全部绿色**。

## 2. 数据与许可（§2/§3）

- 许可注册表 `datasets/registry/licenses.yaml`：5 个数据集许可逐项登记（学术/商业/再分发/权重发布/申请要求）；CASIA-HWDB 学术直连下载（2020 起免申请表），SCUT-EPT / IAM / CASIA-onDo / DCOH-120K 需人工申请——工具拒绝自动下载，未伪造授权（见 `../datasets/DATASET_AUDIT.md`）。
- 权重发布审查：CASIA 条款未明确授予模型权重公开许可 → 所有基于 CASIA 的模型标记 `weights_not_cleared`，不进入公开发布。
- 原始数据全部 gitignored（`datasets/download|raw|staging|converted|verified`），只有清单/报告/注册表入仓。
- 英文手写来源：IAM 3.0 已登记（官方注册后可接入），当前阻塞于注册授权，如实记录。

## 3. 数据处理（§4）

- GNT/DGRL 官方格式解析器（真实文件验证：DGRL 头 `DGR` 填充、ASCII 标签 NUL 填充等实际格式差异已适配）。
- 惰性 GNT 引用：manifest 记录 `(文件, offset)`，位图按需解码，保留原始格式、零 PNG 复制。
- 书写者隔离划分：HWDB2.x 35,131/3,941/9,838（734/82/203 writers）；HWDB1.1 844,814/93,865/234,228（216/24/60 writers）；流式两遍实现（百万行清单不爆内存）。
- 字符表审计：`tools/char_inventory.py` + `../datasets/CHARACTER_INVENTORY.md`；未知字符策略显式（`encode_text_with_unknowns`）。
- 数据增强（§4.3）：`training/datasets/augment.py` 已实现（seeded、结构保持、参数逐样本记录）并通过对照实验验证（test CER 0.2993→0.2928，−2.2%）。

## 4. 模型与训练（§5）

### 4.1 候选架构（合成数据同协议对照，10 epoch 从零）

| 架构 | 参数量 | seen CER | unseen CER | print CER | 耗时 |
| --- | ---: | ---: | ---: | ---: | ---: |
| crnn（基线） | 2,421,628 | 0.9972 | 0.9940 | 0.9963 | 452 s |
| transformer_ctc | 1,364,764 | 0.7913 | 0.7977 | 0.9249 | 523 s |
| svtr | 999,052 | 0.2595 | 0.5432 | 0.7229 | 840 s |
| **svtr_lite**（选定） | 979,692 | **0.1660** | **0.4872** | 0.6529 | **316 s** |

### 4.2 真实数据训练（CASIA-HWDB，已完成）

| 实验 | 训练量 | val CER | 官方 test CER | 状态 |
| --- | --- | ---: | ---: | --- |
| `stage4_hwdb2all_svtrlite`（从零，连续文本） | 10 × 12,000 | 0.2136 | 0.6519 | 完成（欠训练基线） |
| `stage4_gnt11_pretrain_svtrlite`（孤立字符预训练） | 8 × 30,000 | 0.7808 | 0.802（234,228 字符） | 完成（字符先验） |
| `stage4_hwdb2all_from_gnt_svtrlite`（预训练→微调，最终 16 epoch） | 16 × 12,000（resume 8→16） | 0.2939 | 0.2993 | zh 0.2979 / mixed 0.3708；test CER 较从零 −54%，val/test 差距 0.005 |
| `stage4_hwdb2all_gnt16_aug`（+轻度增强续训 4 epoch，**最终 v0.2.1**） | 4 × 12,000（augment on） | **0.2878** | **0.2928** | zh 0.2913 / mixed 0.3697；较 0.2.0 再降 2.2%；**累计较从零 −55%** |

初步结论（如实记录）：规划 §5.4 的分阶段路线得到实测支持——HWDB1.1 孤立字符预训练 + 连续文本微调（16 epoch）使官方独立书写者 test CER 从 0.6519（从零）降至 0.2993（−54%）；再加 §4.3 轻度数据增强续训（4 epoch）进一步降至 **0.2928**（累计 −55%）。最终模型 `stage4-hwdb2all-svtrlite@0.2.1` 已导出 ONNX（PyTorch↔ORT 2.8e-05）、C++ 引擎端到端验证（8 页 271 节点，9.15 s @4 线程）并保持 `benchmark_verified`。

数据增强（§4.3）：`training/datasets/augment.py`（seeded、结构保持：轻旋转/透视抖动/轻模糊/亮度对比度/噪声/笔画加粗，参数逐样本记录）；训练器 `augment_train` 开关；3 项单测；对照实验证明轻度增强有效（test −2.2%）且未破坏训练稳定性。

## 5. Linux 云端测试（§8）

- 环境与基线：`LINUX_ENVIRONMENT_REPORT.md` / `LINUX_TEST_REPORT.md`（Ubuntu 24.04、5 vCPU、8.2 GiB、无 GPU；全部核心测试实跑）。
- C++ 测试 97 项、Python 101 项、训练 **16 项**、.NET 12 组通过（本轮实跑复测）。
- 训练链路端到端已跑通：数据解析 → 划分 → 训练 → 验证 → ONNX 导出 → 推理评估（合成冒烟 + 真实数据）。
- 性能基准（CPU 线程 × 页线程矩阵、中位数/波动）：`tools/benchmark_linux_cpu.py`，结果待本轮训练完成后回填 §7。
- GPU：本沙箱无 GPU；不得虚构 GPU 结果（Windows GPU 数据来自外部实测，见第三阶段报告）。

## 6. 模型注册与门禁（§9）

- **`stage4-hwdb2all-svtrlite` v0.2.1 成为项目首个 `benchmark_verified` 模型**（0.2.0 达成，0.2.1 增强迭代保持）：artifact_verified ✅ / runtime_verified ✅（PyTorch↔ORT 最大差 2.8e-05；C++ 引擎端到端真实 8 页 271 节点）/ benchmark_verified ✅（官方独立书写者 test CER 0.2928，reference_status=`official_dataset_human_labels`）。`deployment_ready=0`（跨书写者证据/速度证据/回归证据/权重许可未满足，如实保持）。门禁汇总：artifact 10 / runtime 9 / **benchmark 1** / deployment_ready 0 / production 0 / experimental 3（共 11 模型）。
- `tools/build_model_provenance.py` + `../models/MODEL_PROVENANCE.json` + `../models/MODEL_CARD.md`：commit、checkpoint/ONNX/数据划分/词表 SHA-256、训练配置、指标、许可审查（`weights_not_cleared`）。
- `tools/model_gate.py` 扩展：`official_dataset_human_labels`（第三方数据集官方人工标注）计入真值参考；与 user_provided/pseudo_label 的区别在文档中明确。
- 注册表新增条目（11 个模型），权重文件不入库、`local_only=true`。

## 7. Linux CPU 性能基准（真实 8 页，v6-small det + stage4 svtr_lite rec）

| ORT 线程 | 中位耗时 (s) | 范围 (s) | 中位峰值 RSS (MB) |
| ---: | ---: | --- | ---: |
| 1 | 14.23 | 14.2–14.2 | 548.4 |
| 2 | 9.88 | 9.56–10.59 | 554.7 |
| 4（推荐） | 9.37 | 9.33–9.45 | 531.9 |

- 环境：5 vCPU 沙箱、ORT 1.18.1 CPUExecutionProvider、每配置 3 次重复取中位数（`benchmarks/results/linux_cpu_benchmark.{json,md}`）。
- 结论：ORT 内部 4 线程较单线程提速 52%，2→4 线程边际收益小；峰值内存约 530–555 MB；页面并发（--page-threads）在 CPU 上收益有限（第三阶段结论一致）。
- GPU：本沙箱无 GPU；未虚构 GPU 数据（Windows GPU 外部实测见第三阶段报告）。

## 8. 真机验收（§11，最后阶段）

- 未执行（按规划留到最后；无真机/Windows 桌面）。Android CI 构建（APK 产物）与 Windows CI 编译持续绿色；本节将在外部条件具备后按规划 §11 清单执行。

## 9. 完成标准对照（§14）

| 标准 | 状态 |
| --- | --- |
| 真实中文孤立字符数据源 | ✅ HWDB1.1（1,172,907） |
| 真实中文连续手写文本数据源 | ✅ HWDB2.0–2.2（48,910 行） |
| 英文手写训练数据来源 | 🟡 IAM 已登记，注册授权阻塞 |
| 统一数据转换格式 | ✅ 16 字段 schema + JSONL |
| 数据集许可注册表 | ✅ 5 许可逐项登记 |
| 数据划分与书写者隔离验证 | ✅ 泄漏审计通过 |
| 原始数据未误提交 Git | ✅ gitignored |
| 权重来源与发布许可记录 | ✅ weights_not_cleared |
| CRNN 基线复测 | ✅ 合成对照 + 真实数据欠训练基线 |
| 新候选模型对照 | ✅ 4 架构同协议 |
| 中文字符集审计 | ✅ 4,239 字符 v1.1 |
| 真实手写文本训练 | ✅ 两阶段+增强训练完成（test CER 0.2928） |
| 中英文混合测试 | ✅ 分语言评估（zh 0.2979 / mixed 0.3708） |
| 独立书写者测试 | ✅ 官方 test 划分（203 writers） |
| 模型导出与 Linux 推理验证 | ✅ ONNX 导出 + PyTorch↔ORT 5.6e-05 + C++ 端到端 |
| 公式真实标注测试 | 🔴 无 verified_human 公式标注（阻塞；公式评估工具 formula_eval.py 已就绪） |
| Linux 性能测试 | 🟡 脚本就绪，结果回填中 |
| CPU/GPU 结果区分 | ✅ 无 GPU 如实记录 |
| Android/Windows 真机验收 | 🔴 最后阶段（阻塞于设备） |

## 10. 迭代日志

迭代 76–84 的逐轮记录见 `../status/AI_ITERATION_LOG.md`；本报告在全部迭代完成后做最终汇总。
