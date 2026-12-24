# 项目状态（PROJECT_STATUS）

更新时间：2026-12-21 · 版本：0.8.0-dev（Fieldnote UI 重构迭代 117–118；第六阶段迭代 101；审计 `../stages/STAGE4_AUDIT_REPORT.md`、基线 `../stages/STAGE5_BASELINE.md` / `../models/BASELINE_MODEL_MANIFEST.json`、阶段报告 `../stages/STAGE5_REPORT.md`、许可 `../models/MODEL_LICENSE_AUDIT.md` / `../models/MODEL_RELEASE_GATE.md` / `../datasets/DATASET_LICENSE_REGISTRY.json`）

## 1. 开发环境实测

| 工具/能力 | 状态 | 说明 |
| --- | --- | --- |
| Linux 终端 / 文件读写 / Git | ✅ 可用 | Ubuntu 24.04，Git 2.43 |
| C++20（g++ 13.3 / clang++）+ CMake 3.28 + Ninja + zlib | ✅ 可用 | 核心库、共享库、基准、97 项单测均实际构建并运行 |
| Python 3.11 + torch 2.15(CPU) + onnx/onnxruntime + Pillow + pypdf + python-docx + rapid_latex_ocr | ✅ 可用 | 训练工程、评估/导出校验/拟合/公式/基准/错误分类工具与 101 项单测 |
| .NET SDK 6.0.301 | ✅ 可用 | `OCRPro.Core` 与其测试在 Linux 上实际构建运行（12 组测试通过，含公式服务与真实模型端到端） |
| GitHub 推送与 CI | ✅ 可用 | 全部提交已推送；四条 Actions 历次修复后曾全绿，最终状态以最新提交实跑为准（无本地 Android SDK/Windows 主机） |
| Windows 构建（CI） | ✅ 已验证 | GitHub Actions 构建 + .NET 核心测试通过；未做桌面交互测试 |
| Android 构建（CI） | ✅ 已验证 | assembleDebug 成功（含 onnxruntime-android 1.22、JNI 原生引擎、模型下载校验 UI）；未做真机下载/推理验证 |
| GPU 执行提供程序 | 🟡 已实测（外部 Windows 机器） | RTX 2060 6GB / Win11：CUDA 可运行（结果与 CPU 一致，但 8 页 138 s vs CPU 7.4 s，性能异常待查）；DirectML 可运行（9.98 s，需 DirectML.dll ≥1.15.4）；TensorRT 缺 TensorRT 10 运行时不可用；沙箱本机仍无 GPU |
| ONNX Runtime 推理 | 🟢 双端已接入原生引擎 | C++ det+rec（PP-OCRv4/v5/v6 ONNX）+ CTC + 版面 + 校准 + 分块接缝拼接 + 低内存会话；C ABI/JNI/PInvoke 全链路；Android 直链/断点续传模型下载、Room/WorkManager；Windows 模型注册表加载/URL 下载与运行时打包 |
| OCR 模型文件 | 🟢 10 个可下载清单（含 2 个自研手写识别模型） | 通用：PP-OCRv4、v5 mobile/server、v6 tiny/small/medium（Apache-2.0，SHA-256 全核对，不入库）；自研：中文手写 stage4-hwdb2all-svtrlite@0.2.1、英文手写 stage5-iam-en-svtrlite@0.1.0（GitHub Release personal-models-stage7，个人研究用途，模型页可下载或本机导入，复用通用检测器）；公式 RapidLaTeXOCR（MIT）；版面、深度复核仍候选 |
| 真实手写笔记样本 | 🟡 已有 1 份 + 用户提供参考 | 8 页中英混合 PDF 本地 gitignored；`user_provided` 参考（未独立核实）下 6 模型 CER/WER：v6 small 0.222 最佳、v4 0.475 最差；仍无 `verified_human` 与框标注 |

## 2. 阶段进度（对应规划第十八章）

