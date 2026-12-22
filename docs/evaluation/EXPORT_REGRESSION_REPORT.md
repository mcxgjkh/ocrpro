# 导出回归报告（EXPORT_REGRESSION_REPORT）

更新时间：2026-12-20 · 第五阶段 §7.3 · 环境：Linux 沙箱（5 vCPU，无 GPU）

## 1. 自动化回归结果（本轮实跑）

管线：真实 CLI `recognize`（v6-small det + 基线 v0.2.1 rec，3 页：中文笔记/中英混合/公式合成页）→ `export` DOCX 与 PDF → `tools/validate_exports.py`。

| 检查项 | 结果 |
| --- | --- |
| DOCX 可打开（python-docx） | ✅ ok，12 段落，text_length 86 |
| **黄色低置信度标记不得进入导出** | ✅ highlight_count = 0 |
| PDF 可解析（pypdf） | ✅ ok，3 页，文本可提取 |
| validate_exports 总体 | ✅ ok=True，issues=[] |

- 说明：合成打印页上 v0.2.1（真实手写域模型）输出噪声属预期——本回归验证的是**导出链路完整性**（文件合法、结构正确、无黄色标记泄漏），不是识别质量（质量评估见 ../models/MODEL_EVALUATION.md 的 CASIA/IAM 指标）。
- C++ 单测中的导出测试（DOCX/PDF 往返、OMML、Image 块嵌入、CFF/OTF 回退）共 10 项持续通过（97 项 C++ 测试）。

## 2. 规划 §7.3 清单覆盖

| 项 | 状态 |
| --- | --- |
| DOCX 可继续编辑 | ✅（python-docx 打开 + 既有单测） |
| PDF 排版正确 | ✅ 自动校验（复杂表格结构导出为文字流的限制见 KNOWN_ISSUES） |
| 表格结构 | 🟡 文字化导出（表格结构恢复本身待版面标注评估） |
| 公式正常展示 | ✅ LaTeX→OMML 子集单测；完整公式准确率待标注 |
| 多页顺序 | ✅ 3 页导出顺序正确（单测覆盖） |
| 保真可搜索 PDF | ✅ 既有单测 + 校验 |
| 黄色标记仅编辑界面 | ✅ highlight_count=0 |
