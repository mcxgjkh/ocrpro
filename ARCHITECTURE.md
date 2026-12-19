# 架构说明（ARCHITECTURE）

## 总览

```
apps/android (Kotlin + Compose) ── JNI ──┐
                                         ├── libocrpro (C ABI) ── ocrpro_core (C++20 静态库)
apps/windows (C# + WinUI 3) ─── P/Invoke ─┘
```

- 两个平台共享 C++20 核心与统一的 ODM 文档模型。
- 平台 UI、文件系统、相机、数据库、下载器由各自适配层实现；核心不依赖任何平台 UI 或网络库。
- 推理后端通过 `IRecognitionEngine` / `ITextDetector` 插件接口接入，不绑定单一运行时。

## 模块划分

| 目录 | 职责 | 关键文件 |
| --- | --- | --- |
| `engine/core` | 基础类型（Rect/Point/Affine/枚举）、SHA-256、时间 | `types.hpp`、`sha256.cpp` |
| `engine/document` | ODM v1.1.0 文档模型、JSON 序列化、版本迁移、编辑历史/撤销/重做、批量确认 | `odm.hpp/.cpp` |
| `engine/confidence` | 按（模型, 语种）Platt 校准、阈值分级、黄色提醒策略、ECE | `calibration.hpp/.cpp` |
| `engine/image` | 解码（stb）、预处理（旋转/裁剪/去阴影/去噪/锐化/二值化/透视）、倾斜估计、分块与框合并 | `image.cpp`、`preprocess.cpp` |
| `engine/detection` | `ITextDetector` 接口 + 经典连通域检测（仅显式开启的基线，生产默认用 ONNX DBNet） | `detector.cpp` |
| `engine/layout` | `OnnxLayoutDetector`（PP-DocLayoutV3 神经版面）+ XY-cut 回退与阅读顺序 | `layout_analyzer.cpp`、`onnx_layout_detector.cpp`、`neural_layout.cpp` |
| `engine/pipeline` | 预处理→检测（分块）→识别（级联）→版面→置信度的编排 | `pipeline.cpp` |
| `engine/interfaces` | 识别引擎接口与后端工厂注册表 | `recognition.hpp` |
| `engine/recognition` | ONNX Runtime 动态加载会话（`run`/`run_multi`/`run_typed`）、DBNet 检测器、CTC 识别引擎、GPU provider 管理、`ReplayBackend` 测试夹具 | `onnx_runtime.cpp`、`onnx_text_detector.cpp`、`onnx_recognition_engine.cpp`、`gpu_backend.cpp`、`replay_backend.cpp` |
| `engine/formula` | `IFormulaRecognizer` + `OnnxFormulaRecognizer`（RapidLaTeXOCR：image_resizer/encoder/decoder + BPE tokenizer；Pillow 兼容重采样；ODM Formula 块回填，失败不编造） | `formula_recognizer.cpp` |
| `ml/model_manager` | 模型描述符、注册表（许可证门禁）、模型存储（校验/激活/回滚） | `model_registry.cpp`、`model_store.cpp` |
| `ml/runtime` | 推理运行时动态库探测（dlopen/LoadLibrary） | `runtime_probe.cpp` |
| `exporter` | ZIP 写入器、DOCX 导出、文字版/原稿保真 PDF 导出 | `docx_exporter.cpp`、`pdf_exporter.cpp` |
| `engine/capi` | 稳定 C ABI（`ocrpro_*.h`），供 JNI / P/Invoke 调用 | `ocrpro_c_api.cpp` |

## ODM（OCR Document Model）

顶层：`odm_version`（当前 **1.1.0**；主版本不兼容即拒绝，1.0.x 读入时自动迁移）、`metadata`、`pages`、`confidence_info`、`engine_info`（真实 detector/recognizer/provider/回退原因）、`edit_history`、`export_settings`。

- `Page`：原图/处理图相对路径、尺寸、`coordinate_map`（原图↔处理图仿射及逆变换）、`layout_blocks`、`ocr_results`（`TextNode`）。
- `TextNode` 保留：`original_text`（永不覆盖）、`text`（当前值）、原始/校准置信度与等级、语言、页码、bbox/quad、块关系、标题/列表层级、样式、`original_highlighter`（真实荧光笔）与 `needs_review`（低置信度提醒）**分离**、`human_edited`、`confirmed`、`model_id`、`backend`。
- `EditRecord` 保存动作前状态（旧文本、确认/提醒/编辑标志），支持精确撤销。

