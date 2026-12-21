# OCR Pro

多平台智能手写笔记识别软件（Android + Windows），面向中文手写、英文手写、中英混合、公式笔记与图片/PDF 文档识别。核心识别引擎与文档模型使用 C++20 实现，双平台共享同一套 ODM 文档结构与导出规则。

> **当前状态（v0.7.0-dev，2026-12-21，第七阶段不需真机部分完成 / 迭代 104）**：第七阶段规划中不依赖真机的部分已全部完成——文档统一；自研中文手写 `stage4-hwdb2all-svtrlite@0.2.1` 与英文手写 `stage5-iam-en-svtrlite@0.1.0` 上架 Android 模型页（GitHub Release `personal-models-stage7` 下载或本机导入、设为当前识别模型、复用通用检测器，仅限个人研究）；Robolectric Compose 集成测试与 JVM 渲染截图（`docs/screenshots/stage7/`）；版本统一 0.7.0；双端本地崩溃日志；Windows CI 免安装 zip 产物与 Android CI 可选签名产物；`LICENSES.md` 更新；真机/桌面验收操作指南见 [STAGE7_DEVICE_GUIDE.md](STAGE7_DEVICE_GUIDE.md)，详情 [STAGE7_REPORT.md](STAGE7_REPORT.md)。真机实测未执行，无伪造数据。
>
> **第六阶段状态（v0.6.0-dev，2026-12-20，迭代 101）**：应用层全面重设计——Android 按 **Graphite Editorial** 设计系统（深/浅主题、SmoothCornerShape 连续曲率圆角、Source Serif 4 品牌字标）重写全部 12 个页面与统一导航栈；修复用户真机反馈的三个问题（多页导航 LazyRow + 稳定 pageId + 总览、统一返回+自动保存、SAF 导出 content:// 打开/分享）；识别任务页逐页进度；模型中心真实下载进度；设置五组。Windows 端重做为**三栏专业桌面编辑器**（左文档+搜索 / 中可缩放原图预览 / 右当前页文本编辑，可拖分隔条、响应式三档、浅/深主题、快捷键、三种导出）。模型/训练/引擎/许可保持第五阶段冻结状态（中文 test CER 0.2928、英文 0.374，`benchmark_verified`×2，`weights_not_cleared`）。**Android CI（含新增单测）与 Windows CI 构建全绿**；真机多尺寸截图与 Windows 桌面运行验收因无设备阻塞（如实记录于 `ANDROID_DEVICE_ACCEPTANCE.md` / `WINDOWS_DEVICE_ACCEPTANCE.md`）。详见 [STAGE6_REPORT.md](STAGE6_REPORT.md)。

## 核心原则

`识别质量 > 原稿内容保真 > 版面结构还原 > 编辑体验 > 性能优化 > 外观美化`

- 全程本地离线处理，默认不上传原图或正文。
- 原始识别文本 `original_text` 永不覆盖，编辑另存并保留历史。
- 低置信度黄色提醒与真实荧光笔标记用不同字段记录；导出默认清除提醒、保留真实标记。
- 未识别的公式只做明确标记，绝不编造内容。
- 没有核实的标注不得计入准确率。

## 已实现

| 模块 | 能力 | 实测状态 |
| --- | --- | --- |
| ODM 文档模型 | 页/块/节点/坐标映射/编辑历史/撤销/重做/版本门禁/JSON 往返/`engine_info` | ✅ C++ 单测覆盖 |
| 置信度 | 按模型/语种 Platt 校准、ECE、四级分级、待复核标记 | ✅ C++ 单测覆盖 |
| 图像预处理 | 解码、灰度、缩放、旋转、裁剪、去阴影、去噪、锐化、二值化、倾斜校正、透视、分块与接缝拼接 | ✅ C++ 单测覆盖 |
| 文本检测 | `ITextDetector` + ONNX DBNet（PP-OCRv4/v5/v6，low-memory、OOM 降级重试）+ 经典连通域基线（显式开启） | ✅ 真实与合成样本实测 |
| 文本识别 | `OnnxRecognitionEngine`（CTC、批量、预热、provider 记录）+ 自研 CTC-CRNN + 语言路由/级联 | ✅ 真实/合成实测；真实手写 CER 待 verified_human |
| 公式识别 | `IFormulaRecognizer`/`OnnxFormulaRecognizer`（RapidLaTeXOCR image_resizer+encoder+decoder+tokenizer，Pillow 兼容重采样），CLI/C ABI/JNI/PInvoke，ODM Formula 块回填 | ✅ 与 Python 参考 13/13 一致（真实公式块，无真值准确率） |
| 版面分析 | XY-cut 阅读顺序 + PP-DocLayoutV3 神经版面 | ✅ C++ 单测与真实 8 页实测 |
| 管线 | 预处理→检测（分块）→识别（批量/级联/语言路由）→版面→置信度，多页并发（`--page-threads`） | ✅ C++ 单测与 8 页实测 |
| 模型管理 | 注册表（许可证门禁）、SHA-256 校验安装/激活/回滚、运行时探测、门禁报告 | ✅ C++ 单测 + `tools/model_gate.py` |
| 导出 | 可编辑 DOCX（含裁剪图片块/OMML/布局帧）、文字版 PDF（含 Image 块裁剪图）、原稿保真可搜索 PDF、TrueType 子集嵌入 | ✅ C++ 单测 + pypdf/python-docx/validate_exports 校验 |
| C ABI | `libocrpro`：文档读写/编辑/确认/撤销/重做/导出 + OCR 引擎 + PDF 文字层 + **公式识别/回填** | ✅ C++ 测试覆盖 |
| Android | Kotlin + Compose **Graphite Editorial 重设计**（12 页 + 统一导航栈 + LazyRow 多页 + SAF 导出 + 逐页任务进度 + 真实模型进度）、JNI、Room/WorkManager、`FormulaService` | ✅ CI 构建+单测通过；真机复测待设备 |
| Windows | .NET 6 核心库 + **WinUI 3 三栏桌面编辑器**（导航+搜索 / 可缩放预览 / 文本编辑、可拖分隔条、响应式、浅深主题、快捷键） | ✅ 核心 12 组测试通过、WinUI CI 构建通过；桌面运行验收待设备 |
| 训练工程 | `training/`：多架构（CRNN/SVTR×2/Transformer）、断点恢复、域平衡混合、多清单混合、数据增强、ONNX 导出/评估 | ✅ 17 项训练单测 + 12 次真实实验（合成对照 + CASIA 两阶段 + IAM 英文） |
| 工具 | 合成样本生成、CER/WER/语言分项评估、导出校验、回归比较、公式工具、基准、模型门禁、本地标注 | ✅ 101 项 Python 单测 |

