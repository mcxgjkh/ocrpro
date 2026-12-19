# OCR 评估报告（OCR_EVALUATION）

日期：2026-12-18 · 状态：**尚无真实手写模型的准确率数据**

## 0. 真实模型闭环（RapidOCR PP-OCRv4 ONNX，2026-12-19）

- 模型：`rapidocr_onnxruntime==1.4.4` 内置 PP-OCRv4 det/rec/cls（Apache-2.0，SHA-256 见 MODEL_REGISTRY）。
- 样本：用户 8 页中英混合扫描 PDF（本地，未上传；无核实转写）。
- 输出：359 节点；1.08–1.66 s/页（Linux x64 CPU）；置信度均值 0.866，High 140 / Medium 187 / Low 30 / VeryLow 2；待复核 32。
- 结论：真实手写可被识别出词条级文本，但存在明显错字/粘连（目视抽样），且**无核实标准答案，CER/WER 仍未测量**。下一步需人工核对该 8 页建立 `verified` 参考。

## 0b. C++ 原生 ONNX 链路（迭代 30，2026-12-19）

- `ocrpro_cli recognize`（PP-OCRv4 det+rec ONNX，动态 ONNX Runtime 1.18.1）真实样本第 1 页：67 个检测区域/节点、61 个段落块、置信度均值 0.713、整进程 2.07 s、峰值 RSS 611 MB。
- 与 Python 参考链路（56 节点、单页 1.1–1.7s）相比召回区域更多但框切分更碎，内存偏高（需按规划 5.3 做输入限幅/内存复用/tiling 调优）。
- 原生识别文本存在明显错字（如 "optimization" 可对、"Construction" 变形），**无人工核实转写仍不计算 CER/WER**。

## 1. 当前可用的评估结论

| 评估项 | 结果 | 数据来源 | 可否代表真实手写 |
| --- | --- | --- | --- |
| 经典检测召回（IoU≥0.5） | 5 场景均 **1.000** | `testdata` 合成基线 8 页（`verified_synthetic`） | ❌ 否，合成渲染字体 |
| 预处理+检测耗时 | 4.83 ms/页 | 同上 | ❌ 否，仅非 ML 阶段 |
| 中文 CER / 英文 CER / 英文 WER | **未测量** | 无模型、无真实手写核实标注 | — |
| 置信度提醒漏标率 / 误标率 | **未测量** | 无模型输出与人工核对 | — |
| 公式识别准确度 | **未测量** | 无公式模型 | — |

> 规划 17.2 提出的「清晰可辨认手写中英文 CER ≤ 5%」是挑战目标，当前**未验证**，不得对外声称已达到。

## 2. 样本库现状

- `testdata/original/`：8 张合成图（`tools/generate_synthetic_dataset.py` 用系统字体渲染）+ 1 个扫描风格 PDF。
- `testdata/references/`：8 份参考 JSON，`reference_status = verified_synthetic`，`source = synthetic_generated`。
- 真实用户手写样本：**已收到 1 份 8 页中英混合扫描 PDF**（本地 `testdata/real/user_mixed_01/`，gitignored，未上传）。当前没有逐字核实标注，`reference_status=unverified`，**不用于计算 CER/WER**。人工核对后可建立 `verified` 参考进入统计。
- 真实样本检测诊断（无真值框，仅工程观察）：首版检测退化为整页单框；过滤页边框/横竖长线与噪点、改用稳健中位字高聚类后，8 页区域数为 44/19/43/15/46/12/19/49，仍存在词级拆分与个别粘连，需后续用人工框标注量化召回。
- `provisional_labels/`：AI 临时标注，指标工具默认**跳过**，不进入任何准确率统计。

## 3. 评估方法（工具已就绪）

`tools/ocr_metrics.py`：
- 字符错误率 CER：Unicode 规范化后编辑距离 / 参考字符数；
- 英文词错误率 WER：按空格分词编辑距离 / 参考词数；
- 行级完全匹配率：参考行在假设行中的多重集匹配比例；
- 检测召回：参考框与检测框贪心 IoU 匹配（默认 0.5）；
- `evaluate()` 按 `scenario` 分组，只统计 `reference_status ∈ {verified, verified_synthetic}`，并单列 `skipped_provisional`。

`tools/compare_results.py`：对比两次评估汇总，CER/WER 超过容差（默认 0.002）或检测召回下降超过 0.01 视为回归并返回非零退出码。

## 4. 模型候选（均未实测）

详见 `MODEL_REGISTRY.md`。候选：PP-OCRv5、PP-OCRv6 tiny/small/medium、中文手写专用模型、英文 Transformer 手写模型、公式识别模型、版面分析模型、深度复核模型。
所有模型状态均为 `candidate`，`license_checked=false`，未下载二进制、未做任何精度/速度测试。

## 5. 置信度校准现状

- 算法与评测：`Calibrator::fit()`（Platt scaling）在合成过置信分布上可降低 ECE（单测验证），支持 `model|kind` 独立参数与通配回退。
- 生产参数：**尚未拟合**；当前使用 identity 校准（`calibrated = raw`，`calibrated_id=identity`）。
- 接入真实模型后必须：按（模型, 语种, 文字类型）收集正确/错误样本 → 拟合参数 → 用独立验证集报告校准前后 ECE、黄色提醒精确率/召回率。

## 6. 下一步评估计划

1. 接入至少一个真实中文/英文手写识别模型（ONNX Runtime）。
2. 用用户真实笔记（≥每场景 20 页，覆盖潦草/倾斜/阴影/混合语言）建立核实标注集。
3. 产出首份分组 CER/WER/行匹配/检测召回/公式准确度报告，并归档每次模型输出到 `testdata/model_outputs/`。
4. 拟合各模型校准参数，报告黄色提醒的查准率、查全率与跨语言偏差。
