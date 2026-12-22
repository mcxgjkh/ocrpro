# 第四阶段实施清单（STAGE4_PLAN）

生成时间：2026-12-20 · 依据：`第四阶段规划.md`、仓库审计（`LINUX_ENVIRONMENT_REPORT.md` / `LINUX_TEST_REPORT.md`）

## 0. 当前状态摘要

- 基线：`main` @ `fbb2793`（修复 Windows CI `M_PI` 后）；C++ 97、Python 73、训练 10、.NET 12 组均通过；Windows CI 修复前 #44–#49 失败、修复后 #50 已触发验证。
- 环境：Ubuntu 24.04.5，5 vCPU AMD EPYC，8.2 GiB 内存，116 GB 磁盘，**无 GPU**，无 Android SDK/真机，无 Windows 主机。
- 已有资产（第三阶段）：C++ OCR 管线 + 公式运行时 + 导出/联邦接口；训练工程（CRNN + 合成数据集 + 预训练/微调/冻结/域平衡混合实验）；模型门禁；本地标注工具。

## 1. 可立即执行（不依赖外部授权/硬件）

| 优先级 | 工作 | 交付物 |
| --- | --- | --- |
| P1 | 仓库/Linux 环境审计、许可证原文核对、Windows CI 修复 | `LINUX_ENVIRONMENT_REPORT.md`、`LINUX_TEST_REPORT.md`、本清单、`LICENSE` 对齐官方文本 |
| P2 | 许可证与源码声明完善（NOTICE、第三方/模型/字体清单核对） | `NOTICE`、`LICENSES.md`、`../datasets/DATA_LICENSES.md` |
| P2 | 数据集许可注册表 + 自动管理器（官方源校验、许可门禁、SHA-256、解压、统一格式、统计；需申请的数据集禁止自动假装授权） | `datasets/registry/datasets.yaml`、`datasets/registry/licenses.yaml`、`tools/dataset_manager.py`、`../datasets/DATASET_AUDIT.md`、测试 |
| P3 | 统一样本格式 + 解析器（GNT 孤立字符、DGRL 页面/文本行、IAM XML/PNG、联机轨迹格式）+ 书写者隔离/泄漏检查 | `datasets/` 规范化工具与单测（含合成 fixture） |
| P4 | 字符表升级审计（常用/生僻汉字、英文、数学/物理/化学、希腊字母、上下标、标点）+ 版本化词表 + 未知字符策略 | `datasets/characters/`、`../models/MODEL_EVALUATION.md` |
| P4 | 模型候选实现与对照：现有 CRNN 基线复测；SVTR 类；Transformer Encoder + CTC；统一训练/评估协议、checkpoint 恢复、ONNX 导出 | `training/models/` 新架构、实验配置/日志、`../models/TRAINING_EXPERIMENTS.md`、`MODEL_BENCHMARK_REPORT.md` |
| P5 | 统一评估程序：中/英/混合 CER、WER、行完全匹配、字符准确率、未知字符比例、按书写者/数据集分项 | `training/evaluate/` 扩展 + `../models/MODEL_EVALUATION.md` |
| P6 | 公式/版面/ODM：公式真实标注评估工具链（待标注数据）、ODM 结构回归、低置信度导出隔离验证 | 报告与测试 |
| P7 | Linux 性能与调优：CPU 单/多线程、batch、page-threads、RSS、模型加载/首次/稳态；ASan/UBSan 检查；profiling 分析 | `LINUX_TEST_REPORT.md` §性能、`MODEL_BENCHMARK_REPORT.md` |
| P8 | 模型注册/ONNX 导出/模型卡/溯源 JSON/跨平台构建准备（CI：Core/Android/Windows/Python/Training） | `../models/MODEL_CARD.md`、`../models/MODEL_PROVENANCE.json`、CI 绿 |
| 最后 | Windows/Android 真机验收 | 受阻（无设备；按计划留到最后，不阻塞前期） |

## 2. 受外部条件阻塞（记录，不伪造）

| 数据源/事项 | 状态与原因 |
| --- | --- |
| CASIA-HWDB 1.0–1.2（孤立字符） | 官方渠道要求研究者注册/申请；无授权不能自动下载或从非官方镜像绕过（详见 `../datasets/DATASET_AUDIT.md`） |
| CASIA-HWDB 2.0–2.2（页面/文本行） | 同上；第四阶段最高优先级真实中文离线数据，授权后可接入解析器（提前实现并测试 GNT/DGRL 解析） |
| SCUT-EPT | 需签署官方申请/协议，条件不满足不得接入 |
| IAM Handwriting Database 3.0 | 官方注册后授权使用（非商业研究）；未注册前不下载 |
| CASIA-onDo / DCOH-120K | 联机轨迹数据（不作离线主训练集）；需申请且许可证（含 NC/ND 限制）对权重发布有约束，未明确授权前不得发布衍生权重 |
| 真实手写独立测试集 / 微调 | 依赖上述任一真实数据源授权；合成数据结果只作工程验证，不冒充真实准确率 |
| CUDA/TensorRT/DirectML/WinML、GPU 性能 | 本 Linux 云无 GPU；Windows GPU 数据来自外部第三阶段实测，诊断与优化需 GPU 机器 |
| Android/Windows 真机 | 无设备/主机，按规划统一放到最后 |

## 3. 执行原则

- 不重建仓库、不删既有功能；旧模型保留为基线，新模型需对照实验后才替换。
- 所有报告只写实际执行结果；env-gated/跳过的测试必须注明。
- 用户真实笔记与下载的公开数据集原始文件均不入 Git；`datasets/raw/`、`OCRProData/`、`testdata/real/` 保持 gitignored。
- 每个可交付迭代：实现 → 编译/测试 → 更新文档/日志 → 独立 commit + push（低并发串行调用，避免 API 429）。