## 快速开始

依赖：CMake ≥ 3.20、C++20 编译器（g++ 13 / MSVC 2022）、Ninja、zlib。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ocrpro_core_tests
python3 -m unittest discover -s tools/tests
python3 -m unittest discover -s training/tests
./build/ocrpro_bench --testdata testdata --out benchmarks/results/bench_latest.json
```

Windows 核心测试（需先构建 `ocrpro.dll` 或使用 Linux 上的 `libocrpro.so`）：

```bash
OCRPRO_LIBRARY_PATH=$PWD/build/libocrpro.so dotnet run --project apps/windows/tests/OCRPro.Core.Tests
```

更多说明见 [docs/USER_GUIDE.md](docs/USER_GUIDE.md)。

## 仓库结构

```
OCRPro/
├── engine/        共享 C++20 核心（core/ document/ confidence/ image/ detection/
│                  layout/ pipeline/ interfaces/ recognition/ capi/ tests/）
├── ml/            模型注册表、模型存储、运行时探测、模型清单 JSON
├── exporter/      ZIP 写入器、DOCX 与 PDF 导出
├── apps/
│   ├── android/   Kotlin + Jetpack Compose 客户端与 JNI
│   └── windows/   .NET 6 核心库、WinUI 3 客户端与测试
├── benchmarks/    C++ 基准工具
├── tools/         Python 评估、合成样本、导出校验、回归比较
├── testdata/      合成样本、参考标注、输出与报告目录
├── scripts/       构建/测试/基准/校验脚本（.sh + .ps1）
├── docs/          使用说明、隐私说明、仓库元数据
└── .github/       CI 工作流（core / windows / android / python-tools）
```

## 关键文档

- [架构说明](ARCHITECTURE.md)
- [项目状态](PROJECT_STATUS.md) · [待办](TODO.md) · [已知问题](KNOWN_ISSUES.md)
- [测试报告](TEST_REPORT.md) · [OCR 评估](OCR_EVALUATION.md)
- [Windows 基准](WINDOWS_BENCHMARK.md) · [Android 基准](ANDROID_BENCHMARK.md)
- [模型注册表](MODEL_REGISTRY.md)
- [AI 迭代日志](AI_ITERATION_LOG.md) · [开发代理约定](AGENTS.md) · [变更日志](CHANGELOG.md)
- [使用说明](docs/USER_GUIDE.md) · [隐私说明](docs/PRIVACY.md)

## 许可证

本项目以 [GNU Affero General Public License v3.0](LICENSE)（AGPL-3.0-only）发布。第三方组件（nlohmann/json MIT、stb MIT/Public Domain、zlib zlib License）许可见 [third_party/README.md](third_party/README.md)。模型权重不随仓库分发，使用前必须单独核查其许可证（见 [MODEL_REGISTRY.md](MODEL_REGISTRY.md)）。


## 阶段性报告

- 审核用阶段报告：[STAGE_REPORT.md](STAGE_REPORT.md)（规划总调度审核版，含 P0/P1 完成度、实测数据、未验证项与复现命令）。


## 第二阶段（神经网络与深度学习主线）

- 现状审计：`STAGE2_AUDIT.md`；神经网络策略：`NEURAL_NETWORK_STRATEGY.md`。
- 训练工程：`training/`（说明见 `DEEP_LEARNING_TRAINING.md`，实验记录见 `MODEL_EXPERIMENT_LOG.md`）。
- Windows GPU 后端与验证步骤：`WINDOWS_GPU_BACKENDS.md`、`scripts/run_windows_benchmark.ps1`。
- 自主迭代：`scripts/run_regression.sh`（样本回归）、`scripts/rollback.sh`（显式回滚）、`SOFTWARE_REGRESSION_LOG.md`。
- 发布准备：`LICENSES.md`（第三方许可证清单）、`scripts/package_windows.ps1`（Windows 打包）、Android 签名由环境变量驱动（见 `apps/android/app/build.gradle.kts`）。
