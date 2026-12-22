# 第四阶段成果审计（STAGE4_AUDIT_REPORT）

审计时间：2026-12-20T11:53:03+00:00 · 执行：第五阶段 P0 · 仓库：mcxgjkh/ocrpro

## 1. Git 与 CI 核对

- main HEAD = `e18f5c1`（"docs(stage4): record final green CI run"），工作区干净（0 个未提交文件）。
- `e484ddb` 是 CI 全绿的代码提交（最终模型 0.2.1），`e18f5c1` 是在其后追加 CI 终态记录的文档提交，无代码差异。
- 五条工作流在 `e484ddb` 上全部 success：Core #63 / Python Tools #33 / Training #15 / Android #55 / Windows #53（GitHub Actions 记录核对）。
- 第四阶段迭代 76–87 共 12 个功能/文档迭代，全部有独立提交。

## 2. 基线数值独立复核（哈希+日志交叉验证，非引用报告）

| 数值 | 报告值 | 复核来源 | 结果 |
| --- | --- | --- | --- |
| ONNX SHA-256 | `d86634cc…` | 实际文件重算 = MODEL_PROVENANCE = model_registry | ✅ 三处一致 |
| test CER | 0.2928 | `eval_stage4_aug_test.json`（samples 9838, exact 0.0253） | ✅ |
| val CER | 0.2878 | `stage4_hwdb2all_gnt16_aug/summary.json` best (epoch 19) | ✅ |
| 中文/混合 CER | 0.2913 / 0.3697 | 同上评估 JSON 的 languages 字段 | ✅ |
| 参数量/词表 | 1,755,745 / 4,239 字符 | 训练 summary（arch svtr_lite, charset 1.1） | ✅ |
| 8 页 4 线程耗时 | 9.37 s（基准中位） | `benchmarks/results/linux_cpu_benchmark.json`；0.2.1 端到端复跑 9.15 s | ✅ |

## 3. 发现并已修复的文档不一致

1. ~~STAGE4_REPORT §6 门禁段落把 v0.2.1 的 test CER 写成 0.2993~~ → 更正为 0.2928（0.2993 是 0.2.0 的历史值）。
2. ~~PROJECT_STATUS P5 行写 0.2993~~ → 更正为 0.2928。
3. ~~训练测试数 13 与 16 并存~~（README/STAGE4_REPORT）→ 统一为 16。
4. ~~STAGE4_REPORT §2 写"数据增强当前未实现"与 §4.2 写已实现矛盾~~ → 统一为已实现并记录对照结果。
5. ~~STAGE4_REPORT §1/§4.2 与 MODEL_EVALUATION 头部残留"进行中"~~ → 更新为完成态。
6. 中文/混合 CER 的"不同版本"实为 0.2.0（0.2979/0.4536→后为 0.3697）与 0.2.1（0.2913/0.3697）两个模型版本的历史记录，已在文档中标注版本归属，不算错误。

## 4. 测试集使用纪律审查

- 模型选择（best.pt）始终基于 **val**（书写者隔离划分），未用 test 早停。
- 但官方 HWDB2.x test 在第四阶段被用于 3 次实验对照评估（0.6519 → 0.2993 → 0.2928），增强续训的决策参考了 test 对比 → **该测试集已失去锁定测试集资格，标记为"开发参考集"**（`../models/BASELINE_MODEL_MANIFEST.json::test_set_policy`）。
- 锁定测试集计划：英文用 IAM-line 官方 writer-independent test（本阶段接入，训练全程不接触）；中文锁定集待用户真实笔记（授权后）或未使用的 HWDB2.x 书写者子集建立。任何 deployment_ready 声明前必须有锁定测试集结果。

## 5. 结论

第四阶段交付物（模型 v0.2.1、ONNX、溯源、门禁、报告）经哈希与日志交叉验证一致；文档不一致已全部修复；基线已冻结为 v0.2.1（`STAGE5_BASELINE.md`）。进入第五阶段后续任务。
