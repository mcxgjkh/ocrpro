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

- 模型：RapidLaTeXOCR ONNX（encoder 89.0 MB / decoder 50.9 MB / image_resizer 39.0 MB / tokenizer 24 KB，SHA-256 已登记，Apache-2.0/MIT 归属说明见 `../architecture/MODEL_REGISTRY.md`）。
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

## 0g. 真实 8 页样本 × 用户提供参考（迭代 46，非独立核实）

**参考来源与状态**：用户上传 `识别结果.md`（`## Page 1..8` 分段，约 7,951 字符）。导入为本地 gitignored 参考（`testdata/real/user_mixed_01/references_provided/`），`reference_status = user_provided`、`verified = false`，因为文件来源（人工转写或其它模型输出）未独立核实。以下 CER/WER 属于**用户提供参考下的评估基线**，不得与 `verified_human` 统计混用；进入正式准确率前需用户确认该参考为人工核实（改为 `verified_human`）或提供修订版。

**运行**：当前 C++ 原生引擎（迭代 42 默认：接缝拼接、低内存会话、长边 2048；ORT 1.18.1；Linux x64 CPU 沙箱），单进程每模型处理 8 页；逐页文本读取顺序拼接后计算 CER（Unicode NFKC 去空白）与拉丁词 WER。工具：`tools/import_provided_reference.py`、`tools/evaluate_real.py`。

| 模型 | 节点(8页) | 8页耗时 | 峰值 RSS | CER | 拉丁 WER | 逐页 CER 范围 |
| --- | --- | --- | --- | --- | --- | --- |
| PP-OCRv6 small（默认 0.08） | 271 | 15.97 s | 584 MiB | 0.2222 | 0.3457 | 0.124–0.376 |
| PP-OCRv6 small（RSI 调优 0.28） | 271 | 11.03 s | 585 MiB | **0.2038** | **0.2707** | 0.114–0.368 |
| PP-OCRv6 medium | 286 | 42.44 s | 1023 MiB | 0.2283 | **0.3333** | 0.152–0.402 |
| PP-OCRv5 server | 295 | 43.86 s | 1572 MiB | 0.2421 | 0.4295 | 0.136–0.391 |
| PP-OCRv6 tiny | 254 | 8.03 s | 394 MiB | 0.2605 | 0.5944 | 0.189–0.351 |
| PP-OCRv5 mobile | 314 | 16.98 s | 510 MiB | 0.2800 | 0.5035 | 0.216–0.406 |
| PP-OCRv4 | 416 | 20.45 s | 562 MiB | 0.4751 | 0.9162 | 0.353–0.589 |

- 结论：v6 small 综合最佳（CER 最低、耗时约 v6 medium 的 38%、内存约 57%）；v6 tiny 最快最省但拉丁词错误明显更高；v4 在该手写样本上明显落后。Windows 默认模型顺序已改为 v6 small → medium → v5 server → tiny → v5 mobile → v4；Android 保持 v6 tiny 优先（轻量）。
- **未达成**规划 17.2 的「CER ≤ 5%」挑战目标（当前最好 22.2%，且参考未独立核实）；误差主要来自手写连笔/词级拆分与参考格式差异（参考含 Markdown 结构清洗）。**检测召回率仍需框级人工标注**，本报告不给出检测召回；`tools/benchmark_native.py` 记录耗时/RSS。
- 手写专用模型与英文 Transformer 仍缺实测（未接入）。

## 0h. 真实样本公式块实测（迭代 49）

- V6 small 8 页布局识别出 3 个 Formula 块（第 2/4/8 页各 1 个），RapidLaTeXOCR 后端 3/3 输出非空 LaTeX，0 失败；含模型加载 4.84 s、峰值 RSS 335 MB。
- LaTeX 质量：3 个输出中仅 1 个括号平衡（可转 OMML，含 4 个重音结构），另 2 个由模型输出本身存在花括号不平衡（balance=+1），转换器按设计回退为可编辑 LaTeX 文本而非编造公式结构；DOCX 校验通过。
- 结论：真实样本公式识别链路跑通但准确度无核实参考答案（公式块真值未标注），复杂公式输出仍不稳定，需保留原图复核。

