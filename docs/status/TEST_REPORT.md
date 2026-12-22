# 测试报告（TEST_REPORT）

执行时间：2026-12-19（UTC+8，迭代 61 汇总）  
环境：Ubuntu 24.04 x86_64，g++ 13.3，CMake 3.28 / Ninja，Python 3.11（Pillow、pypdf 6.21、python-docx 1.2），.NET SDK 6.0.301

## 1. 构建

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

结果：成功（退出码 0）。产物：`build/libocrpro_core.a`、`build/libocrpro.so`、`build/ocrpro_core_tests`、`build/ocrpro_bench`。

## 2. C++ 单元测试

```bash
./build/ocrpro_core_tests
```

结果：**87 tests, 0 failed, 0 checks failed**（迭代 61）。

| 模块 | 测试数 | 覆盖要点 |
| --- | --- | --- |
| ODM | 7 | 序列化往返、编辑保留原文、撤销恢复标志、版本拒绝、坐标逆变换、几何 |
| 置信度 | 6 | 阈值边界、提醒标记与荧光笔分离、Platt 拟合降低 ECE、JSON/回退查找、ECE |
| 图像 | 15 | 解码/PNG 往返、灰度、缩放、旋转中心映射、裁剪、Otsu/自适应阈值、去阴影、中值/锐化、倾斜估计、方向、透视、分块覆盖、框合并、管线不改原图 |
| 检测 | 4 | 文本行召回、空白/噪点拒绝、远距列不合并、页面边框/横线过滤（真实扫描鲁棒性） |
| 模型管理 | 5 | SHA-256 NIST 向量与文件一致、注册表许可证门禁、安装/校验/激活/回滚/删除保护/失败清理、Replay/注册表、运行时探测 |
| 版面 | 5 | 标题/列表/公式分类、XY-cut 双栏、块结构、段落间距、缩进层级 |
| 管线 | 4 | 端到端 ODM、级联与失败回退、旋转坐标映射、分块边界 |
| DOCX | 4 | 样式/列表/表格/分页/转义、高亮策略、布局帧、ZIP 文件导出 |
| PDF | 3 | 字体/ToUnicode 结构、保真图像+不可见文字、非法请求拒绝 |
| C ABI | 2 | 版本/错误、编辑/导出/撤销/空参 |

## 3. Python 单元测试

```bash
python3 -m unittest discover -s tools/tests -v
```

结果：**54 tests, OK**（含训练工程 9 项、错误分类 2 项）（指标 6 + 导出校验 3 + PDF 导入 2 + ONNX 工具 3 + 模型获取/直链续传 6 + ODM 校验 3 + 临时标注评估 5 + 公式后端 5 + 校准拟合 4 + 基准工具 2 + 提供参考导入 2 + 真实评估 3 等）。

## 4. .NET 核心测试（Linux 上真实调用 libocrpro.so）

```bash
OCRPRO_LIBRARY_PATH=$PWD/build/libocrpro.so dotnet run --project apps/windows/tests/OCRPro.Core.Tests
```

结果：**10 组全部通过**（可选真实模型组需设置 OCRPRO_TEST_* 环境变量）：
1. 原生库版本与文档编辑/确认/撤销；
2. 原生导出 DOCX/PDF 文件头检查；
3. ODM 模型 JSON 往返；
4. 文档仓库原子保存/备份/清缓存不删文档；
5. 模型下载、SHA-256 校验、Range 断点续传、错误哈希拒绝、回滚；
6. 共享模型注册表加载（仅 license_checked，直链解析，候选排除）；
7. 逐文件 URL 模型下载；
8. 原生 ONNX 引擎 P/Invoke 端到端（env 可选）；
9. PDF 原生文字层提取与文字层 ODM 构建。

## 5. 导出集成校验

```bash
python3 tools/validate_exports.py --docx /tmp/ocrpro_test_export.docx \
  --pdf /tmp/ocrpro_test_text.pdf --expect "牛顿运动定律" --expect "F = ma" --json
python3 tools/validate_exports.py --pdf /tmp/ocrpro_test_fidelity.pdf --fidelity \
  --expect "牛顿运动定律" --json
```

