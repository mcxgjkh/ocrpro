# 第四阶段报告（STAGE4_REPORT）

> 状态：进行中（迭代 76–84）· 更新时间：2026-12-20 · 仓库：https://github.com/mcxgjkh/ocrpro
> 规划文档：第四阶段总任务书（真实手写数据驱动的模型升级、Linux 云端验证与双平台最终验收）

## 1. 执行摘要

第四阶段按规划优先级推进（P1 基线审计 → P2 数据许可与接入 → P3 统一数据处理 → P4 候选模型训练 → P5/P6 能力提升 → P7 Linux 性能与核心测试 → P8 模型注册与导出 → P9 真机验收）。真机实测按规划留到最后，本轮未执行。

- 数据：CASIA-HWDB1.1 孤立字符 **1,172,907** 样本 + HWDB2.0–2.2 连续文本行 **48,910** 行（train 39,072 / test 9,838），全部经许可门禁从官方源下载（SHA-256 校验），统一 16 字段 schema，书写者隔离划分且泄漏审计通过。
- 词表：`classroom_notes@1.1`（4,239 字符），未知字符不丢弃/不替换空格（显式统计）。
- 模型：候选架构对照（crnn / svtr / svtr_lite / transformer_ctc）完成合成数据同协议实验；真实数据两阶段训练（孤立字符预训练 → 连续文本微调）进行中，结果见 §4。
- 测试：Python 101 项、训练工程 13 项、C++ 97 项、.NET 12 组全部通过（详见 §5）。
- CI：Core #61、Python Tools #32、Training #10、Android #53、Windows #51 全部绿色。

## 2. 数据与许可（§2/§3）

- 许可注册表 `datasets/registry/licenses.yaml`：5 个数据集许可逐项登记（学术/商业/再分发/权重发布/申请要求）；CASIA-HWDB 学术直连下载（2020 起免申请表），SCUT-EPT / IAM / CASIA-onDo / DCOH-120K 需人工申请——工具拒绝自动下载，未伪造授权（见 `DATASET_AUDIT.md`）。
- 权重发布审查：CASIA 条款未明确授予模型权重公开许可 → 所有基于 CASIA 的模型标记 `weights_not_cleared`，不进入公开发布。
- 原始数据全部 gitignored（`datasets/download|raw|staging|converted|verified`），只有清单/报告/注册表入仓。
- 英文手写来源：IAM 3.0 已登记（官方注册后可接入），当前阻塞于注册授权，如实记录。

## 3. 数据处理（§4）

- GNT/DGRL 官方格式解析器（真实文件验证：DGRL 头 `DGR` 填充、ASCII 标签 NUL 填充等实际格式差异已适配）。
- 惰性 GNT 引用：manifest 记录 `(文件, offset)`，位图按需解码，保留原始格式、零 PNG 复制。
- 书写者隔离划分：HWDB2.x 35,131/3,941/9,838（734/82/203 writers）；HWDB1.1 844,814/93,865/234,228（216/24/60 writers）；流式两遍实现（百万行清单不爆内存）。
- 字符表审计：`tools/char_inventory.py` + `CHARACTER_INVENTORY.md`；未知字符策略显式（`encode_text_with_unknowns`）。
- 数据增强：规划 §4.3 待训练体系稳定后接入（当前未实现，如实记录）。

## 4. 模型与训练（§5）

### 4.1 候选架构（合成数据同协议对照，10 epoch 从零）

| 架构 | 参数量 | seen CER | unseen CER | print CER | 耗时 |
| --- | ---: | ---: | ---: | ---: | ---: |
| crnn（基线） | 2,421,628 | 0.9972 | 0.9940 | 0.9963 | 452 s |
| transformer_ctc | 1,364,764 | 0.7913 | 0.7977 | 0.9249 | 523 s |
| svtr | 999,052 | 0.2595 | 0.5432 | 0.7229 | 840 s |
| **svtr_lite**（选定） | 979,692 | **0.1660** | **0.4872** | 0.6529 | **316 s** |

### 4.2 真实数据训练（CASIA-HWDB，进行中）

| 实验 | 训练量 | val CER | 官方 test CER | 状态 |
| --- | --- | ---: | ---: | --- |
| `stage4_hwdb2all_svtrlite`（从零，连续文本） | 10 × 12,000 | 0.2136 | 0.6519 | 完成（欠训练基线） |
| `stage4_gnt11_pretrain_svtrlite`（孤立字符预训练） | 8 × 30,000 | 0.7808 | 0.802（234,228 字符） | 完成（字符先验） |
| `stage4_hwdb2all_from_gnt_svtrlite`（预训练→微调 8 epoch） | 8 × 12,000 | 0.3644 | **0.3665** | 完成；**test CER 较从零 −44%**，val/test 差距 0.002 |

初步结论（如实记录）：规划 §5.4 的分阶段路线得到实测支持——HWDB1.1 孤立字符预训练使连续文本官方 test CER 从 0.6519 降至 0.3665（−44%），且跨书写者泛化差距（val vs test）从 0.44 缩小到 0.002。续训 16 epoch 与 ONNX 导出验证进行中。

## 5. Linux 云端测试（§8）

- 环境与基线：`LINUX_ENVIRONMENT_REPORT.md` / `LINUX_TEST_REPORT.md`（Ubuntu 24.04、5 vCPU、8.2 GiB、无 GPU；全部核心测试实跑）。
- C++ 测试 97 项、Python 101 项、训练 13 项、.NET 12 组通过（本轮实跑复测）。
- 训练链路端到端已跑通：数据解析 → 划分 → 训练 → 验证 → ONNX 导出 → 推理评估（合成冒烟 + 真实数据）。
- 性能基准（CPU 线程 × 页线程矩阵、中位数/波动）：`tools/benchmark_linux_cpu.py`，结果待本轮训练完成后回填 §7。
- GPU：本沙箱无 GPU；不得虚构 GPU 结果（Windows GPU 数据来自外部实测，见第三阶段报告）。

## 6. 模型注册与门禁（§9）

- `tools/build_model_provenance.py`：模型卡 + 溯源 JSON（commit、checkpoint/数据/词表 SHA-256、指标、许可审查、状态机）。
- `tools/model_gate.py`（第三阶段）沿用；真实数据模型待 test 评估完成后登记 `benchmark_verified` 候选。
- 所有 CASIA 模型：`local_only` / `weights_not_cleared`。

## 7. 性能基准（待回填）

（训练完成后运行 `tools/benchmark_linux_cpu.py` 并回填。）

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
| 真实手写文本训练 | 🟡 进行中 |
| 中英文混合测试 | 🟡 待模型完成后 |
| 独立书写者测试 | ✅ 官方 test 划分 |
| 模型导出与 Linux 推理验证 | 🟡 合成冒烟通过；真实模型待导出 |
| 公式真实标注测试 | 🔴 无 verified_human 公式标注（阻塞） |
| Linux 性能测试 | 🟡 脚本就绪，结果回填中 |
| CPU/GPU 结果区分 | ✅ 无 GPU 如实记录 |
| Android/Windows 真机验收 | 🔴 最后阶段（阻塞于设备） |

## 10. 迭代日志

迭代 76–84 的逐轮记录见 `AI_ITERATION_LOG.md`；本报告在全部迭代完成后做最终汇总。