| 阶段 | 状态 | 已完成部分 | 缺口 |
| --- | --- | --- | --- |
| 一 项目环境与架构 | 🟡 基本完成 | Monorepo、CMake、C++ 核心、ODM、插件接口、测试与日志体系 | CI 尚未在 GitHub 实跑（缺 token） |
| 二 双平台最小流程 | 🟡 部分 | 导入→预处理→检测→版面→ODM→导出 核心链路；平台桥接与编辑/保存 | 无真实识别模型；Android PDF 导入/识别未接入；Windows 图像导入仅提示 |
| 三 手写识别系统 | 🟡 部分 | 多模型（v4/v5/v6/公式）原生实测、置信度校准合成基线、公式 LaTeX 后端与 OMML | 缺人工核实真实标注 → 正式 CER/WER/公式准确率；手写专用/英文 Transformer 模型未接入 |
| 四 Windows 高性能引擎 | 🟡 部分 | 原生 ONNX det+rec、分块检测+接缝拼接、低内存会话、模型存储/校验/回滚/直链下载、运行时打包 | GPU 后端、显存管理、批量并行管线；桌面运行未验证 |
| 五 Android 优化 | 🟡 代码完成待真机 | 模型直链下载/续传、PdfRenderer+原生文字层、Room 文档库/搜索、WorkManager 后台识别/重试、原图叠加预览 | 真机性能/崩溃/恢复未验证 |
| 六 版面与文档结构 | 🟢 核心完成 | XY-cut、标题/列表/公式/段落、缩进、ODM 坐标映射、编辑历史/撤销、公式 LaTeX→OMML | 表格检测、下划线/删除线/颜色、批注识别 |
| 七 编辑器 | 🟡 部分（代码完成） | 双端黄色提醒、编辑/确认/撤销/重做/全部确认/自动保存、原图预览+框高亮+定位、Windows 多窗口/快捷键 | 真机/桌面实际运行验收 |
| 八 导出模块 | 🟢 核心完成 | 可编辑 DOCX（布局校准+内嵌裁剪图片+OMML）、文字版 PDF（Image 块裁剪图 XObject + TrueType 子集嵌入 + ToUnicode）、保真 PDF、CFF/OTF 安全回退、导出校验 | 复杂公式 LaTeX→OMML 子集有限、CFF 字形子集嵌入未支持、PDF 表格/批注结构未做 |
| 九 AI 自主持续优化 | 🟡 部分 | 合成样本回归、基准、指标与回归比较脚本、迭代日志 | 真实模型迭代闭环依赖模型与真实样本 |
| 十 发布准备 | 🟡 部分 | 模型注册表/许可证/部署脚本/文档/基准工具 | APK 签名、Windows 安装包、真机性能报告、人工核实准确率报告 |

## 2b. 第五阶段核心实测数据（迭代 88–93）

- 测试：C++ **97 项**、Python 工具 **107 项**、训练工程 **17 项**、.NET **12 组**全部通过（本轮实跑复测）；五条 CI 最新提交全绿。
- **冻结基线（中文）**：`stage4-hwdb2all-svtrlite@0.2.1`——HWDB2.x 开发参考集 CER 0.2928（zh 0.2913 / mixed 0.3697）；`benchmark_verified`；权重 `weights_not_cleared`。
- **英文专用模型（新增）**：`stage5-iam-en-svtrlite@0.1.0`——IAM 官方 test（**锁定**）CER **0.374**（val 0.3190），较 v0.2.1 基线 0.9802 改善 **62%**；`benchmark_verified`；权重 `weights_not_cleared`。
- **方案结论**：zh+en 统一混合模型实测失败（中文 val 0.2878→1.37–1.54，灾难性干扰；如实记录于 `../stages/STAGE5_TRAINING_REPORT.md`）；采用**语言路由**（zh/en 双模型）。
- 错误分析（IAM test）：替换 39,184 / 漏识别 17,619 / 多识别 1,165；o↔a、m↔n 为主（48px 小字形混淆）；数字错误率 0.92（样本仅 243 字符）。
- 门禁：artifact 11 / runtime 10 / **benchmark 2** / deployment_ready 0 / production 0 / experimental 4（共 12 模型）；`../models/MODEL_RELEASE_GATE.md` 将 deployment_ready 与 weights_cleared 分立。
- Linux：性能基准（8 页 1/2/4 线程 14.23/9.88/9.37 s）+ 稳定性矩阵（损坏输入明确报错 exit 1、4000×3000 页 6.33 s、导出循环 ok）；导出回归 DOCX/PDF ok、黄色标记零泄漏。
- 私有数据接口：`private_data/`（gitignored）+ `tools/check_private_data.py` 提交守卫。

## 2c. 第六阶段：应用层重设计（迭代 94–101）

