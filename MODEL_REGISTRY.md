# 模型注册表（MODEL_REGISTRY）

机器可读版本：`ml/models/model_registry.json`。  
**重要：当前没有任何模型被标记为可部署。** 所有条目 `status=candidate`、`license_checked=false`、`files=[]`，即未下载、未核查许可证、未做精度/速度测试。`ModelRegistry::is_deployable()` 会拒绝这些条目，避免违反规划 13.3「未经检查的模型不能直接打包发布」。

## 记录字段（与 C++ `ModelDescriptor` 一致）

模型名称、版本、文件大小、语言能力、适用场景、推理框架、支持平台、支持硬件、模型来源、许可证、测试准确率（CER/WER/样本数）、测试速度（硬件/ms 每页）、所需内存、所需显存、许可证核查状态与说明、状态。

## 候选清单

| ID | 类别 | 语言 | 运行时 | 平台 | 状态 | 许可证核查 |
| --- | --- | --- | --- | --- | --- | --- |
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
