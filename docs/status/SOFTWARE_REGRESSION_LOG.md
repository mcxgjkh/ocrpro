# 软件回归日志（SOFTWARE_REGRESSION_LOG）

每次样本回归记录模型、CER/WER、参考状态与结论。真实样本与参考仅本地保存。

| 日期 | 模型 | CER | 拉丁 WER | 参考状态 | 结论 |
| --- | --- | --- | --- | --- | --- |
| 2026-12-19 | v6 small | 0.2038 | 0.2707 | ['user_provided'] | baseline |

## 回归流程（规划 12.1 / P7）

1. `scripts/run_regression.sh`：C++ 单测 → 真实 8 页原生识别 → `tools/evaluate_real.py` 指标 → `tools/error_analysis.py` 错误分类 → 与 `benchmarks/results/regression_baseline.json` 比较（默认容差 +0.01 CER），结果追加到本文件。
2. 真实样本与参考只存在于本地 gitignored 目录；缺失时脚本明确跳过，不伪造数据。
3. 失败回滚：`scripts/rollback.sh --apply <ref>`（必须显式给出目标，工作区有未提交修改时拒绝执行）。
4. CI：`.github/workflows/training-ci.yml` 覆盖训练工程单测、字体校验、小规模冒烟训练与 ONNX 导出元数据检查。
