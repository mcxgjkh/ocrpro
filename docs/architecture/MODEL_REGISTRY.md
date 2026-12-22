# 模型注册表（MODEL_REGISTRY）

机器可读版本：`ml/models/model_registry.json`。  
**重要**：RapidOCR PP-OCRv4 以及 PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium 共 6 个模型包均已核查许可证（Apache-2.0，依据 RapidOCR 3.10.1 wheel 的 `MODEL_LICENSES.md`）、登记每个文件的真实大小、SHA-256 与直链下载 URL，并已实际下载核对哈希一致；模型二进制不入库。其余条目仍为 `status=candidate`、`license_checked=false`、`files=[]`。所有已登记模型因缺少人工核实标注的 CER/WER，状态保持 `candidate`（`ModelRegistry::is_deployable()` 只检查许可证门禁，可返回 true）。`tools/fetch_models.py --model <id>` 支持 wheel 与直链两种安装方式（直链带 HTTP Range 断点续传、SHA-256 校验失败清理）。

## 模型状态机（规划第十一部分）

`experimental → training → validated → deployment_ready → production`，另有 `blocked`。

- `experimental`：仅登记，未完成技术验证。
- `training`：正在训练/微调。
- `validated`：许可证核查 + SHA-256 核对 + 引擎实测运行通过。**不等于准确率达标**（`accuracy_verified=false`）。
- `deployment_ready`：通过独立核实准确率门槛，可作为默认模型 —— **当前没有任何模型达到该状态**。
- `production`：线上默认模型 —— 当前为空。
- `blocked`：禁止使用。

当前 10 个条目：8 个 `validated`（技术验证）、2 个 `experimental`（自研合成模型、手写专用候选）。**由于缺少人工核实标注，没有模型进入 `deployment_ready` 或 `production`。**

## 记录字段（与 C++ `ModelDescriptor` 一致）

模型名称、版本、文件大小、语言能力、适用场景、推理框架、支持平台、支持硬件、模型来源、许可证、测试准确率（CER/WER/样本数）、测试速度（硬件/ms 每页）、所需内存、所需显存、许可证核查状态与说明、状态。

## 候选清单

| ID | 类别 | 语言 | 运行时 | 平台 | 文件（大小） | 状态 | 许可证核查 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| rapidocr-ppocrv4-onnx | 通用（中文/英文/混合） | zh, en | onnxruntime | Windows, Android, Linux | det 4.52 MiB + rec 10.36 MiB + cls 0.56 MiB（PyPI wheel） | candidate（真实样本可推理） | 是（Apache-2.0） |
| ppocrv5-mobile-onnx | 通用（移动） | zh, en | onnxruntime | Android, Windows, Linux | det 4.60 MiB + rec 15.86 MiB（直链） | candidate（C++ 实测兼容） | 是（Apache-2.0） |
| ppocrv5-server-onnx | 通用（高精度） | zh, en | onnxruntime | Windows, Linux | det 84.04 MiB + rec 80.66 MiB（直链） | candidate（C++ 实测兼容） | 是（Apache-2.0） |
| ppocrv6-tiny-onnx | 通用（移动） | zh, en, chinese_cht, japan | onnxruntime | Android, Windows, Linux | det 1.74 MiB + rec 4.28 MiB（直链） | candidate（C++ 实测兼容） | 是（Apache-2.0） |
| ppocrv6-small-onnx | 通用（均衡） | zh, en, chinese_cht, japan | onnxruntime | Windows, Android, Linux | det 9.47 MiB + rec 20.25 MiB（直链） | candidate（C++ 实测兼容） | 是（Apache-2.0） |
| ppocrv6-medium-onnx | 通用（高质量） | zh, en, chinese_cht, japan | onnxruntime | Windows, Linux | det 59.24 MiB + rec 73.08 MiB（直链） | candidate（C++ 实测兼容） | 是（Apache-2.0） |
| handwriting-zh-specialized | 中文手写专用 | zh | onnxruntime | Windows | — | candidate | 否 |
| rapid-latex-ocr-onnx | 公式（LaTeX） | latex | onnxruntime | Windows, Android, Linux | 4 文件（约 170 MiB，直链） | candidate（合成样例可推理） | 是（MIT，PyPI 元数据标 Apache-2.0 已注明） |
| pp-doclayoutv3-onnx | 版面分析（DETR，25 类） | zh, en, multilingual | onnxruntime | Windows, Linux | inference.onnx 124.5 MiB（直链） | candidate（C++ 实测接入） | 是（Apache-2.0） |

## 分层规划（对应规划 4.2 / 4.3）

- Windows：A 快速（tiny/轻量）、B 高质量（small/medium + 手写专用）、C 专业（公式/复杂版面可并用）、D 深度复核（可关闭、单独下载，结果只作候选，不覆盖 OCR 原始输出）。
- Android：轻量中文/英文/混合模型 + 必要公式能力；不默认下载 Windows 专业大模型。

