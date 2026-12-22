# 版面恢复评测（LAYOUT_EVALUATION_REPORT）

更新时间：2026-12-20 · 第五阶段 §7.2

## 1. 现状（如实）

- 版面结构指标（区域检测准确率/F1/IoU/阅读顺序/段落列表表格恢复）**均未评估**：无人工版面标注。
- 已有自动版面链路：XY-cut 几何版面 + PP-DocLayoutV3 神经版面（可选），第三阶段真实 8 页实测 313 块、271 节点全部归属。
- 规划要求的"文字识别准确 ≠ 版面恢复准确"分层评估框架已在 `../models/MODEL_EVALUATION.md` §1.2/§1.4 定义，待标注后启用。

## 2. 待标注数据

- `testdata/layout_annotations/`（gitignored）：按页标注块类型（标题/段落/列表/公式/图片/表格/批注）与阅读顺序，`annotation_kit.py layout` 支持逐块 verify/finalize。
- DocLayNet 候选已登记（印刷文档为主，与手写笔记分布不同，仅作辅助研究）。

## 3. 导出回归（§7.3）

见 `EXPORT_REGRESSION_REPORT.md`（自动化校验持续执行）。
