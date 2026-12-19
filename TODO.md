# TODO

优先级：P0 = 阻塞核心目标；P1 = 核心功能缺口；P2 = 体验与增强。

## P0

- [x] 推送仓库并验证 GitHub Actions（core / windows / android / python-tools 全部 success）。
- [x] RapidOCR PP-OCRv4 ONNX 已移植为 C++ 原生后端（OnnxTextDetector/OnnxRecognitionEngine），经 C ABI/JNI/PInvoke 接入双端与 Android 模型下载。
- [x] 模型注册表落盘为可下载清单：PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium 真实文件清单、SHA-256、直链与许可证结论已登记并逐文件核对（迭代 35）。
- [ ] 对已收到的 8 页中英混合真实样本进行人工核实标注/框标注（`reference_status=verified`）→ 产出首批 CER/WER 与检测召回报告（样本本地保存，不上传）。
  - 已有：用户上传 `识别结果.md` → `user_provided` 参考（未独立核实），6 模型 CER/WER 基线（v6 small CER 0.222 最佳，迭代 46）；**待用户确认该参考是否人工核实/修订**，以及框级标注以计算检测召回；`user_provided` 数值暂不计入 verified 准确率。
- [x] Windows/Android 端完成「图片导入 → 识别 → 展示 → 保存」流程代码（图片/PDF/批量、原图预览联动）；待 CI 构建与真机运行验证（迭代 37）。

## P1

- [ ] 中文手写 / 英文手写 / 中英混合 / 公式 四类模型的实测对比与选择（写入 `OCR_EVALUATION.md`）。
- [ ] 置信度校准参数拟合与阈值标定（用真实标注 + 各模型样本拟合，替换 identity calibrator）。
- [x] 公式识别后端（`tools/formula_ocr.py`，LaTeX 输出）与 DOCX OMML 导出（迭代 39）；PDF 中公式仍为文本排版，公式准确率待标注评估。
- [x] DOCX 导出内嵌原始图片裁剪区域（Image 块嵌入 PNG/关系，缺原图降级占位）；迭代 38。
- [x] PDF 将中文字体（TrueType `glyf`/TTC）嵌入并子集化（CIDFontType2 + ToUnicode + FontFile2），真实 8 页实测通过（迭代 40）。
- [x] Android：PDF 原生文字层快速提取（C++ 解析 + JNI）、Room 文档库/搜索、WorkManager 后台识别/重试（迭代 43）；待真机验证。
- [x] Windows：csproj 自动复制 onnxruntime.dll/注册表、模型注册表加载与逐文件 URL 下载、多页/批量识别、多窗口、原图预览与节点框联动、Ctrl+O/S/Z（迭代 37/44，待 Windows CI 与桌面运行验证）。
- [x] `preserve_layout` DOCX 使用真实页面像素尺寸映射到 A4 可打印区域并限幅（迭代 38）。
- [x] 检测分块边界裁断文本行的接缝拼接（跨块同行/同列片段合并，3 项单测）与低内存会话（迭代 42）。
- [ ] 端到端模型推理基准（Windows CPU/GPU、Android 真机）与显存/内存采样。
  - 已完成 Linux x64 CPU 原生基准与 `tools/benchmark_native.py`（迭代 42/45）；GPU/真机未测。
  - 已有 Linux x64 CPU 原生 6 模型 8 页耗时/RSS 数据与迭代 42 优化对比；Windows/Android 真机仍缺。

## P2

- [ ] 表格检测与结构恢复；批注/箭头/下划线/删除线/文字颜色识别。
- [ ] 原图点击文字定位与文字点击原图定位（坐标映射已在 ODM，需 UI 实现）。
- [ ] 模型管理 UI（下载进度、依赖检查、独立更新、回滚入口）；桌面/脚本侧已可用 `tools/fetch_models.py` 与 .NET `ModelDownloadService`，Android UI 待接入（`H7`）。
- [ ] TIFF/BMP 等扩展导入格式。
- [ ] 夜间/大字号无障碍、移动端发热/电量感知节流。
- [ ] 发布打包：Android APK 签名与 Windows MSIX/安装器。

## 第二阶段（神经网络与深度学习主线）

- [x] P0 仓库审计与基础修复：真实调用路径核实、禁止静默回退传统检测器、GPU Backend Manager、ODM `engine_info`（迭代 52，见 `STAGE2_AUDIT.md`）。
- [x] P1 深度学习识别核心：语言路由与分歧降权（迭代 53）、分语言评估工具与合成手写风格独立集、真实样本分语言基线；**仍缺真实手写核实评估集与手写专用模型**。
- [x] P2 训练与微调系统（迭代 54）：`training/` 工程、按书写者隔离的数据集、预标注/复核工具、预训练+微调+冻结对照实验、评估、ONNX 导出与 C++ 部署验证、量化对比；**模型仅合成数据、状态 experimental，未做真实手写评估**。
- [ ] P3 Windows GPU 高性能：Backend Manager/批量识别/预热已实现（迭代 52/55）；**真实 GPU 实测、异步流水线、显存管理、多页并行仍未完成（本沙箱无 GPU 硬件）**。
- [x] P4（部分，迭代 56）：布局神经网络已接入（PP-DocLayoutV3 ONNX → ODM 块）；**公式模型仍只在 Python 工具链、未进运行时；布局分类准确率无真值未测**。
- [ ] P5 Android 轻量化：模型分级/provider 选择/CPU 回退/量化评估已实现（迭代 57）；**真机测试与 NNAPI/XNNPACK 实测仍缺**。
- [ ] P6 编辑器与导出完善：自动保存、重做、批量确认、导出验收。
- [ ] P7 双平台自主优化：自动测试、样本回归、错误分类、版本比较与回滚。
- [ ] P8 发布准备：安装包/APK、模型管理、许可证、兼容性测试。
