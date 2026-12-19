# 测试报告（TEST_REPORT）

执行时间：2026-12-18（UTC+8）  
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

结果：**69 tests, 0 failed, 0 checks failed**。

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

结果：**21 tests, OK**（指标 6 + 导出校验 3 + PDF 导入 2 + ONNX 工具 3 + 模型获取 3 + ODM 校验 3 + 合成等）。

## 4. .NET 核心测试（Linux 上真实调用 libocrpro.so）

```bash
OCRPRO_LIBRARY_PATH=$PWD/build/libocrpro.so dotnet run --project apps/windows/tests/OCRPro.Core.Tests
```

结果：**6 组全部通过**（可选真实模型组需设置 OCRPRO_TEST_* 环境变量）：
1. 原生库版本与文档编辑/确认/撤销；
2. 原生导出 DOCX/PDF 文件头检查；
3. ODM 模型 JSON 往返；
4. 文档仓库原子保存/备份/清缓存不删文档；
5. 模型下载、SHA-256 校验、Range 断点续传、错误哈希拒绝、回滚。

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
| 平均耗时/页 | 4.83 ms（预处理 1.99 ms + 检测 2.84 ms） |
| 峰值常驻内存 | 14.0 MB |
| 检测召回（IoU≥0.5） | chinese 1.00 / english 1.00 / mixed 1.00 / formula 1.00 / complex_layout 1.00 |
| 模型推理耗时 | 未测量（无模型） |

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

- Core Engine CI：success（CMake + 61 C++ tests + 14 Python tests + 导出校验）
- Android CI：success（Gradle assembleDebug，JNI/Kotlin/Compose 编译通过，APK artifact 上传）
- Windows CI：success（vcpkg zlib + MSVC 构建 + 61 C++ tests + .NET 核心测试 + WinUI App 构建）
- Python Tools CI：success（14 tests + 合成数据集重建校验）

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
