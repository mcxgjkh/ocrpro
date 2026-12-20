# 模型门禁报告（MODEL_GATE_REPORT）

生成时间：2026-12-20T13:41:24+00:00；由 `tools/model_gate.py` 从模型注册表与 `ml/models/gate_evidence/*.json` 生成。

## 状态区分

- `artifact_verified`：许可证核查通过 + 模型文件清单完整（本地文件存在时重新计算 SHA-256 一致）。
- `runtime_verified`：有 C++ 引擎运行时推理通过的证据。
- `benchmark_verified`：在**人工核实**（`verified_human`）参考上有独立测试集指标。`user_provided_unverified` / `pseudo_label` / `verified_synthetic` 一律不算。
- `deployment_ready`：7 项门禁条件全部满足（license_ok、artifacts_ok、runtime_ok、independent_eval_ok、cross_writer_ok、speed_ok、regression_ok）。
- `production`：`deployment_ready` 且有人工书面批准（`promotion.approved_by`）。
- `experimental`：注册表状态为 experimental/training/blocked，或 artifact 门禁未通过。

汇总：共 12 个模型；artifact_verified 11、runtime_verified 10、benchmark_verified 2、deployment_ready 0、production 0、experimental 4。

| 模型 ID | 注册状态 | artifact | runtime | benchmark | deployment_ready | production | experimental | 未满足条件 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| rapidocr-ppocrv4-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| handwriting-zh-specialized | experimental | — | — | — | — | — | ✅ | license_ok, artifacts_ok, runtime_ok, independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ppocrv5-mobile-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ppocrv5-server-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ppocrv6-tiny-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ppocrv6-small-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ppocrv6-medium-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| rapid-latex-ocr-onnx | validated | ✅ | — | — | — | — | — | runtime_ok, independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| ocrpro-ctc-crnn-synthetic | experimental | ✅ | ✅ | — | — | — | ✅ | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| pp-doclayoutv3-onnx | validated | ✅ | ✅ | — | — | — | — | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| stage4-hwdb2all-svtrlite | experimental | ✅ | ✅ | ✅ | — | — | ✅ | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |
| stage5-iam-en-svtrlite | experimental | ✅ | ✅ | ✅ | — | — | ✅ | independent_eval_ok, cross_writer_ok, speed_ok, regression_ok |

## 说明

- 当前没有任何模型满足 `deployment_ready`：缺少 `verified_human` 参考下的独立测试集评估、跨书写者证据、速度门槛与回归证据。
- 通过 ONNX 导出或合成数据测试不构成 `benchmark_verified`；本表由工具自动计算，不写入手工结论。
- 补齐证据：`python3 tools/model_gate.py --init-evidence <model_id>` 生成证据模板，在 `ml/models/gate_evidence/<model_id>.json` 中登记真实证据后重新运行本工具。

