# OCR Pro

多平台智能手写笔记识别软件（Android + Windows），面向中文手写、英文手写、中英混合、公式笔记与图片/PDF 文档识别。核心识别引擎与文档模型使用 C++20 实现，双平台共享同一套 ODM 文档结构与导出规则。

> **当前状态（v0.8.0-dev，2026-12-24，Fieldnote UI 重构 / 迭代 118）**：按用户提供的 Fieldnote 设计包（`docs/design/`）重构双端 UI/UX——纸面中性色 + 松绿主色 + 暖橙辅助 + 黄色仅低置信度；Android 首页 Hero/模型中心/设置分组与通用组件全面切换，Windows 顶栏/左栏/欢迎页/主题资源与预览框配色同步；版本 0.8.0（Android versionCode 8 / Windows 0.8.0，固定个人签名）。模型（PP-OCRv6 tiny、自研中/英手写）、离线安装、全文搜索、崩溃日志、验收采集脚本等能力保持不变。落地说明见 [FIELDNOTE_IMPLEMENTATION.md](docs/design/FIELDNOTE_IMPLEMENTATION.md)；真机/桌面验收仍待用户执行（[STAGE7_DEVICE_GUIDE.md](docs/stages/STAGE7_DEVICE_GUIDE.md)）。
> - **自研手写模型已在双端可用**：自研中文手写 `stage4-hwdb2all-svtrlite@0.2.1`（HWDB2.x test CER 0.2928）与英文手写 `stage5-iam-en-svtrlite@0.1.0`（IAM 锁定 test CER 0.374）。Android 模型页支持「离线安装（APK 内置）」、在线下载、本机导入和设为当前识别模型；Windows 安装包直接内置 PP-OCRv6 tiny 通用模型与两个自研手写模型，右上角「⋯ → 模型中心」在 通用 / 中文手写 / 英文手写 间切换。权重不提交进仓库，仅随 CI 构建产物分发（仅限个人研究，见下）。
> - **测试与工程**：Android JVM/Robolectric 测试 14 项（模型页渲染、内置模型离线安装校验、模型选择、崩溃日志），C++ 97、Python 工具 107、训练 17、.NET 12 组全通过；版本 0.7.0；双端本地崩溃日志（不上传）；Android **固定个人签名**（debug/release 同签名，可覆盖升级）；Windows CI 产出 `ocrpro-windows-x64` zip；真机/桌面实测操作见 [STAGE7_DEVICE_GUIDE.md](docs/stages/STAGE7_DEVICE_GUIDE.md)，完整记录见 [STAGE7_REPORT.md](docs/stages/STAGE7_REPORT.md)。
> - **仍未执行（需真实环境）**：Android 真机实测、Windows 桌面实测、真实笔记人工核实、商店/公开签名；无伪造数据。
>
> 第六阶段（v0.6.0-dev，2026-12-20，迭代 101）：Android Graphite Editorial 全页面重设计、三问题修复（LazyRow 多页、返回栈、SAF 导出）；Windows 三栏编辑器；详见 [STAGE6_REPORT.md](docs/stages/STAGE6_REPORT.md)。
>
> **第六阶段状态（v0.6.0-dev，2026-12-20，迭代 101）**：应用层全面重设计——Android 按 **Graphite Editorial** 设计系统（深/浅主题、SmoothCornerShape 连续曲率圆角、Source Serif 4 品牌字标）重写全部 12 个页面与统一导航栈；修复用户真机反馈的三个问题（多页导航 LazyRow + 稳定 pageId + 总览、统一返回+自动保存、SAF 导出 content:// 打开/分享）；识别任务页逐页进度；模型中心真实下载进度；设置五组。Windows 端重做为**三栏专业桌面编辑器**（左文档+搜索 / 中可缩放原图预览 / 右当前页文本编辑，可拖分隔条、响应式三档、浅/深主题、快捷键、三种导出）。模型/训练/引擎/许可保持第五阶段冻结状态（中文 test CER 0.2928、英文 0.374，`benchmark_verified`×2，`weights_not_cleared`）。**Android CI（含新增单测）与 Windows CI 构建全绿**；真机多尺寸截图与 Windows 桌面运行验收因无设备阻塞（如实记录于 `docs/platforms/ANDROID_DEVICE_ACCEPTANCE.md` / `docs/platforms/WINDOWS_DEVICE_ACCEPTANCE.md`）。详见 [STAGE6_REPORT.md](docs/stages/STAGE6_REPORT.md)。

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
| Android | Kotlin + Compose **Graphite Editorial 重设计**（12 页 + 统一导航栈 + LazyRow 多页 + SAF 导出 + 逐页任务进度）、JNI、Room/WorkManager、`FormulaService`；**模型页含通用与自研手写模型**（APK 内置离线安装 / 在线下载 / 本机导入 / 设为当前模型）、本地崩溃日志、**固定个人签名** | ✅ CI 构建 + 14 项 JVM/Robolectric 测试通过；真机实测待用户 |
| Windows | .NET 6 核心库 + **WinUI 3 三栏桌面编辑器**（导航+搜索 / 可缩放预览 / 文本编辑、可拖分隔条、响应式、浅深主题、快捷键）；安装包内置 PP-OCRv6 tiny 与自研中/英手写模型，右上角「⋯ → 模型中心」切换；本地崩溃日志 | ✅ 核心 12 组测试通过、WinUI CI 构建并打包 zip；桌面运行验收待用户 |
| 训练工程 | `training/`：多架构（CRNN/SVTR×2/Transformer）、断点恢复、域平衡混合、多清单混合、数据增强、ONNX 导出/评估 | ✅ 17 项训练单测 + 12 次真实实验（合成对照 + CASIA 两阶段 + IAM 英文） |
| 工具 | 合成样本生成、CER/WER/语言分项评估、导出校验、回归比较、公式工具、基准、模型门禁、本地标注、私有数据守卫 | ✅ 107 项 Python 单测 |