## 处理管线

1. 预处理（非破坏性，始终产生新缓冲）；`PreprocessResult.original_to_processed` 记录旋转/裁剪仿射。
2. 检测：生产路径为 **ONNX DBNet**（`OnnxTextDetector`，PP-OCRv4/v5/v6；未提供神经网络检测器时构造即抛异常，经典检测器需 `allow_classical_detector=true` 显式开启）；`max_side_len` 限幅 + 超过 `max_tile_side` 时 `plan_tiles` 分块 + 接缝拼接；检测失败必须上抛，不返回空结果伪装成功。
3. 识别：两阶段——先对全部区域批量调用主模型（`supports_batch()` 时按 `recognition_batch_size` 合并，默认 1），再逐区域做级联（低置信度或失败时调用副模型）与**语言路由**（按识别文本的脚本判定 zh/en/mixed，仅在存在专用模型且判定可信时调用，意见不一致时按 0.6 降权，不静默选边）。
4. 坐标逆变换：节点 bbox/quad 映射回原图坐标。
5. 版面：可选 `--layout <PP-DocLayoutV3.onnx>` 神经版面 → 区域映射为 ODM 块（heading/paragraph/formula/table/image/annotation）并保持阅读顺序；无模型或模型无输出时回退 XY-cut（标题/列表/公式/段落、缩进嵌套）。
6. 置信度：逐节点校准、分级、设置 `needs_review`（已确认节点保持 cleared），汇总统计。

## 置信度与黄色提醒

- `Calibrator` 以 `model_id|kind` 为键，支持 `model|*`、`*|kind`、`*|*` 回退；`fit()` 用逻辑回归做 Platt 校准并输出校准前后 ECE。
- 阈值默认：≥0.90 High、≥0.75 Medium、≥0.55 Low（黄色）、<0.55 VeryLow（黄色+待复核）。阈值可配置。
- 导出策略：`should_highlight_for_review(node, include)` 默认 false；`original_highlighter` 走独立字段始终保留。

## 导出

- **DOCX**：自研 ZIP（DEFLATE）+ OpenXML。段落/标题/列表（numbering.xml，含嵌套）/表格/公式/批注；`preserve_layout` 用 `w:framePr` 按原图坐标（px×15 twips）锚定段落；未识别公式输出明确占位并黄色提示，不编造内容。
- **文字版 PDF**：A4，自动换行；Type0 CID 字体 `STSong-Light` + `UniGB-UTF16-H` + 每份文档生成的 `ToUnicode` CMap，中文可搜索/复制。
- **原稿保真 PDF**：页图以 Flate 图像 XObject 铺满页面，文字用 `3 Tr` 不可见渲染模式叠加在对应坐标，保留可搜索文字层；页面尺寸 = 像素 × 0.75pt（96DPI）。

## 平台适配

- **Android**：Compose 三页签 + 编辑器；`NativeBridge` 通过 JNI 调 C ABI；`DocumentStore` 仅应用私有目录原子写入；缓存清理不触达原稿/文档。
- **Windows**：`OCRPro.Core`（net6.0）封装 ODM 模型、P/Invoke、模型下载（Range 断点续传 + SHA-256 + 磁盘余量 + 激活/回滚）、文档仓库（Documents/Cache/Logs/Backups 分离，原子保存 + 备份）；`OCRPro.App` 为 WinUI 3 界面。

## 数据目录（桌面）

```
OCRProData/
├── Models/<category>/<id>/<version>/   # 模型文件 + CURRENT/HISTORY
├── Documents/                          # 用户 ODM 文档
├── Cache/                              # 可清理，不影响 Documents
├── Logs/
└── Backups/                            # 覆盖保存前的备份
```

## 关键设计取舍

- 不把任何模型二进制提交进仓库；模型目录与 APK/安装包分离。
- 没有推理模型时，平台应用明确提示不可用，不生成演示性假结果。
- 公式结构（LaTeX）是一等字段：C++ `engine/formula` 的 `OnnxFormulaRecognizer`（迭代 66）提供图像→LaTeX 运行时识别，CLI `formula` 与 C ABI `ocrpro_formula_recognizer_*`/`ocrpro_formula_recognize_rgb`/`ocrpro_document_apply_formulas` 已暴露（迭代 67）；DOCX 导出支持 LaTeX→OMML 子集；平台 UI 绑定见 KNOWN_ISSUES。