实测结果：
- 文字版 PDF：1 页；pypdf 提取文本含 `一、牛顿运动定律 / 物体在不受外力时保持静止。 / • 第一条要点 / 2. 第二定律 / F = ma`。
- 保真 PDF：1 页，MediaBox 300×225pt（400×300px @96DPI），图像 XObject 计数 1，文字层可提取。
- DOCX：python-docx 打开成功，含 9 个段落（Heading 1 / Normal / List Paragraph / Formula）与 1 个表格；默认导出中仅真实荧光笔与未识别公式警告为黄色，低置信度提醒不输出。

## 6. 基准（合成基线，仅预处理+经典检测）

```bash
./build/ocrpro_bench --testdata testdata --out benchmarks/results/bench_latest.json
```

结果（8 页合成样本，900×620 等）：

| 指标 | 数值 |
| --- | --- |
| 平均耗时/页 | 4.85 ms（迭代 42 复测，预处理+检测） |
| 峰值常驻内存 | 14.0 MB |
| 检测召回（IoU≥0.5） | chinese 1.00 / english 1.00 / mixed 1.00 / formula 1.00 / complex_layout 1.00 |
| 模型推理耗时 | 见 6f/6g（真实 ONNX 模型另有数据） |

说明：这是经典检测算法在**合成渲染样本**上的结果，不代表真实手写识别准确率。

## 6b. 用户真实样本（本地、不提交）诊断

用户提供 1 个 8 页扫描 PDF（中英混合词汇笔记，无原生文字层）。通过 `tools/import_pdf.py` 渲染为 150 DPI PNG，存于 gitignored 的 `testdata/real/user_mixed_01/`，**未提交、未上传**。

- 初始检测在真实页上退化为 1 个整页框（页边框/横线/噪点连通域被并入）。
- 修复后（细小噪点与横竖长线过滤、按有效连通域中位字高聚类行、保守碎片合并）第 1 页 44 个区域，8 页区域数 44/19/43/15/46/12/19/49（页面文本行约 15–25 行，仍有词级拆分/粘连，因无人工框标注未计算召回）。
- 合成基线检测召回保持 5 场景 1.00，56 项单测全通过。

## 6c. 真实样本 ONNX OCR 闭环（迭代 23）

依赖本地 `rapidocr_onnxruntime==1.4.4`（Apache-2.0，模型不提交）。命令：

```bash
python3 tools/onnx_ocr.py testdata/real/user_mixed_01/pages --out testdata/real/user_mixed_01/odm_raw.json
./build/ocrpro_cli layout .../odm_raw.json .../odm.json
./build/ocrpro_cli export .../odm.json /tmp/real_note.docx   # 与 .pdf
python3 tools/validate_exports.py --docx /tmp/real_note.docx --pdf /tmp/real_note.pdf
```

实测：8 页 → 359 节点；单页 1.08–1.66 s（Linux x64 CPU）；布局后 313 块（paragraph 292 / formula 13 / list 5 / heading 3），待复核 32；置信度 High 140 / Medium 187 / Low 30 / VeryLow 2；DOCX 325 段且默认导出无黄色高亮；PDF 8 页文本可提取。无核实转写，故**不计算 CER/WER**。

## 6d. GitHub Actions 结果

迭代 22 曾四条全部 success；迭代 40-44 期间修复了 Core ctest 工作目录（字体/校准 fixture 用编译期源码根路径，Windows 反斜杠转正斜杠）、Windows WinUI x:Bind 转换器/ColorHelper、Android SnapshotStateMap/Room 编译器插件等问题。当前计数：C++ 73、Python 40、.NET 8 组；**最终以最新提交的 Actions 实跑结果为准**（Android APK/WinUI 仅 CI 构建，未真机/桌面运行）。

## 6e. ODM 校验（迭代 27）

`tools/validate_odm.py` 检查版本、节点/块引用完整性、bbox/置信度范围、quad 点数、review_count 一致性。对真实样本 `odm.json` 输出 `ok: true, issue_count: 0`。

## 6f. C++ 原生 ONNX 全链路（迭代 28-33）