- **设计系统**：`../design/DESIGN_SYSTEM_STAGE6.md` / `../design/UI_TOKENS_STAGE6.md`（Graphite Editorial，深 #0B0D0B / 浅 #F3F2ED 色板，SmoothCornerShape 超椭圆圆角 n=4.2，Source Serif 4 仅品牌字标 OFL，字体缩放，十态交互）。
- **Android 12 页重写**：`OcrProApp` 栈导航 + 分层 BackHandler；首页（主操作卡 + 2×2 快捷 + 最近项目/重命名/删除确认 + 来源底部面板）；导入（拍照 FileProvider / 多选 Photo Picker / PDF 信息页）；识别任务（逐页进度 + 取消 + 后台继续）；编辑器（顶栏三态保存 + LazyRow 缩略图稳定 key + 3 列总览 + 文本/原图 + 缩放/框命中 + 底栏翻页撤销重做导出 + 30s 自动保存）；导出 SAF（三格式 + 状态机 + 成功页打开/分享）；模型中心（分类 + 真实进度 + 校验失败）；设置五组+三许可弹窗。
- **用户真机反馈三问题修复**（`../platforms/ANDROID_BUGFIX_REPORT.md`，提交 `3da6a92`）：多页 Row→LazyRow+稳定 pageId；无返回栈→统一栈+优先级；cacheDir 导出→SAF content://。
- **Windows 三栏编辑器**（`../design/WINDOWS_UI_SPEC_STAGE6.md`，提交 `fd29b2f` + `3092199`）：左文档+搜索 / 中缩放预览+检测框+翻页 / 右当前页文本编辑，可拖分隔条，响应式三档，浅/深主题，Ctrl+O/S/Z/Y/F/Esc/PageUp/Down，保真 PDF 导出。
- **验证**：Android 单测 4 项（`Stage6LogicTest`）入 CI；Android CI #59 success（assembleDebug + testDebugUnitTest）；Windows CI #56 success；四套既有测试回归全过。
- **阻塞（如实）**：Android 真机复测与 §16.5 全部页面深/浅截图（无设备/模拟器）；Windows 桌面实际运行验收（无 Windows 环境）；WorkManager 无暂停 API（提供取消+后台继续）。

## 4. 未验证/未完成摘要（第六阶段迭代 101）

- **英文数据**：✅ 已接入（Teklia/IAM-line，hf-mirror 渠道）；底层非商业许可已登记，权重不公开。
- **SCUT-EPT**：仍需签章申请表+论文+人工审批，未接入（不绕过）。
- **数据增强（§4.3）**：`training/datasets/augment.py`（seeded 结构保持增强）+ 单测 + 对照实验：轻度增强续训使官方 test CER 0.2993→**0.2928**（−2.2%），最终模型 v0.2.1。
- **公式/版面准确率**：无 `verified_human` 标注；评估框架与报告就绪（FORMULA/LAYOUT_EVALUATION_REPORT.md）。
- **真机验收**：按顺序约束留到最后——清单齐备、构建绿色，等待设备（ANDROID/WINDOWS_DEVICE_ACCEPTANCE.md 待建）。
- **Windows GPU CUDA 性能异常**：根因未诊断（`--ort-log-level/--ort-profile` 与基准脚本就绪，需真实 GPU 机器采集）。
- **deployment_ready=0**：中文锁定测试集未建立（HWDB test 已降级为开发参考）、速度/回归/跨书写者证据与权重许可未满足——如实保持。

## 5. 下一步（Top 5）

1. 增强训练对照实验完成后回填 §4.3 结论；如有效则用于后续模型迭代。
2. 基于 `verified_human` 流程人工核实一小批真实样本（`annotation_kit.py`），补充项目级人工核实指标。
3. IAM 注册后接入英文数据，中英混合训练对照。
4. Windows GPU：用 `--ort-log-level/--ort-profile` 在真实 GPU 机器诊断 CUDA 性能异常。
5. 最终阶段：Android/Windows 真机按规划 §11 清单验收 + 签名打包。

## 6. 第四阶段任务进度

| 优先级 | 状态 | 说明 |
| --- | --- | --- |
| P1 基线审计 | ✅ 迭代 76 | 环境报告/测试基线/许可证原文/CI 修复 |
| P2 数据许可与接入 | ✅ 迭代 77/83 | 注册表+门禁下载器+GNT/DGRL 解析+HWDB 全量 |
| P3 统一处理与隔离 | ✅ 迭代 79/82/83 | 转换器/合并/词表 4239/流式划分/泄漏审计 |
| P4 CRNN 复测与候选对照 | ✅ 迭代 78/81 | 4 架构同协议对照；svtr_lite 选定 |
| P5 中英混合能力提升 | ✅ 迭代 84/87 | 两阶段训练+增强 test CER 0.2928；分语言评估 |
| P6 公式/版面/文档重建 | 🟡 | 公式评估工具就绪+增强实现（§4.3）；标注阻塞 |
| P7 Linux 性能与核心测试 | ✅ 迭代 85 | 基准矩阵实测；全量测试复测 |
| P8 模型注册/ONNX/跨平台 | ✅ 迭代 85 | benchmark_verified 模型注册；五条 CI 绿色 |
| P9 真机统一验收 | 🔴 最后阶段 | 无真机/桌面，代码与构建就绪 |

