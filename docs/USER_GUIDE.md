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
- Android：`onnxruntime-android:1.22.0` 已随 APK 打包 `libonnxruntime.so`；在「模型」页点击「下载并校验模型」（从 PyPI 下载 wheel 并逐文件 SHA-256 校验）。
- 若运行时或模型缺失，应用会明确提示，不会输出假结果。

## 7. 常见问题

- **为什么导入图片后没有文字？** 当前未接入 OCR 模型，原图会保存但不生成结果；接入模型后才会产生 ODM 节点。
- **为什么导出的 PDF 在某些阅读器中文显示不一样？** 当前未嵌入字体文件，使用阅读器内置 CJK 字体替换；文本层提取已验证正常。计划后续嵌入 TrueType 并按需子集化。
- **能离线用吗？** 引擎与平台代码不含任何网络上传逻辑；模型下载是唯一网络行为（尚未接入 UI）。

## PDF 中文字体嵌入（迭代 40）

```bash
python3 tools/fetch_fonts.py --font wqy-microhei        # 下载 Apache-2.0 文泉驿微米黑 TTC（SHA-256 校验）
./build/ocrpro_cli export doc.json out.pdf --font OCRProData/Fonts/wqy-microhei.ttc
# 或在 ODM export_settings.pdf_font_path 中指定字体路径
```

- 支持 TrueType（`glyf`）`.ttf` 与 `.ttc`（face 0）；CFF/OpenType（`OTTO`）不支持的会回退 STSong-Light 并在导出中保留文字层。
- 导出时仅嵌入文档实际用到的字形（含复合字形依赖）与 ToUnicode 映射，PDF 可搜索/复制中文。
- 保真 PDF（`--fidelity page1.png ...`）同样使用嵌入字体作为不可见文字层。

## 公式识别与 OMML（迭代 39）

```bash
python3 tools/formula_ocr.py --odm in.json --out out.json   # 需要可选包 rapid-latex-ocr 与公式模型
./build/ocrpro_cli export out.json out.docx                 # Formula 块的 LaTeX 自动转为 Word 公式 (OMML)
```