## 接入前检查清单

1. 核实权重许可证允许分发/商用/修改/再训练，记录来源 URL 与核查说明，`license_checked=true`。
2. 记录每个文件大小与 SHA-256（`ModelFile`），下载后必须校验通过才安装。
3. 在真实核实样本上测 CER/WER、速度、内存/显存，填入 `accuracy`/`speed`。
4. 通过 `ModelStore`（C++）/`ModelDownloadService`（C#）安装并激活，保留上一版本以便回滚。
5. 将评估记录写入 `../evaluation/OCR_EVALUATION.md` 后再把状态改为 `verified`。

## RapidOCR PP-OCRv4 ONNX 实测记录

- 来源：PyPI `rapidocr_onnxruntime==1.4.4`（wheel 内含 det/rec/cls 三个 ONNX 模型，Apache-2.0）。
- 文件与 SHA-256：见 JSON 条目（det 4.75MB、rec 10.86MB、cls 0.59MB）。
- 运行：`tools/onnx_ocr.py`（可选依赖，不把模型提交进仓库）→ `ocrpro_cli layout` → `ocrpro_cli export`。
- 真实 8 页样本结果：359 个文本节点；每页 1.08–1.66 s（Linux x64 CPU）；原始置信度均值 0.866（High 140 / Medium 187 / Low 30 / VeryLow 2）；版面块 318（paragraph 292 / formula 13 / list 5 / heading 3）。
- 限制：无人工核实转写，CER/WER 未计算；尚未接入 C++ 原生后端与 Android/Windows 应用 UI。

## PP-OCRv5 / PP-OCRv6 ONNX 实测记录（迭代 35）

- 来源：PyPI `rapidocr==3.10.1` 的 `rapidocr/default_models.yaml`（模型文件托管于 ModelScope `RapidAI/RapidOCR` 标签 `v3.10.0`），许可证声明见同 wheel `dist-info/licenses/MODEL_LICENSES.md`：`default_models.yaml` 登记的 PP-OCRv3/v4/v5/v6 全部检测/识别/分类权重均为 Apache-2.0。
- 已下载并核对 SHA-256 一致：`ch_PP-OCRv5_det_mobile.onnx`、`ch_PP-OCRv5_rec_mobile.onnx`、`ch_PP-OCRv5_det_server.onnx`、`ch_PP-OCRv5_rec_server.onnx`、`PP-OCRv6_det_tiny.onnx`、`PP-OCRv6_rec_tiny.onnx`、`PP-OCRv6_det_small.onnx`、`PP-OCRv6_rec_small.onnx`、`PP-OCRv6_det_medium.onnx`、`PP-OCRv6_rec_medium.onnx`（大小与哈希见 JSON）。
- 与现有 C++ 原生后端兼容性：检测输入为动态 `NCHW`，识别输入固定高 48、动态宽，输出 `[N,T,C]`，且 ONNX 元数据内嵌 `character` 词表（v5 mobile 18385 类、v6 tiny 6906 类），无需外部词典文件。
- 真实样本第 1 页（Linux x64 CPU，ORT 1.18.1，含进程启动与模型加载）：
  - PP-OCRv5 mobile：49 个区域/节点，2.42 s，峰值 RSS 557 MB；
  - PP-OCRv6 tiny：36 个区域/节点，0.83 s，峰值 RSS 357 MB。
  - 仅单页初步冒烟，不代表精度对比；完整多模型对比与置信度/校准见 `../evaluation/OCR_EVALUATION.md`（迭代 36+）。

## 模型门禁与证据（第三阶段任务 4，迭代 64）

`tools/model_gate.py` 将模型状态明确区分为 `artifact_verified / runtime_verified / benchmark_verified / deployment_ready / production / experimental`，输出 `ml/models/model_gate_report.json` 与 `../models/MODEL_GATE_REPORT.md`。

- 证据位置：`ml/models/gate_evidence/<model_id>.json`（`--init-evidence <id>` 生成模板）；缺失证据即对应门禁失败。
- `deployment_ready` 必须同时满足 7 条：许可证、文件完整（存在本地文件时重算 SHA-256）、引擎运行时证据、独立测试集 `verified_human` 评估、跨书写者达到门槛、速度达标、无不可接受回归；`production` 还需人工批准。
- `user_provided_unverified`、`pseudo_label`、`verified_synthetic` 参考**绝不能**计入 `benchmark_verified`（工具硬性拒绝）。
- 当前结果：9 个 `artifact_verified`（9 个模型文件哈希在本地全部复核通过；`handwriting-zh-specialized` 无文件/无许可证）、8 个 `runtime_verified`（公式模型仅在 Python 工具链验证，未计）、0 个 `benchmark_verified`、0 个 `deployment_ready`、0 个 `production`、2 个 `experimental`（自研 CTC-CRNN 与手写专用候选）。

