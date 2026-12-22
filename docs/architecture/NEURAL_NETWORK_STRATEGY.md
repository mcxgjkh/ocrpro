# 神经网络策略（NEURAL_NETWORK_STRATEGY）

本文件记录 OCR Pro 的神经网络主线：哪些模型在生产路径、哪些是候选、缺口在哪里。
所有"实测"数字均来自本仓库命令的实际输出，参考状态（`verified_*` / `user_provided` / `provisional_*`）必须随数字一起引用。

## 1. 生产路径（实际运行的神经网络）

| 环节 | 实现 | 模型 | 状态 |
| --- | --- | --- | --- |
| 文字检测 | `OnnxTextDetector`（DBNet 后处理） | PP-OCRv4 / v5 mobile·server / v6 tiny·small·medium ONNX | 已在真实 8 页样本运行 |
| 文字识别 | `OnnxRecognitionEngine`（CTC 贪心 + 内嵌 `character` 词表） | 同上 | 已在真实 8 页样本运行 |
| 语言路由 | `engine/language/language_router` | 无模型（脚本统计），可挂语言专用识别模型 | 代码完成，专用模型未接入 |
| 置信度 | Platt 校准 + 阈值分级 | 无模型 | 候选参数，未设默认 |
| 公式 | `tools/formula_ocr.py`（RapidLaTeXOCR ONNX） | encoder/decoder/image_resizer | Python 工具链，未进 App 运行时 |
| 版面理解 | `OnnxLayoutDetector`（PP-DocLayoutV3）+ 几何回退 | PP-DocLayoutV3 ONNX | 已接入并实测（8 页 51 块）；分类准确率无真值 |

## 2. 模型候选与评估结论

- 通用 OCR：6 个 ONNX 模型已下载、SHA-256 核对、C++ 引擎实测兼容；真实样本（`user_provided` 参考）上 v6 small 最佳（CER 0.2038 / 拉丁 WER 0.2707），v4 最差（0.4751 / 0.9162）。详见 `../evaluation/OCR_EVALUATION.md` 0c/0g/0j。
- 合成手写风格分语言集（`verified_synthetic`，**不代表真实手写**）：zh CER 0.164–0.249、en 0.025–0.045、mixed 0.217–0.281。
- 中文手写专用模型、英文 Transformer 手写模型、版面模型、深度复核模型：**未接入**（无许可证可核验的 ONNX 制品）。

## 3. 自研训练主线

- 训练工程：`training/`（数据集、标注、模型、训练、评估、导出、量化、实验）。
- 自研模型：`training/models/ctc_crnn.py`（`count_parameters()` = **2,421,628** 参数，CPU 可训练），输入/输出与 PP-OCR 契约一致，可直接被 `OnnxRecognitionEngine` 加载。
- 实验记录：`../models/MODEL_EXPERIMENT_LOG.md`；训练说明：`DEEP_LEARNING_TRAINING.md`。
- 硬性边界：自研模型只用合成数据训练与验证，**不得声称真实手写准确率**；要升级为生产模型必须先通过独立核实评估（规划 5.7 / 11）。

## 4. 缺口

1. 真实手写核实标注（`verified_human`）与框级标注 → 正式 CER/WER 与检测召回。
2. 布局神经网络（PP-DocLayout / PP-Structure 类）与公式模型进运行时。
3. 手写专用模型与英文 Transformer 的许可证核查与实测。
4. VLM 复核（PaddleOCR-VL 等）需先验证部署环境，不得假设原生 Windows 可跑。