## 0i. RSI 调优：检测框扩张扫描（迭代 50，user_provided 参考）

在 v6 small + 真实 8 页上扫描 `OnnxTextDetectorConfig.box_expand`（识别裁剪框按字高向外扩张的比例）与阈值组合，其余参数默认（thresh 0.3 / box_thresh 0.5 / max_side 2048 / 低内存会话）：

| 配置 | 节点 | CER | 拉丁 WER |
| --- | --- | --- | --- |
| 默认 box_expand=0.08 | 271 | 0.2222 | 0.3457 |
| 0.12 | 271 | 0.2181 | 0.3228 |
| 0.16 | 271 | 0.2132 | 0.3060 |
| 0.20 | 271 | 0.2120 | 0.2972 |
| 0.24 | 271 | 0.2074 | 0.2813 |
| 0.28 | 271 | 0.2038 | 0.2707 |
| 0.32 | 271 | 0.2048 | 0.2672 |
| 0.36 | 271 | 0.2030 | 0.2601 |
| thresh 0.25 / box 0.45 | 270 | 0.2211 | 0.3492 |
| box 0.20 + thresh 0.25 / box 0.45 | 270 | 0.2105 | 0.2928 |

- 收益在 0.28 后趋平（0.32/0.36 的 CER 变化 <0.001，但过度扩张可能吞入相邻行），选取 **0.28** 为新默认（`OnnxDetectorConfig` 与 CLI 均更新），C++ 单测与合成基准（5 场景召回 1.00）无回归。
- 该参数基于 user_provided 参考（未独立核实）选择，存在对单一样本过拟合风险；需在独立核实的多份手写样本上复核后再锁定。

## 0j. 分语言独立评估（迭代 53，第二阶段 P1）

### 真实 8 页样本 × `user_provided` 参考（字符脚本过滤，与切分无关）

工具 `tools/evaluate_language.py`：zh=仅 CJK 字符、en=仅 ASCII 字母数字、other=符号、all=全部；按阅读顺序整页比较。**参考为其他工具生成、未独立核实，不计入正式准确率。**

| 模型 | 中文 CER | 英文 CER | 英文 WER | 符号 CER | 整体 CER |
| --- | --- | --- | --- | --- | --- |
| PP-OCRv6 small | **0.2186** | **0.1517** | **0.2707** | 0.3736 | 0.2038 |
| PP-OCRv6 medium | 0.2767 | 0.1767 | 0.3333 | 0.3724 | 0.2283 |
| PP-OCRv5 server | 0.2656 | 0.1841 | 0.4295 | 0.4486 | 0.2421 |
| PP-OCRv6 tiny | 0.3723 | 0.1946 | 0.5944 | 0.4401 | 0.2605 |
| PP-OCRv5 mobile | 0.3723 | 0.2104 | 0.5035 | 0.4873 | 0.2800 |
| PP-OCRv4 | 0.6063 | 0.4031 | 0.9162 | 0.5163 | 0.4751 |

（参考字符数：zh 1171 / en 4681 / other 827 / all 6679）

### 合成手写风格分语言集（`verified_synthetic`，**不代表真实手写**）

`tools/build_language_eval.py` 用 LongCang（中文手写风格）、Caveat / Patrick Hand（英文手写风格，OFL-1.1）与 NotoSerifCJK（印刷对照）渲染 4 组各 120/120/120/60 行；`tools/evaluate_language_sets.py --rec <model>` 走新增的 **整行识别模式**（`ocrpro_cli rec-lines`，每图视为一行，排除检测粒度干扰）。

