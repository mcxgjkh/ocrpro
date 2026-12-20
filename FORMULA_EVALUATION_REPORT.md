# 公式识别评测（FORMULA_EVALUATION_REPORT）

更新时间：2026-12-20 · 第五阶段 §7.1 · 工具：`tools/formula_eval.py`（CER / 完全匹配 / LaTeX 结构解析检查）

## 1. 现状结论（如实）

- **公式识别准确率仍未评估**：没有 `verified_human` 公式标注（需要人工逐条核对 LaTeX 真值），规划禁止用模型自身输出充当真值。
- 已有能力：
  - C++ 运行时识别（`IFormulaRecognizer`/`OnnxFormulaRecognizer`，CLI `formula`、C ABI、JNI/PInvoke）；
  - `tools/formula_eval.py`：对带 `reference_latex`/`predicted_latex` 的 JSONL 输出符号级 CER、表达式完全匹配率、空预测率、LaTeX 结构有效率（括号配平 + begin/end 环境配对），单测 3 项；
  - ODM Formula 块自动回填（失败标 `unrecognized` 不编造）。
- 第三阶段一致性数据（非准确率）：真实样本 6 页 13 个 Formula 块，C++ 与 Python 工具链输出 13/13 逐字符一致（仅证明两条实现链路等价）。

## 2. 评测集建设方案（按规划 §7.1 类别）

| 类别 | 数据来源 | 状态 |
| --- | --- | --- |
| 数字/英文字母/希腊字母/上下标/分数/根式/积分求和/矩阵/括号/多行/混排 | 用户笔记人工标注（授权后）或 MathWriting 离线化子集 | 🔴 待标注/待授权 |
| MathWriting | https://github.com/google-research/google-research/tree/master/mathwriting（在线笔迹为主，CC BY-NC-SA 4.0） | 待评估：与发布方案相容性需书面确认后才能用于训练 |
| CROHME | TC11 注册 + Zenodo | 待注册；各年份许可单独核查 |

## 3. 评估流程（标注到位后即可执行）

1. 人工标注：`testdata/formula_annotations/`（gitignored）逐块 `reference_latex`，`annotation_kit.py` finalize 才算 `verified_human`。
2. 运行：`ocrpro_cli formula` 生成预测 → `tools/formula_eval.py --jsonl` → 指标写入本文件。
3. 指标：符号级 CER、表达式完全匹配率、LaTeX 结构有效率、区域检测准确率（配合版面评估）。
