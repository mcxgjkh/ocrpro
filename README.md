# OCR Pro

多平台智能手写笔记识别软件（Android + Windows），面向中文手写、英文手写、中英混合、公式笔记与图片/PDF 文档识别。核心识别引擎与文档模型使用 C++20 实现，双平台共享同一套 ODM 文档结构与导出规则。

> **当前状态（v0.3.0-dev，2026-12-19，第二阶段结束 / 第三阶段启动）**：C++ 原生 ONNX 检测（PP-OCRv4/v5/v6）+ CTC 识别 + 可选神经版面（PP-DocLayoutV3）已接入共享管线，并通过 C ABI/JNI/PInvoke 接通 Android/Windows；训练工程（`training/`）与自研 CTC-CRNN 基线已跑通；Windows GPU 已有实测（CUDA 可运行但性能异常、DirectML 可运行、TensorRT 缺运行时）。**96 项 C++ 单测、73 项 Python 单测、12 组 .NET 测试**通过；Core / Android / Windows / Python Tools / Training 五条 CI 通过。真实手写准确率因缺少**人工核实**标注仍未认证（现有 `user_provided` 参考下 v6 small CER 0.2038）；详见 [PROJECT_STATUS.md](PROJECT_STATUS.md)、[STAGE2_REPORT.md](STAGE2_REPORT.md) 与 [KNOWN_ISSUES.md](KNOWN_ISSUES.md)。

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
| ODM 文档模型 | 页/块/节点/坐标映射/编辑历史/版本门禁/JSON 往返 | ✅ 7 项单测 |
| 置信度 | 按模型/语种 Platt 校准、ECE、四级分级、待复核标记 | ✅ 6 项单测 |
| 图像预处理 | 解码、灰度、缩放、旋转、裁剪、亮度/对比度、去阴影、去噪、锐化、Otsu/自适应阈值、倾斜校正、方向检测、透视矫正、分块/合并 | ✅ 15 项单测 |
| 文本检测 | `ITextDetector` 接口 + 经典连通域行检测（合成基线召回 1.00 @IoU0.5） | ✅ 3 项单测 + 基准 |
| 版面分析 | XY-cut 阅读顺序、标题/列表/公式/段落、缩进嵌套 | ✅ 5 项单测 |
| 管线 | 预处理→检测（分块）→识别（级联/回退）→版面→置信度，坐标逆映射 | ✅ 4 项单测 |
| 模型管理 | 描述符/注册表（许可证门禁）、SHA-256 校验安装、版本激活/回滚、磁盘余量、运行时探测 | ✅ 5 项单测 |
| 导出 | 可编辑 DOCX（标题/列表/表格/公式/布局帧）、文字版 PDF、原稿保真可搜索 PDF | ✅ 7 项单测 + pypdf/python-docx 校验 |
| C ABI | `libocrpro`：文档读写/编辑/确认/撤销/导出 | ✅ 2 项单测 |
| Android | Kotlin + Compose 骨架、JNI、文档存储、编辑器/导出界面 | ⚠️ 未构建（无 SDK） |
| Windows | .NET 6 核心库（P/Invoke/模型下载续传/文档仓库）+ WinUI 3 应用 | ✅ 核心 10 组测试通过；WinUI 由 Windows CI 构建（未桌面运行验证） |
| 工具 | 合成样本生成、CER/WER/检测召回、导出校验、回归比较、C++ 基准 | ✅ 9 项 Python 单测 |

## 快速开始

依赖：CMake ≥ 3.20、C++20 编译器（g++ 13 / MSVC 2022）、Ninja、zlib。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ocrpro_core_tests
python3 -m unittest discover -s tools/tests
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