| 模型 | zh CER | en CER | mixed CER | 印刷对照 CER | 行完全匹配（zh/en/mixed/印刷） |
| --- | --- | --- | --- | --- | --- |
| PP-OCRv6 medium | **0.1643** | 0.0268 | 0.2441 | 0.0000 | 0.617 / 0.900 / 0.408 / 1.000 |
| PP-OCRv6 small | 0.1786 | **0.0247** | **0.2168** | 0.0000 | 0.608 / 0.900 / 0.442 / 1.000 |
| PP-OCRv5 server | 0.1774 | 0.0289 | 0.2396 | 0.0015 | 0.617 / 0.875 / 0.383 / 0.983 |
| PP-OCRv4 | 0.1952 | 0.0364 | 0.2805 | 0.0000 | 0.525 / 0.808 / 0.333 / 1.000 |
| PP-OCRv5 mobile | 0.2060 | 0.0445 | 0.2714 | 0.0030 | 0.533 / 0.850 / 0.325 / 0.967 |
| PP-OCRv6 tiny | 0.2488 | 0.0429 | 0.2676 | 0.0015 | 0.458 / 0.792 / 0.317 / 0.983 |

- 结论：印刷体全部接近 0，**手写风格合成集上中文 CER 0.16–0.25、英文 0.025–0.045、混合 0.22–0.28**，混合行明显最难；真实样本（`user_provided`）上中文 0.22–0.61、英文 0.15–0.40，**两者不可互相替代**（规划 5.5/13.2）。
- 检测粒度影响：同一批合成行用"检测+识别"评估时 v5 mobile 印刷对照 CER 高达 0.613（单行被拆成词框），改用整行识别后为 0.003 —— 说明**评估识别模型必须固定行粒度**。
- 仍缺：中文/英文手写**真实**独立核实评估集；手写专用模型与英文 Transformer 未接入。

## 0k. 神经版面分析实测（迭代 56，第二阶段 P4）

- 模型：PP-DocLayoutV3 ONNX（Apache-2.0，130,502,049 B，SHA-256 `45bf7175…`），DETR，800x800 输入，25 类标签；预处理按 `inference.yml`（resize 800x800、0..1 归一化、`im_shape=[h,w]`、`scale_factor=[800/h,800/w]`）。
- C++ 接入：`engine/layout/onnx_layout_detector.*` + `apply_neural_layout`；阈值 0.35。
- 真实 8 页（v6 small 检测+识别 + 神经版面）：**51 个版面块（49 paragraph + 2 heading），271 个节点全部归属到块**，文本 CER/WER 不变（0.2038 / 0.2707），总耗时 16.93 s，峰值 RSS 1.45 GB。
- 未测：**版面分类准确率与阅读顺序准确率**（无版面真值标注）；公式区域未被识别为 formula 块（模型在该手写样本上倾向 text）。

## 1. 当前可用的评估结论

| 评估项 | 结果 | 数据来源 | 可否代表真实手写 |
| --- | --- | --- | --- |
| 经典检测召回（IoU≥0.5） | 5 场景均 **1.000** | `testdata` 合成基线 8 页（`verified_synthetic`） | ❌ 否，合成渲染字体 |
| 预处理+检测耗时 | 4.83 ms/页 | 同上 | ❌ 否，仅非 ML 阶段 |
| 中文 CER / 英文 CER / 英文 WER | 用户提供参考（`user_provided`，未独立核实）：v6 small 调优后整体 CER **0.2038** / 拉丁 WER 0.2707；原始 0.08 基线为 CER 0.2222 / WER 0.3457（0g、0i） | 8 页真实样本 × `user_provided` 参考 | ⚠️ 仅参考基线，非 verified |
| 置信度提醒漏标率 / 误标率 | 真实样本（user_provided）：校准前查准 0.955/查全 0.151（22/271 标黄）；校准后阈值需重调 | 见第 5 节 | ⚠️ 参考未核实 |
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

详见 `../architecture/MODEL_REGISTRY.md`。已下载并核对 SHA-256、且已用 C++ 原生引擎实测兼容的模型：PP-OCRv4（RapidOCR 1.4.4）、PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium（均 Apache-2.0）。仍为未验证候选：中文手写专用模型、英文 Transformer 手写模型、公式识别模型、版面分析模型、深度复核模型（`license_checked=false`，未下载）。