## 获取安装包

构建产物在 GitHub Actions 中生成（仓库不保存二进制）：

- **Android**（Actions → 最新成功的 **Android CI** → Artifacts）：
  - `ocrpro-apk`：`app-debug.apk` 与 `app-release.apk`，均由仓库内置的个人签名密钥 `apps/android/keystore/ocrpro-personal.jks` 签名（证书 SHA-256 `9ee27d4f92e71170604ed9be24a37ee0a4aaa9fed010f171d10d1eac7ca07d97`），两者签名一致，可直接覆盖安装；旧版不同签名的安装需最后卸载一次。
  - `ocrpro-release-signed`：仅在仓库配置 `OCRPRO_KEYSTORE_BASE64` / `OCRPRO_KEYSTORE_PASSWORD` / `OCRPRO_KEY_ALIAS` / `OCRPRO_KEY_PASSWORD` secrets 时额外产出（切换为私有密钥，届时也只需再卸载一次）。
  - CI 构建时会自动把两个自研手写模型权重打包进 APK 的 `assets/bundled/`（约 28 MB），在模型页点「离线安装（APK 内置）」即可使用，无需联网。
- **Windows**（Actions → 最新成功的 **Windows CI** → `ocrpro-windows-x64`）：解压即得 `OCRPro.App.exe` 及内置的 `Assets/BundledModels/`（PP-OCRv6 tiny + 自研中文/英文手写模型）。ONNX Runtime 动态库不随仓库分发，请把 `onnxruntime.dll` 放到 exe 同目录（`scripts/fetch_onnxruntime.ps1`）或设置 `OCRPRO_ONNXRUNTIME_LIB`。
- 真机/桌面验收步骤、性能记录项与问题回传格式见 [STAGE7_DEVICE_GUIDE.md](docs/stages/STAGE7_DEVICE_GUIDE.md)。

## 模型与下载来源

| 模型 | 下载来源 | 说明 |
| --- | --- | --- |
| PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium | ModelScope 国内 CDN（`modelscope.cn` RapidAI/RapidOCR 官方仓） | Apache-2.0，注册表逐文件 SHA-256 校验 |
| RapidOCR PP-OCRv4 | PyPI `rapidocr-onnxruntime` wheel | Apache-2.0，逐文件 SHA-256 校验 |
| 版面 PP-DocLayoutV3 | ModelScope 国内 CDN | Apache-2.0 |
| 公式 RapidLaTeXOCR | GitHub Releases（RapidAI/RapidLaTeXOCR） | MIT / PyPI 元数据 Apache-2.0（已注明） |
| **自研中文手写** `stage4-hwdb2all-svtrlite` 0.2.1 | 本项目用 CASIA-HWDB 训练导出；托管于 GitHub Release `personal-models-stage7`，并内置进 CI 构建的 Android APK / Windows zip | 仅限项目作者个人研究使用；底层 CASIA-HWDB 学术协议未授权公开发布权重，可本地另存但不得再分发/商用 |
| **自研英文手写** `stage5-iam-en-svtrlite` 0.1.0 | 本项目用 IAM（经 hf-mirror Teklia/IAM-line）训练导出；同上托管/内置 | 仅限个人研究；底层 IAM 非商业研究许可仍适用 |

