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

## 0c. 六模型真实样本对比（迭代 36，2026-12-19，临时参考，非核实准确率）

运行方式：C++ 原生 `ocrpro_cli recognize`（ORT 1.18.1，Linux x64 CPU 沙箱），同一进程一次加载模型并顺序处理 8 页真实样本，`/usr/bin/time` 记录总耗时与峰值 RSS；每个模型输出本地 gitignored ODM（`testdata/real/user_mixed_01/model_outputs/`）。

| 模型 | 节点数(8页) | 总耗时 | 平均/页 | 峰值 RSS | 对临时共识参考 CER | WER | 备注 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| PP-OCRv4（RapidOCR 1.4.4） | 429 | 14.88 s | 1.86 s | 1113 MiB | 0.369 | 0.900 | 旧基线，行切分偏碎 |
| PP-OCRv5 mobile | 354 | 12.93 s | 1.62 s | 1142 MiB | 0.304 | 0.629 | 移动档 |
| PP-OCRv5 server | 323 | 47.60 s | 5.95 s | 4707 MiB | 0.279 | 0.563 | 高精度档；内存需优化 |
| PP-OCRv6 tiny | 258 | 6.12 s | 0.77 s | 679 MiB | 0.350 | 0.745 | 最快最省；Android 轻量首选 |
| PP-OCRv6 small | 296 | 12.94 s | 1.62 s | 1180 MiB | 0.272 | 0.471 | 均衡档 |
| PP-OCRv6 medium | 293 | 34.56 s | 4.32 s | 2087 MiB | 0.269 | 0.475 | 质量档 |

> **以上 CER/WER 不是真实手写准确率**：参考由 6 个模型输出按几何重叠聚类后取文本中位数生成（`tools/provisional_eval.py`），8 页共 570 行中仅 272 行为高一致共识、298 行为分歧行，且 `reference_status` 全部为 `provisional_*`（未被人工核实）。数值仅用于模型横向排序与回归监测，`OCR_EVALUATION.md` 第 1 节与任何对外口径不得将其表述为真实 CER/WER。`evaluate` 输出中的 `verified_reference` 为 `false`。

## 0c-2. 分块边界拼接与低内存优化（迭代 42，同机复测）

变更：① `merge_tile_boxes` 从仅 IoU 去重升级为「跨块接缝拼接」：仅当两框来自相邻分块、分别贴住共享接缝两侧、同行/同列（重叠≥60%、高度/宽度比≤2.2）且容差 ≤12px 时合并，同块内不同词与不同行不合并；② `OnnxTextDetector` 增加长边上限（默认 2048，`--det-max-side`）与低内存会话（禁用 ORT CPU arena/memory pattern，`--det-low-memory 0` 可关闭）；③ CLI 新增 `--det-max-side`、`--det-low-memory`。

| 模型 | 迭代36 8页耗时 / RSS / 节点 | 迭代42 8页耗时 / RSS / 节点 | 变化 |
| --- | --- | --- | --- |
| PP-OCRv6 small | 12.94 s / 1180 MiB / 296 | 12.81 s / 655 MiB / 271 | RSS −44%；节点减少来自接缝片段合并（第1页 40→39） |
| PP-OCRv6 tiny | 6.12 s / 679 MiB / 258 | 5.42 s / 392 MiB / 254 | RSS −42%，耗时 −11% |
| PP-OCRv5 mobile | 12.93 s / 1142 MiB / 354 | 16.18 s / 521 MiB / 314 | RSS −54%，耗时 +25%（低内存会话重复分配开销；可用 `--det-low-memory 0` 换速度） |

- 合成验证页基准无回归：检测召回 5 场景均 1.00，平均 4.85 ms/页（仅预处理+经典检测）。
- 注意：真实样本节点数为无核实标注的工程观察，不能当作召回率；低内存默认值对 v5 server/v4 也生效，v5 server 的大内存问题预计同比例缓解但未重测。

## 0d. 人工核实闭环（工具已就绪）

1. `python3 tools/provisional_eval.py build --inputs name=odm.json ... --out provisional_reference.json` 生成临时参考（本地，gitignored）。
2. `export-review --ref provisional_reference.json --out review.csv` 导出逐行核对表；人工填写 `accept_1_or_0` 或 `corrected_text`。
3. `apply-review --ref provisional_reference.json --review review.csv --out verified_reference.json`：被确认/更正的行标记为 `verified_human`。
4. `evaluate --ref verified_reference.json --model ...`：当参考全部由核实行组成时输出 `verified_reference: true`，才可写入正式 CER/WER 并进入 `OCR_EVALUATION` 准确率统计。当前**尚未收到人工核对结果**。

## 0e. 公式模块（迭代 39，仅为合成样例冒烟）