- 动态 ONNX Runtime 1.18.1 C API（MIT 头文件，`dlopen`/`LoadLibrary`，无链接依赖）；`OnnxSession` 元数据/推理；PP-OCRv4 rec 模型 6623 字符表、6625 类输出校验通过。
- `OnnxRecognitionEngine`（IRecognitionEngine）：48 高 NCHW 归一化+零填充、CTC greedy、概率/对数兼容；印刷行输出 "Force equals mass times acceleration." conf=0.959。
- `OnnxTextDetector`（ITextDetector）：DBNet 概率图阈值/膨胀/连通域框/回退原图；合成页 3 区域、真实第1页 59 区域。
- `ocrpro_cli recognize` 原生端到端第1页：67 节点/61 块、均值置信度 0.713、2.07 s、RSS 611 MB（本机 ONNX Runtime 1.18.1 + CPU）。
- C ABI `ocrpro_engine_*` + Android JNI/RecognitionService + Windows P/Invoke/OcrEngineService；C++ 与 .NET env-gated 端到端测试均通过（真实模型 P/Invoke 在 Linux 实测通过）。
- 限制：真实手写识别仍有错字、内存偏高、未计算 CER/WER（无人工核实标注）。

## 7. 未执行的测试（如实记录）

- Android Gradle/APK 构建、模拟器/真机测试：**未执行**（无 Android SDK/设备）。
- Windows WinUI 3 构建、Windows 原生 `ocrpro.dll`、安装包：**未执行**（无 Windows 主机）。
- 真实模型推理准确率（CER/WER）、置信度漏标/误标率、GPU/显存测试：**未执行**（无模型、无真实标注数据）。

## 6g. 迭代 35-45 增量测试摘要

- 模型清单：10 个 v5/v6 模型文件与公式模型 4 个文件实际下载，SHA-256 与 RapidOCR/Release 清单逐一一致；`fetch_models.py` 直链断点续传 + 错误哈希清理有单测与真实安装验证。
- 评估工具：`provisional_eval.py` 5 项单测（共识/分歧/核实流程/CER）；真实 8 页生成 570 行临时参考（272 共识/298 分歧，非核实），6 模型临时 CER 0.269–0.369。
- DOCX：图片块裁剪内嵌（python-docx 读出 1 个 inline shape 120px→1,143,000 EMU）、`preserve_layout` 坐标校准单测、LaTeX→OMML 单测（分数/根/上下标/希腊字母/失败回退）。
- PDF 字体：TrueType 子集单测 + 真实 8 页完整 TTC 导出（0.03 s、1239 字形 143 KB、pypdf 提取 8291 字符、fontTools 解析通过）；缺字体回退 STSong 单测。
- 检测：接缝拼接 3 项新单测；合成基准召回 5 场景 1.00；真实 8 页 v6 small RSS 1180→655 MiB。
- 校准：合成验证页 28 节点拟合全局参数，C++ 加载测试通过；ECE 0.258→0.122（非真实手写）。
- PDF 原生文字层：自有导出（回退字体与嵌入子集）与 reportlab ASCII85+Flate 2 页 PDF 提取通过；真实扫描样本正确返回无文字层。
- 最终本地命令：`./build/ocrpro_core_tests`（74 passed）、`python3 -m unittest discover -s tools/tests`（45 OK）、`dotnet run --project apps/windows/tests/OCRPro.Core.Tests`（8 组通过）。

## 8. 第三阶段首批（迭代 61）

- C++ 单元测试：`87 tests, 0 failed, 0 checks failed`（新增 3 项：检测/识别失败传播、部分区域失败不伪装成功、多页并行与串行输出一致）。
- 错误传播：检测器运行时失败通过调用级 `DetectResult.error` 抛出 `text detection failed: ...`；整页所有区域识别失败抛出 `text recognition failed: ...`，不再返回空页面；部分区域失败保留页面并计入 `stats.primary_failures`。检测器不再保存共享的 `last_error` 状态，避免多页并发下的数据竞争。
- 多页并发实测（真实 8 页，v6 small，Linux x64 CPU，ONNX Runtime 1.18.1）：

  | page-threads | 耗时 | 峰值 RSS | 输出一致性 |
  | --- | --- | --- | --- |
  | 1 | 10.54 s | 583 MB | 基线（8 页 271 节点） |
  | 2 | 11.81 s | 972 MB | 与串行逐节点文本一致 |
  | 4 | 8.96 s | 1755 MB | 与串行逐节点文本一致 |

  结论：CPU 上 ORT 已使用内部线程池，页面并发收益有限（4 线程 −15%），而内存随并发数近似线性增长；默认保持 `--page-threads 1`，仅在 GPU/多核余量场景按需开启，后续需增加内存/显存预算控制与 OOM 降级。