模型权重一律**不提交到 git 仓库**；自研模型在 Android 模型页也可「从本机导入模型文件」（`rec.onnx` + `rec.onnx.data`），识别时复用已安装/内置通用模型的检测器。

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

更多说明见 [USER_GUIDE.md](docs/USER_GUIDE.md)。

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
├── docs/          文档中心（根目录仅保留 README/AGENTS/CHANGELOG/LICENSES）
│   ├── stages/    各阶段计划/报告/审计、Linux 报告、STAGE7_DEVICE_GUIDE
│   ├── status/    项目状态、已知问题、待办、交接、迭代日志、软回归日志
│   ├── models/    模型卡/溯源/评估/门禁/许可审计/训练实验
│   ├── datasets/  数据许可、数据集审计与调查、字符表清单
│   ├── evaluation/ 识别/公式/版面/导出/错误分析评估报告
│   ├── platforms/ Android/Windows 验收记录、基准、GPU 与规格
│   ├── design/    Graphite Editorial 设计系统与 UI 规格
│   └── architecture/ 架构、训练、网络策略、模型注册表
└── .github/       CI 工作流（core / windows / android / python-tools / training）
```

## 关键文档

- [架构说明](docs/architecture/ARCHITECTURE.md)
- [项目状态](docs/status/PROJECT_STATUS.md) · [待办](docs/status/TODO.md) · [已知问题](docs/status/KNOWN_ISSUES.md)
- [测试报告](docs/status/TEST_REPORT.md) · [OCR 评估](docs/evaluation/OCR_EVALUATION.md)
- [Windows 基准](docs/platforms/WINDOWS_BENCHMARK.md) · [Android 基准](docs/platforms/ANDROID_BENCHMARK.md)
- [模型注册表](docs/architecture/MODEL_REGISTRY.md) · [模型许可审计](docs/models/MODEL_LICENSE_AUDIT.md) · [第三方许可证](LICENSES.md)
- [第七阶段计划](docs/stages/STAGE7_PLAN.md) · [第七阶段报告](docs/stages/STAGE7_REPORT.md) · [真机/桌面验收指南](docs/stages/STAGE7_DEVICE_GUIDE.md)
- [AI 迭代日志](docs/status/AI_ITERATION_LOG.md) · [开发代理约定](AGENTS.md) · [变更日志](CHANGELOG.md)
- [使用说明](docs/USER_GUIDE.md) · [隐私说明](docs/PRIVACY.md)

## 许可证

本项目代码以 [GNU Affero General Public License v3.0](LICENSE)（AGPL-3.0-only）发布。第三方组件与测试依赖许可（nlohmann/json、stb、zlib、ONNX Runtime、AndroidX/Compose、Robolectric、JUnit、字体等）见 [third_party/README.md](third_party/README.md) 与 [LICENSES.md](LICENSES.md)。模型权重不随仓库分发；下载或内置分发范围见上方「模型与下载来源」，自研手写模型仅限个人研究使用，训练数据许可限制仍适用（见 [MODEL_LICENSE_AUDIT.md](docs/models/MODEL_LICENSE_AUDIT.md)）。


## 阶段性报告

- 审核用阶段报告：[STAGE_REPORT.md](docs/stages/STAGE_REPORT.md)（规划总调度审核版，含 P0/P1 完成度、实测数据、未验证项与复现命令）。


## 第二阶段（神经网络与深度学习主线）

- 现状审计：`docs/stages/STAGE2_AUDIT.md`；神经网络策略：`docs/architecture/NEURAL_NETWORK_STRATEGY.md`。
- 训练工程：`training/`（说明见 `docs/architecture/DEEP_LEARNING_TRAINING.md`，实验记录见 `docs/models/MODEL_EXPERIMENT_LOG.md`）。
- Windows GPU 后端与验证步骤：`docs/platforms/WINDOWS_GPU_BACKENDS.md`、`scripts/run_windows_benchmark.ps1`。
- 自主迭代：`scripts/run_regression.sh`（样本回归）、`scripts/rollback.sh`（显式回滚）、`docs/status/SOFTWARE_REGRESSION_LOG.md`。
- 发布准备：`LICENSES.md`（第三方许可证清单）、`scripts/package_windows.ps1`（Windows 打包）、Windows CI zip 产物、Android 固定个人签名（`apps/android/keystore/ocrpro-personal.jks`，环境变量 `OCRPRO_KEYSTORE*` 可覆盖为私有密钥）。