- 模型：RapidLaTeXOCR ONNX（encoder 89.0 MB / decoder 50.9 MB / image_resizer 39.0 MB / tokenizer 24 KB，SHA-256 已登记，Apache-2.0/MIT 归属说明见 `MODEL_REGISTRY.md`）。
- 合成样例（matplotlib mathtext 渲染）：`E = mc^2` → `E=m c^{2}`（0.12 s）；`F = ma` → `F=m{\partial}`（'a' 误识）；二次公式根式分式出现多处字符混淆（'a'→'\partial'、'ac'→'\partial c'）。
- 结论：后端可运行且输出可被 OMML 转换/Word XML 校验；**公式识别准确度未测量**（无人工核实公式标注），复杂公式不可靠，需保留原图提示复核。
- 端到端：公式块裁剪 → LaTeX → DOCX `<m:oMathPara>`，`validate_exports.py` 与 python-docx 打开校验通过。

## 0f. 端到端原生基准（迭代 45）

工具：`tools/benchmark_native.py --models ppocrv6-tiny-onnx ppocrv6-small-onnx rapidocr-ppocrv4-onnx --images page-1.png page-2.png`。按共享注册表定位已安装模型，单进程加载后识别，记录墙钟时间、峰值 RSS 与节点数。

真实样本前 2 页（Linux x64 CPU，ORT 1.18.1，迭代 42 低内存默认开启）：
- PP-OCRv6 tiny：1.36 s / 2 页（0.68 s/页），峰值 RSS 345 MiB，68 节点；
- PP-OCRv6 small：3.39 s / 2 页（1.70 s/页），峰值 RSS 528 MiB，73 节点；
- PP-OCRv4：4.09 s / 2 页（2.05 s/页），峰值 RSS 519 MiB，111 节点。
数字仅代表该沙箱 CPU，不含 GPU/手机；节点数不表示准确率。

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

## 4. 模型候选

详见 `MODEL_REGISTRY.md`。已下载并核对 SHA-256、且已用 C++ 原生引擎实测兼容的模型：PP-OCRv4（RapidOCR 1.4.4）、PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium（均 Apache-2.0）。仍为未验证候选：中文手写专用模型、英文 Transformer 手写模型、公式识别模型、版面分析模型、深度复核模型（`license_checked=false`，未下载）。

## 5. 置信度校准现状（迭代 41）

- 算法与评测：`Calibrator::fit()`（Platt scaling，logit(raw) 上的逻辑回归，L2 向 identity 收缩）与 `expected_calibration_error`；支持 `model|kind` 独立参数与通配回退。
- 拟合工具：`tools/fit_calibration.py` 仅接受 `reference_status` 以 `verified` 开头的参考（`verified_synthetic` 可用，临时标注被拒绝），逐节点按「规范化文本是否出现在参考文本中」判定正确性，输出与 C++ `Calibrator::from_json` 兼容的 JSON，并报告 ECE/Brier/黄色提醒查准查全。
- 已提交参数（**仅合成验证页，不代表真实手写**）：`ml/models/calibration/ppocrv6-small-synthetic-platt.json`，模型 `ppocrv6-small-onnx`，数据为 8 张渲染合成页、28 节点、节点级准确率 0.679（9 个错误）。
  - 全局参数：`a = 0.4928`, `b = -0.7513`（样本 28）。
  - 全局：ECE 0.258 → 0.122，Brier 0.270 → 0.203。
  - 黄色提醒（校准后 < 0.75 触发）：未校准时 0/28 被标、错误召回 0；校准后 19/28 被标，错误召回 0.778（7/9），查准 0.368（真实错误很少，误标较多）。
  - 分组（n）：zh 8（ECE 0.395→0.273，Brier 0.351→0.099，提醒查准 0.80/查全 1.0）、en 14（ECE 0.250→0.210，提醒 0）、mixed 6（ECE 0.137，提醒 0）。样本过少，未写入分组参数（`--min-kind-samples 20`）。
- 使用：`ocrpro_cli recognize ... --calibration ml/models/calibration/ppocrv6-small-synthetic-platt.json`（已实测写入 `calibrator_id` 与分级）。
- 限制：参数来自渲染字体合成页，**不可直接当作真实手写置信度**；真实手写需在人工核实的 8 页样本上重新拟合（`provisional_eval.py apply-review` → 生成核实参考 → 收集节点正确性 → 拟合；流程尚未串接真实核实数据）。生产默认仍为 identity，直到有核实样本。

## 6. 下一步评估计划

1. 接入至少一个真实中文/英文手写识别模型（ONNX Runtime）。
2. 用用户真实笔记（≥每场景 20 页，覆盖潦草/倾斜/阴影/混合语言）建立核实标注集。
3. 产出首份分组 CER/WER/行匹配/检测召回/公式准确度报告，并归档每次模型输出到 `testdata/model_outputs/`。
4. 拟合各模型校准参数，报告黄色提醒的查准率、查全率与跨语言偏差。