- Windows GPU 外部实测（用户提供，非本机运行）：`../platforms/WINDOWS_GPU_TEST_REPORT.md` 记录 RTX 2060 6GB / Win11 下 CUDA 可运行但 8 页 138 s（CPU 7.4 s）异常、DirectML 9.98 s；第三阶段代码新增 DirectML.dll 版本门禁（≥1.13，实测 1.15.4 可用、系统自带 1.8 失败）与 WinML 枚举。

## 9. 第三阶段迭代 62（Windows GPU 基准脚本）

- `scripts/run_windows_benchmark.ps1` 重写后经 PowerShell 7.4.6 语法解析通过；在 Linux 上用模拟 `ocrpro_cli` + mock CIM 对象实跑，输出 JSON 顶层含 `hardware/software/model/dataset/probes/runs`，`runs[]` 含实际 provider、`engine_info`、`fallback_reason`、`strict`、`seconds`、`nodes`、`peak_working_set_mb`、`cpu_time_s` 等字段，空 `nvidia_smi` 输出为 `[]`。
- 限制：`Get-CimInstance`/`nvidia-smi`/`DirectML.dll` 等 Windows 专属路径未在真实 Windows 上执行；需在 Windows 机器首次运行时校验 JSON。
- Python 单元测试 58 项（新增 4 项脚本静态契约测试）通过。

## 10. 第三阶段迭代 63（OOM 处理）

- 新增 `oom_error_classifier_matches_provider_messages`：CUDA/DirectML/bad_alloc/分配失败消息识别为 OOM，空串、Gelu 形状错误、未知 provider、含 "room" 的普通文本不误判。
- `OnnxTextDetector` 的 OOM 重试路径需真实 OOM 才能触发，未在本地构造（仅编译与正常路径回归）；正常路径真实第 1 页 v6 small：39 节点，文本与改动前逐节点一致。
- 当前 C++ 单元测试 88 项通过。

## 11. 第三阶段迭代 64（模型生产门禁）

- `tools/model_gate.py` 在真实注册表与 `OCRProData/Models` 上运行：10 个模型中 9 个 `artifact_verified`（本地文件 SHA-256 全部复核匹配），8 个 `runtime_verified`，0 个 `benchmark_verified` / `deployment_ready` / `production`，2 个 `experimental`。
- 新增 10 项单测：证据完整才可 `production`；`user_provided_unverified` 与 `verified_synthetic` 绝不计入 benchmark；独立测试集与 ≥2 书写者门槛；本地哈希不匹配判失败；缺失许可证/文件为 experimental；证据 `model_id` 不匹配抛错；模板初始化不覆盖。
- Python 单元测试 68 项通过。

## 12. 第三阶段迭代 65（ONNX typed 输入）

- 新增 `onnx_runtime_run_typed_int64_bool_inputs_with_formula_models_when_available`（env-gated：`OCRPRO_ONNXRUNTIME_LIB` + `OCRPRO_TEST_FORMULA_DIR`）：真实 encoder.onnx 以 float (1,1,32,32) 输入得到 context；decoder.onnx 以 int64 token id、bool mask、float context 三输入运行一步，输出 `[1,1,8000]`；int64 数据长度与 shape 不匹配时返回 `size mismatch` 错误。
- 当前 C++ 单元测试 89 项通过。

## 13. 第三阶段迭代 66（C++ 公式识别器）

- 新增 `engine/formula/formula_recognizer.{hpp,cpp}`：Pillow 兼容 8bpc 重采样（Bilinear/Lanczos-3）与 rapid_latex_ocr 预处理/后处理移植，`OnnxFormulaRecognizer`（resizer + encoder + 贪心 decoder + tokenizer.json）。
- 真实模型（env-gated）对合成公式页 `testdata/original/formula/formula_notes_01.png` 的 C++ 输出与 Python rapid_latex_ocr 输出逐字符一致；空白 64×64 图像返回 `blank formula image` 失败，不编造公式。
- `normalize_latex_whitespace` 8 条样例与 Python `post_process` 输出一致；`apply_formula_recognizer` 计数与 `unrecognized` 语义测试通过。
- 当前 C++ 单元测试 93 项通过。

## 14. 第三阶段迭代 67（公式 CLI + C ABI）

