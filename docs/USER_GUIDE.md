# 使用说明

## 1. 当前版本能做什么

v0.1.0 是可构建、可测试的**核心引擎 + 平台骨架**版本：

- 能读取图片并完成非破坏性预处理与文本行检测（经典算法，无需模型）。
- 能通过 C ABI / C++ / C# / Python 工具操作 ODM 文档：编辑、确认、撤销、保存 JSON。
- 能把 ODM 导出为可编辑 DOCX、文字版 PDF、原稿保真 PDF（可搜索文字层）。
- 能校验模型文件 SHA-256、管理模型版本与回滚、检测本机是否存在推理运行时动态库。
- **尚不能识别真实手写内容**：推理后端与模型权重未接入，平台应用会明确提示而不是输出假结果。

## 2. 构建与测试

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ocrpro_core_tests
python -m unittest discover -s tools/tests
```

脚本：`scripts/build_engine.sh`、`scripts/run_unit_tests.sh`、`scripts/run_windows_tests.sh`、`scripts/run_ocr_benchmark.sh`、`scripts/validate_exports.sh`（Windows 对应 `.ps1`）。

## 3. 样本与评估

```bash
# 重新生成合成基线（8 图 + 1 PDF，均为合成渲染，不是真实手写）
python3 tools/generate_synthetic_dataset.py

# 运行预处理+检测基准
./build/ocrpro_bench --testdata testdata --out benchmarks/results/bench_latest.json
```

真实样本放入 `testdata/original/<scenario>/`，人工核对后写 `testdata/references/<id>.json`：

```json
{
  "id": "my_note_01",
  "scenario": "chinese",
  "image": "original/chinese/my_note_01.png",
  "reference_status": "verified",
  "reference_lines": ["第一行", "第二行"],
  "reference_text": "第一行\n第二行",
  "boxes": [{"x": 0, "y": 0, "w": 10, "h": 10}]
}
```

只有 `reference_status` 为 `verified` / `verified_synthetic` 才会进入 `tools/ocr_metrics.py` 的统计；`provisional` 会被跳过并计数。

## 4. 使用 C ABI（供平台/脚本集成）

头文件：`engine/capi/ocrpro_c_api.h`。典型流程：

```c
OcrproDocument* doc = ocrpro_document_from_json(json_utf8);
ocrpro_document_apply_edit(doc, 0, "n1", "修改后的文字");
ocrpro_document_confirm(doc, 0, "n2");
ocrpro_document_undo(doc);
ocrpro_export_docx(doc, "/path/out.docx", /*preserve_layout*/0, /*include_review*/0);
ocrpro_export_pdf(doc, "/path/out.pdf", /*fidelity*/0, NULL, 0);
char* json = ocrpro_document_to_json(doc, 2); ocrpro_free(json);
ocrpro_document_destroy(doc);
```

## 5. 导出规则

- **DOCX**：标题/段落/列表（项目符号与编号，含嵌套）/表格/公式文本；`preserve_layout=true` 时按原图坐标用页面框架定位。公式若 `unrecognized=true` 输出“公式未识别，请核对原图”占位。
- **文字版 PDF**：A4 重新排版，中文使用 CID 字体 `STSong-Light`，文本可搜索/复制。
- **原稿保真 PDF**：每页一张背景图 + 不可见可搜索文字层，页面尺寸 = 像素 × 0.75pt。
- **黄色高亮**：默认导出**不包含**低置信度提醒；原始荧光笔标记（`original_highlighter`）始终保留。

## 6. 平台应用现状

- **Android**：可导入图片到应用私有目录、查看文档列表、编辑/确认 ODM 节点、导出 DOCX/PDF；识别与 PDF 导入暂未接入（会提示原因）。需要 Android SDK 构建，当前未验证。
- **Windows**：WinUI 3 应用可打开 ODM 文档、编辑/确认/撤销、保存（原子写入+备份）、导出 DOCX/PDF；导入图片仅提示识别后端未接入。`OCRPro.Core` 与测试已在 Linux .NET 6 运行通过，WinUI 界面尚未在 Windows 构建。

## 6b. 部署真实模型与 ONNX Runtime

仓库不提交模型与推理运行时二进制，需按以下步骤部署后平台应用才能识别：

```bash
# 1) 下载并校验模型（RapidOCR PP-OCRv4，Apache-2.0）到 OCRProData/Models
python3 tools/fetch_models.py --model rapidocr-ppocrv4-onnx --out OCRProData/Models
# 2) 获取 ONNX Runtime 1.18.1 动态库（Windows / Linux / macOS）
powershell -File scripts/fetch_onnxruntime.ps1     # Windows: OCRProData/Runtime/onnxruntime.dll
bash scripts/fetch_onnxruntime.sh                  # Linux/macOS
# 3) 运行原生 CLI（任选环境变量指向动态库）
OCRPRO_ONNXRUNTIME_LIB=OCRProData/Runtime/libonnxruntime.so \
  ./build/ocrpro_cli recognize out.json \
  --det OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4/ch_PP-OCRv4_det_infer.onnx \
  --rec OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4/ch_PP-OCRv4_rec_infer.onnx \
  page1.png page2.png
