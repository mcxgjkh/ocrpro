# 第五阶段实施计划（STAGE5_PLAN）

依据第五阶段规划书 · 优先级顺序：数据审计 → 模型评估 → 训练改进 → Linux 工程测试 → Android/Windows 真机 → 最终验收

## 可立即执行（Linux）

| 编号 | 任务 | 交付物 | 状态 |
| --- | --- | --- | --- |
| 5-1 | 第四阶段成果核对与基线冻结 | STAGE4_AUDIT_REPORT.md、../models/BASELINE_MODEL_MANIFEST.json、STAGE5_BASELINE.md | ✅ 迭代 88 |
| 5-2 | IAM 英文数据接入（Teklia/IAM-line，hf-mirror 渠道）+ 许可登记 + 转换 | datasets/registry 更新、../datasets/DATASET_PROVENANCE.json、tools/convert_iam.py | ✅ 迭代 89/90 |
| 5-3 | 错误分析体系（字符级统计/混淆/分项） | tools/error_analysis_stage5.py + ../evaluation/ERROR_ANALYSIS_REPORT.md | ✅ 工具完成（迭代 89）；报告待混合模型评估后生成 |
| 5-4 | 中英混合训练实验（域平衡回放，防遗忘） | STAGE5_TRAINING_REPORT.md | 🔄 运行中 |
| 5-5 | 私有数据安全接口 | private_data/ + tools/check_private_data.py | ✅ 迭代 90 |
| 5-6 | 公式/版面/导出评测框架 | FORMULA/LAYOUT/EXPORT_REGRESSION 报告 | ✅ 迭代 91（准确率阻塞于人工标注） |
| 5-7 | Linux 完整测试与稳定性 | LINUX_STAGE5_TEST_REPORT.md | ✅ 迭代 91 |
| 5-8 | 模型许可审计与发布门禁 | ../models/MODEL_LICENSE_AUDIT.md、../models/MODEL_RELEASE_GATE.md | ✅ 迭代 91 |
| 5-9 | 最终报告与文档同步 | STAGE5_REPORT.md、README/PROJECT_STATUS/MODEL_CARD 更新 | 待混合实验完成后 |

## 阻塞项（不绕过、不影响其他任务）

| 项 | 阻塞原因 | 处理 |
| --- | --- | --- |
| Android/Windows 真机验收 | 无真机/桌面（规划 §9 留最后） | 等设备；CI 构建持续绿色，验收清单已在规划 §9 |
| 中文锁定测试集 | 第四阶段官方 test 已作开发参考 | 计划：用户真实笔记（授权后）或保留 HWDB 书写者子集；记录于 BASELINE_MODEL_MANIFEST.test_set_policy |
| 公式/版面准确率 | 无 verified_human 标注 | 工具与流程就绪；MathWriting/CROHME 待许可核查 |
| 用户笔记 | 用户尚未提供 | 接口已就绪（private_data/），不作为前置条件 |
