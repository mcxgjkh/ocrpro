# 模型注册表（MODEL_REGISTRY）

机器可读版本：`ml/models/model_registry.json`。  
**重要**：除下文注明的 RapidOCR PP-OCRv4 外，其余条目均为 `status=candidate`、`license_checked=false`、`files=[]`（未下载、未核查许可证、未测试）。RapidOCR 条目已核查许可证（Apache-2.0，来自 wheel METADATA）并登记 3 个模型文件的 SHA-256，但模型二进制不提交进仓库；状态仍为 `candidate`（缺真实核实标注的 CER/WER）。`ModelRegistry::is_deployable()` 会拒绝这些条目，避免违反规划 13.3「未经检查的模型不能直接打包发布」。

## 记录字段（与 C++ `ModelDescriptor` 一致）

模型名称、版本、文件大小、语言能力、适用场景、推理框架、支持平台、支持硬件、模型来源、许可证、测试准确率（CER/WER/样本数）、测试速度（硬件/ms 每页）、所需内存、所需显存、许可证核查状态与说明、状态。

## 候选清单

| ID | 类别 | 语言 | 运行时 | 平台 | 状态 | 许可证核查 |
| --- | --- | --- | --- | --- | --- | --- |
| rapidocr-ppocrv4-onnx | 通用（中文/英文/混合） | zh, en | onnxruntime | Windows, Android, Linux | candidate（已实测推理） | 是（Apache-2.0） |
| ppocr-v5-ch | 中文手写/印刷 | zh | paddle_inference | Windows, Android | candidate | 否 |
| ppocr-v6-tiny | 通用（移动） | zh, en | onnxruntime | Android, Windows | candidate | 否 |
| ppocr-v6-small | 通用（均衡） | zh, en | onnxruntime | Windows | candidate | 否 |
| handwriting-zh-specialized | 中文手写专用 | zh | onnxruntime | Windows | candidate | 否 |
| formula-ocr-v1 | 公式（LaTeX） | latex | onnxruntime | Windows, Android | candidate | 否 |
| layout-doc-v1 | 版面分析 | zh, en | onnxruntime | Windows | candidate | 否 |

## 分层规划（对应规划 4.2 / 4.3）

- Windows：A 快速（tiny/轻量）、B 高质量（small/medium + 手写专用）、C 专业（公式/复杂版面可并用）、D 深度复核（可关闭、单独下载，结果只作候选，不覆盖 OCR 原始输出）。
- Android：轻量中文/英文/混合模型 + 必要公式能力；不默认下载 Windows 专业大模型。

## 接入前检查清单

1. 核实权重许可证允许分发/商用/修改/再训练，记录来源 URL 与核查说明，`license_checked=true`。
2. 记录每个文件大小与 SHA-256（`ModelFile`），下载后必须校验通过才安装。
3. 在真实核实样本上测 CER/WER、速度、内存/显存，填入 `accuracy`/`speed`。
4. 通过 `ModelStore`（C++）/`ModelDownloadService`（C#）安装并激活，保留上一版本以便回滚。
5. 将评估记录写入 `OCR_EVALUATION.md` 后再把状态改为 `verified`。

## RapidOCR PP-OCRv4 ONNX 实测记录

- 来源：PyPI `rapidocr_onnxruntime==1.4.4`（wheel 内含 det/rec/cls 三个 ONNX 模型，Apache-2.0）。
- 文件与 SHA-256：见 JSON 条目（det 4.75MB、rec 10.86MB、cls 0.59MB）。
- 运行：`tools/onnx_ocr.py`（可选依赖，不把模型提交进仓库）→ `ocrpro_cli layout` → `ocrpro_cli export`。
- 真实 8 页样本结果：359 个文本节点；每页 1.08–1.66 s（Linux x64 CPU）；原始置信度均值 0.866（High 140 / Medium 187 / Low 30 / VeryLow 2）；版面块 318（paragraph 279 / formula 31 / list 5 / heading 3）。
- 限制：无人工核实转写，CER/WER 未计算；尚未接入 C++ 原生后端与 Android/Windows 应用 UI。