## 5. 置信度校准现状（迭代 41 / 46）

- 算法：`Calibrator::fit()`（Platt scaling，logit(raw) 逻辑回归，L2 向 identity 收缩），支持 `model|kind` 与通配回退；CLI `--calibration` 加载。拟合工具 `tools/fit_calibration.py` 默认仅接受 `verified*` 参考，`--allow-status user_provided` 可显式接受用户提供参考并在报告中标注非核实。
- 节点正确性定义：节点规范化文本与最相近参考行（或相邻两行拼接）的字符错误率 ≤ 0.20（`--node-cer-threshold`）。此定义与整页 CER 不同，仅用于校准采样。
- **合成验证页基线（已提交，仅合成）**：`ml/models/calibration/ppocrv6-small-synthetic-platt.json`，8 页 28 节点、节点准确率 0.679；全局 a=0.493 b=-0.751，ECE 0.258→0.122，Brier 0.270→0.203；查全 0→0.778、查准 0.368（19/28 被标）。
- **真实样本基线（用户提供参考，未独立核实，已提交为候选）**：`ml/models/calibration/ppocrv6-small-user-provided.json`，基于调优前输出拟合（v6 small 8 页 271 节点、节点准确率 0.487，139 错误）；检测框扩张调至 0.28 后节点准确率升至 0.517（130 错误）：
  - 参数：仅全局 `*` a=0.196 b=-0.533（按类参数样本 24/76/163 过拟合，迭代 48 移除）；配套阈值 `high=0.52 / medium=0.45 / low=0.35` 写入同一 profile。
  - 全局 ECE 0.400→0.075，Brier 0.391→0.245。
  - 使用：`ocrpro_cli recognize out.json --det ... --rec ... --model-id ppocrv6-small-onnx --calibration ml/models/calibration/ppocrv6-small-user-provided.json images...`。真实 8 页端到端实测（调优前输出）：High 57 / Medium 176 / Low 32 / VeryLow 6，复核 **38/271**，查准 **0.921**、查全 **0.252**（校准前 22/271 查准 0.955/查全 0.151）；在框扩张 0.28 的调优后输出上同一 profile 复核 **24/271**（High 96 / Medium 151 / Low 21 / VeryLow 3），查准 **0.917**、查全 **0.168**（用调优后数据重新拟合会使 Platt 斜率触底 0.05、区分度不足，故保留原参数）。
  - 修复记录：CLI 末尾曾用默认阈值重复 `apply()` 覆盖校准分级（导致 269/271 被标黄）；已改为传入 profile 阈值。`--model-id` 必须与 profile 的 `model_id` 一致，否则按设计回退 identity。
  - 结论：profile 与阈值有效但样本仅一份且参考未独立核实、查全偏低；**未设为生产默认**，待参考核实/扩充后重拟合与阈值标定。

## 6. 下一步评估计划

1. 接入至少一个真实中文/英文手写识别模型（ONNX Runtime）。
2. 用用户真实笔记（≥每场景 20 页，覆盖潦草/倾斜/阴影/混合语言）建立核实标注集。
3. 产出首份分组 CER/WER/行匹配/检测召回/公式准确度报告，并归档每次模型输出到 `testdata/model_outputs/`。
4. 拟合各模型校准参数，报告黄色提醒的查准率、查全率与跨语言偏差。

## 公式识别运行时一致性（第三阶段迭代 70）

- 对象：本地真实 8 页样本中经版面识别的 13 个 Formula 块（6 页）。C++ `ocrpro_cli formula` 使用 RapidLaTeXOCR ONNX 运行时识别：13/13 产生非空 LaTeX。
- 与 Python 工具链对比：修正 Python 侧 RGB/BGR 通道顺序后，C++ 输出与 Python 输出 **13/13 逐字符一致**（合成公式页亦一致）。仅说明运行时实现一致，不代表内容正确。
- **未计算公式准确率**：缺少 `verified_human` 公式标注；按规划不得将模型输出本身当作真值。