- CLI `formula`：对含 1 个 Formula 块（整页 bbox）的测试 ODM 运行真实模型，`candidates=1 recognized=1 failed=0 no_image=0`，输出的 `formula_latex` 与 Python rapid_latex_ocr 一致、`unrecognized=false`。
- C ABI 测试：`capi_formula_argument_validation`（空指针/非法参数返回错误）、`capi_formula_recognize_and_apply_when_model_available`（env-gated：内存图→LaTeX、ODM 回填计数与 JSON 字段）。
- 当前 C++ 单元测试 95 项通过。

## 15. 第三阶段迭代 68（公式平台绑定）

- .NET 测试新增 2 组：`formula_recognizer_rejects_missing_model_dir`（缺失模型目录必须抛错）、`formula_recognizer_applies_to_formula_block_when_models_available`（env-gated：真实模型对合成公式页回填，candidates=1 / recognized=1 / failed=0，JSON 含 `formula_latex` 与 `\begin{array}`）；共 12 组通过。
- Android JNI 新增 4 个公式函数与 Kotlin `FormulaService`；本地无 Android SDK，仅由 CI 构建验证（未真机运行）。
- C++ 95 项、Python 68 项（上一迭代结果，本迭代未改动 C++/Python 逻辑）。

## 16. 第三阶段迭代 69（本地标注工具）

- 新增 `tools/annotation_kit.py` 与 5 项单测：suggest 生成 pseudo_label（非人工真值）、verify/finalize 必须全部核实且提供 `verified_by`、坐标越界校验、manifest 的 SHA-256 与计数、CLI 端到端（suggest→verify→finalize→validate→manifest）。
- 新增 gitignored 标注目录与 `docs/LOCAL_ANNOTATION.md`；本地无真实人工标注，**未生成任何 verified_human 指标**。
- Python 单元测试 73 项通过。

## 17. 第三阶段迭代 70（公式预处理对齐与真实样本一致性）

- 对齐 PIL：RGB→L 使用四舍五入公式、float→uint8 使用截断；修正后合成公式页回归输出不变（95 项 C++ 测试通过）。
- 真实样本（本地处理）6 页 13 个公式块：C++ CLI `formula` 13/13 recognized；与 Python rapid_latex_ocr（修正 RGB→BGR 通道顺序后）输出逐字符一致 13/13。未记录/提交任何 LaTeX 文本；无 `verified_human` 公式标注，因此不计算公式准确率。
- Python 单元测试 73 项通过。

## 18. 第三阶段迭代 71（域平衡混合采样实验）

- 训练工程单测 10 项通过（新增 `test_domain_balanced_mixed_loader_weights`：权重和 3.0/3.0、epoch 采样数=主 split 长度、非混合模式无 sampler）。
- 真实训练：`finetune_handwriting_balanced_v1` 30 epoch、1513 s（CPU），`best.pt` epoch 27；评估 `val_hand_seen` CER 0.0799 / `val_hand_unseen` 0.4188 / `val_print` 0.0005。对照实验 2：0.0663 / 0.4177 / 0.3072。结论：域平衡混合几乎消除印刷域遗忘，跨书写者泛化未改善（合成数据边界）；不得作为真实手写准确率。

## 19. 第三阶段迭代 72（PDF 图片块与 CFF/OTF 回退）

- 新增 `pdf_text_export_embeds_image_blocks_when_page_image_available`：真实临时 PNG 页面原图 + Image 块，文本 PDF 内含 `/Subtype /Image`、`/Im1 Do`、`/XObject <<`；`embed_images=false` 时无 XObject。
- OTF（CFF）字体导出验证：`--font NimbusSans-Regular.otf` 导出成功（1638 B），自动回退 STSong 并写入 ToUnicode（`/FontFile2` 不存在）。CFF 字形子集嵌入未实现。
- 当前 C++ 单元测试 96 项通过。

## 20. 第三阶段迭代 74（ORT 日志与 Profiler 诊断）

- 新增 `onnx_session_writes_profile_file_when_requested`（env-gated：`OCRPRO_TEST_REC_MODEL`）：会话配置 `profile_prefix` 后，析构时生成 `prof*` JSON 文件，测试断言文件存在并清理。
- CLI `--ort-log-level`/`--ort-profile` 已接入 recognize（编译通过；本地通过 `OnnxSession` 级测试验证 profiling 落盘）。
- 当前 C++ 单元测试 97 项通过。
