# 测试样本库（testdata）

目录结构与项目规划 14.4 一致：

```
testdata/
├── original/
│   ├── chinese/         中文样本
│   ├── english/         英文样本
│   ├── mixed/           中英混合样本
│   ├── formula/         公式样本
│   ├── complex_layout/  复杂版面（双栏）样本
│   └── pdf/             扫描版 PDF 样本
├── references/          参考标注（每条都带 reference_status）
├── provisional_labels/  AI 临时标注（不得作为准确率真值）
├── verified_human/      人工核实的逐行转写（本地，git 忽略）
├── pseudo_labels/       AI 预标注（本地，git 忽略，不是真值）
├── detection_annotations/  文本框标注（本地，git 忽略）
├── layout_annotations/     版面类别标注（本地，git 忽略）
├── formula_annotations/    公式区域与 LaTeX 标注（本地，git 忽略）
├── model_outputs/       每次评估的模型输出（git 忽略，本地保存）
└── reports/             自动生成的测试报告（git 忽略）
```

## 当前样本的来源与可信级别

目前 `original/` 下的 8 张图片与 1 个 PDF 由 `tools/generate_synthetic_dataset.py`
用系统字体渲染生成（`source: synthetic_generated`），参考文本为**生成时已知的真值**，
因此标记为 `verified_synthetic`。它们只用于：

- 管线回归测试（版面、坐标、导出、置信度流程）；
- 在真实模型接入后作为可重复的流程冒烟样本。

**它们不是真实学生手写样本，任何基于这些样本的数字都不得当作真实手写识别准确率汇报。**
用户提供的真实笔记应放入 `original/` 对应场景目录，并在人工核对后把
`reference_status` 标为 `verified`，才能进入 `tools/ocr_metrics.py` 的准确率统计。

## 重新生成合成样本

```bash
python3 tools/generate_synthetic_dataset.py
```

## 真实手写标注（第三阶段任务 1）

真实笔记的预标注、逐项核实（框/版面/公式）、`finalize` 与内容哈希版本清单由
`tools/annotation_kit.py` 完成，流程与隐私约束见 `docs/LOCAL_ANNOTATION.md`。
`testdata/verified_human/` 等目录内容已被 `.gitignore` 排除，只保留空目录占位。