```

- Windows App：`onnxruntime.dll` 放到 `OCRPro.App.exe` 同目录或设置 `OCRPRO_ONNXRUNTIME_LIB`；模型放到 `%LOCALAPPDATA%\OCRProData\Models\General\rapidocr-ppocrv4-onnx\1.4.4\`，导入图片即可识别。
- Android：`onnxruntime-android:1.22.0` 已随 APK 打包 `libonnxruntime.so`；在「模型」页点击「下载并校验模型」，目录内文件逐项 SHA-256 校验后安装（通用模型来自官方 CDN，自研手写模型见 6c）。
- 若运行时或模型缺失，应用会明确提示，不会输出假结果。

## 7. 常见问题

- **为什么导入图片后没有文字？** Android 需先在「模型」页安装至少一个通用模型（含文字检测）；未安装时应用会明确提示，不会输出假结果。
- **为什么导出的 PDF 在某些阅读器中文显示不一样？** 当前未嵌入字体文件，使用阅读器内置 CJK 字体替换；文本层提取已验证正常。计划后续嵌入 TrueType 并按需子集化。
- **能离线用吗？** 能。引擎与平台代码不含任何网络上传逻辑；仅点击下载模型时联网，识别全程离线。

## 6c. 自研手写模型（Android 模型页 · 第七阶段，仅限个人研究）

模型页「手写识别（自研，仅识别）」提供：

| 模型 | 数据/指标 | 大小 |
| --- | --- | --- |
| 自研中文手写 SVTR-Lite 0.2.1 (`stage4-hwdb2all-svtrlite`) | CASIA-HWDB2.x 官方 test CER 0.2928（实验） | 约 14 MB（rec.onnx + rec.onnx.data） |
| 自研英文手写 SVTR-Lite 0.1.0 (`stage5-iam-en-svtrlite`) | IAM 锁定 test CER 0.374（实验） | 约 14 MB（rec.onnx + rec.onnx.data） |

使用方法：
1. 先在「印刷文字（通用）」安装任意一个通用模型（如 PP-OCRv6 tiny），自研模型复用它做文字检测。
2. 自研模型卡片点「下载并校验模型」（来自 GitHub Release `personal-models-stage7`，逐文件 SHA-256 校验）；若手机访问 GitHub 不便，也可把 `rec.onnx` 与 `rec.onnx.data` 复制到手机存储，再点「从本机导入模型文件」多选这两个文件。
3. 安装后点「设为当前识别模型」，卡片出现「当前使用」标签即生效；之后识别即使用该模型。切回其他模型在对应卡片点「设为当前识别模型」即可。

注意：权重由项目作者在个人研究用途下提供，训练数据许可（CASIA-HWDB 学术、IAM 非商业）限制仍适用，不得再分发或商用；模型为实验状态，尚未在真机验证推理耗时。

**Windows 端**：Windows CI 的 `ocrpro-windows-x64` zip 已内置 PP-OCRv6 tiny（通用）与两个自研手写模型（`Assets/BundledModels/`），另外把 `onnxruntime.dll` 放到 `OCRPro.App.exe` 同目录即可。右上角「⋯ → 模型中心」在「通用 / 中文手写 / 英文手写」之间切换，自研手写模式同样复用通用模型的检测器。

## PDF 中文字体嵌入（迭代 40）

```bash
python3 tools/fetch_fonts.py --font wqy-microhei        # 下载 Apache-2.0 文泉驿微米黑 TTC（SHA-256 校验）
./build/ocrpro_cli export doc.json out.pdf --font OCRProData/Fonts/wqy-microhei.ttc
# 或在 ODM export_settings.pdf_font_path 中指定字体路径
```

- 支持 TrueType（`glyf`）`.ttf` 与 `.ttc`（face 0）；CFF/OpenType（`OTTO`）不支持的会回退 STSong-Light 并在导出中保留文字层。
- 导出时仅嵌入文档实际用到的字形（含复合字形依赖）与 ToUnicode 映射，PDF 可搜索/复制中文。
- 保真 PDF（`--fidelity page1.png ...`）同样使用嵌入字体作为不可见文字层。

## 公式识别与 OMML（迭代 39 / 66-68）

```bash
# 推荐：C++ 运行时（与 Python 工具链输出一致；模型目录含 image_resizer/encoder/decoder.onnx + tokenizer.json）
./build/ocrpro_cli formula in.json out.json \
  --model-dir OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 [--image-root pages_dir] [--provider cpu|cuda|dml]
./build/ocrpro_cli export out.json out.docx                 # Formula 块的 LaTeX 自动转为 Word 公式 (OMML)

