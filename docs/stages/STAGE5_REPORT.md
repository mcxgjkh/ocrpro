# 第五阶段报告（STAGE5_REPORT）

> 状态：Linux 侧工作完成（迭代 88–93）· 更新时间：2026-12-20T13:42:25+00:00 · 仓库：mcxgjkh/ocrpro
> 真机验收（规划 §9/§11）按顺序约束留到最后，需外部设备。

## 1. 执行摘要

- **基线冻结与审计**（P0）：第四阶段 v0.2.1 基线经哈希+日志独立复核后冻结（`STAGE4_AUDIT_REPORT.md`、`../models/BASELINE_MODEL_MANIFEST.json`、`STAGE5_BASELINE.md`）；5 处文档不一致修复；官方 HWDB test 因已用于开发迭代被标记为"开发参考集"，建立锁定测试集策略。
- **英文数据接入**（P0）：官方 IAM 站不可达 → 按用户指定渠道经 hf-mirror 取得 Teklia/IAM-line（行级 10,373 行，官方 writer-independent 划分保留）；底层 IAM 非商业许可继续适用并逐项登记（`../datasets/DATASET_LICENSE_REGISTRY.json`、`../datasets/DATASET_PROVENANCE.json`、`../datasets/DATASET_SURVEY_STAGE5.md`）。
- **错误分析体系**（P0）：`tools/error_analysis_stage5.py`（替换/删除/插入、混淆对、最差字符、按类别/书写者/行长分项、最难样本）+ `../evaluation/ERROR_ANALYSIS_REPORT.md`。
- **训练改进**（P1）：统一模型路线实测失败（中文崩塌，详见训练报告）；切换**语言路由方案**——中文 v0.2.1 冻结 + 英文专用 `stage5-iam-en-svtrlite@0.1.0`（IAM val 0.3190 / **IAM test 锁定 CER 0.374**，较基线 0.9802 改善 62%）；两模型均 `benchmark_verified`（gate：artifact 11 / runtime 10 / benchmark 2 / experimental 4，共 12 模型）。
- **公式/版面/导出**（P1）：评估框架与报告就绪（FORMULA/LAYOUT/EXPORT_REGRESSION）；导出回归实跑通过、黄色标记零泄漏；公式准确率阻塞于人工标注。
- **Linux 验证**（P1）：四套测试全绿（C++ 97 / Python 107 / 训练 17 / .NET 12 组）；性能基准与稳定性矩阵（损坏输入/大页/重复导出）实测记录（`LINUX_STAGE5_TEST_REPORT.md`）。
- **许可与发布**（P1）：`../models/MODEL_LICENSE_AUDIT.md` + `../models/MODEL_RELEASE_GATE.md`——`deployment_ready` 与 `weights_cleared` 分离管理；所有 CASIA/IAM 衍生权重 `weights_not_cleared`。
- **私有数据接口**：`private_data/`（gitignored）+ `tools/check_private_data.py` 防提交守卫 + 单测。

## 2. 验收四维度对照（§11）

| 维度 | 结论 |
| --- | --- |
| A 工程 | ✅ 文档冲突修复、CI 与提交一致、测试可在 Linux 复现、无模型回归 |
| B 数据与模型 | ✅ 新数据集来源/许可登记完整、划分可追溯、交叉污染检查、错误分类统计完成、新模型与 v0.2.1 同条件对比（英文路线） |
| C 软件部署 | 🟡 Linux ✅；Android/Windows 设备测试 🔴 待真机 |
| D 许可证 | ✅ 代码/数据/权重三层分离，未授权权重不发布，状态分立管理 |

## 3. 关键数据

| 指标 | 值 | 说明 |
| --- | ---: | --- |
| 中文 test CER（开发参考集） | 0.2928 | v0.2.1 冻结基线 |
| IAM test CER（锁定集） | **0.374** | 英文专用模型（基线 0.9802 → −62%） |
| IAM val CER | 0.3190 | 模型选择依据（早停） |
| 错误分析（IAM test） | 替换 39,184 / 漏 17,619 / 多 1,165 | o↔a、m↔n 为主（48px 小字形）；数字错误率 0.92（样本仅 243 字符） |
| 统一混合模型 | ❌ 淘汰 | 中文 val 崩至 1.37–1.54（灾难性干扰，记录于训练报告） |

## 4. 阻塞与下一步

1. **真机验收**（Android §9.1 / Windows §9.2）：清单齐备、构建绿色，等待设备。
2. **中文锁定测试集**：待用户笔记（授权后）或未使用 HWDB 书写者子集。
3. **英文模型精度**：错误分析指向小字形问题——提高输入高度（64/96px 多尺度）与 IAM 全量数据是下阶段主要手段；数字错误需专门平衡采样。
4. **公式/版面准确率**：需人工标注（工具与流程就绪）。
5. **CUDA 性能异常**：诊断开关就绪，待真实 GPU 采集。