# 旧版 Python 工具链（需要可选包 rapid-latex-ocr）
python3 tools/formula_ocr.py --odm in.json --out out.json
```

- `formula` 只为 `formula_latex` 为空且 `unrecognized=false` 的 Formula 块识别；裁剪自页面 `original_image`（`--image-root` 用于解析相对路径，4px 边距）。
- 输出计数 `candidates/recognized/failed/no_image`；识别失败（或空白区域）设置 `unrecognized=true`，保留原图证据，**绝不编造公式**；无可用图片的块不修改（可稍后重试）。
- 模型目录默认 `OCRProData/Models/Formula/rapid-latex-ocr/0.0.9`（模型二进制不入库，本地下载并核对注册表 SHA-256）。公式内容与图片只在本地处理。

## 多页并发与 GPU（第三阶段迭代 61-63 / 72）

```bash
./build/ocrpro_cli recognize out.json --det det.onnx --rec rec.onnx --page-threads 2 pages/*.png
./build/ocrpro_cli backends                         # 探测可用执行提供程序
./build/ocrpro_cli recognize out.json --det det.onnx --rec rec.onnx --provider dml --no-cpu-fallback pages/*.png
```

- `--page-threads` 默认 1；CPU 上 ORT 已用内部线程池，页面并发收益有限且峰值内存近似线性增长（8 页实测 1/2/4 线程 10.54/11.81/8.96 s、583/972/1755 MB，输出一致）。
- Windows GPU：DirectML 需要可执行文件旁放置 `DirectML.dll` ≥ 1.13（实测 1.15.4 可用；系统自带 1.8 会被版本门禁拒绝）；CUDA 外部实测可运行但性能异常慢，暂不建议默认启用；provider 不可用时默认回退 CPU 并在 ODM `engine_info.fallback_reason` 记录，`--no-cpu-fallback` 时直接失败。
- 检测推理遇到 OOM 时会自动将检测输入长边上限减半重试一次；识别批量推理失败自动回退逐条重试。
- 基准脚本：`scripts/run_windows_benchmark.ps1 -Cli ... -Det ... -Rec ... -Images ... -Providers cpu,cuda,dml -Strict` 输出硬件/驱动/运行时/模型哈希/峰值内存/显存采样等到 `benchmarks/results/windows_gpu.json`。

## PDF 图片块与字体回退（迭代 72）

- 文字版 PDF 导出会把 ODM 的 `Image` 块从页面原图裁剪并按版面流嵌入为图像 XObject（`export` 可加 `--image-root <dir>` 解析相对图路径）；缺图时保留 `[图像区域]` 占位。
- `.ttf`/`.ttc`（TrueType `glyf`）会子集嵌入；`.otf`（CFF）或无法加载的字体自动回退 STSong-Light 并保留 ToUnicode 文字层（CFF 字形子集嵌入未支持）。

## Android 界面与操作（第六阶段重设计）

- **导航**：底部三 Tab（文档 / 模型 / 设置）；编辑器、导入、任务、所有文档、搜索、页面总览、全屏原图为独立页面栈，顶部返回与系统返回行为一致。
- **首页**："开始识别文档"主卡（底部面板选 拍照 / 图片 / PDF）、2×2 快捷（拍照识别、图片导入、PDF 识别、所有文档）、最近项目（行尾 ⋮ 重命名/删除二次确认）。
- **导入**：图片多选确认页（移除/计数/"开始识别 · N 张"）；PDF 信息页（名称/大小/页数/首页缩略）——文字版 PDF 直接打开编辑器，扫描版进任务页。
- **识别任务**：显示"正在识别第 X 页，共 N 页"、进度条、已完成/失败页数；可取消；可返回首页，任务后台继续，完成后自动进入编辑器。
- **编辑器**：顶部返回（自动保存后返回）、标题、保存状态、⋮（全部确认 / 页面总览 / 保存）；横向缩略图条左右滑动切页（多页自动滚动到当前页）；"文本 | 原图"分段切换；文本模式点文字编辑（黄色=待复核，点"确认"消黄）；原图模式双指缩放/拖动/双击放大，点检测框回到对应文本；底栏 ‹ 页码 › 与 撤销 / 重做 / 导出。
- **导出**：格式三选（Word DOCX / PDF 文字排版 / PDF 原稿保真可搜索）→ 填写文件名 → "选择保存位置"（系统文件选择器，如"下载"）→ 导出成功后可直接"打开"或"分享"。
- **设置**：外观（跟随系统/深色/浅色、字体大小）、识别（执行后端 CPU/NNAPI/XNNPACK 与回退）、文件（占用空间、清缓存）、隐私、关于（版本与三类许可说明）。

## Windows 桌面编辑器（第六阶段重设计）

- 三栏：左文档列表+搜索（Ctrl+F）｜中页面预览（Ctrl+滚轮缩放、检测框、‹ 页码 › 翻页）｜右当前页文本编辑（黄色待复核、确认、底部 撤销/重做/保存）；两条分隔条可拖动，窗口变窄自动折叠为双栏/单栏。
- 顶栏：打开(Ctrl+O) / 导入 / 批量图片 / 保存(Ctrl+S) / 撤销(Ctrl+Z) / 重做(Ctrl+Y) / 全部确认 / 导出（DOCX、文字 PDF、原稿保真 PDF）/ 主题切换（浅色 ⇄ 深色）；PageUp/PageDown 翻页。
