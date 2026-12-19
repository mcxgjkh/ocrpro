# 项目状态（PROJECT_STATUS）

更新时间：2026-12-19 · 版本：0.3.0-dev（第三阶段迭代 60 起；第二阶段总结 `STAGE2_REPORT.md`、审计 `STAGE2_AUDIT.md`）

## 1. 开发环境实测

| 工具/能力 | 状态 | 说明 |
| --- | --- | --- |
| Linux 终端 / 文件读写 / Git | ✅ 可用 | Ubuntu 24.04，Git 2.43 |
| C++20（g++ 13.3 / clang++）+ CMake 3.28 + Ninja + zlib | ✅ 可用 | 核心库、共享库、基准、89 项单测均实际构建并运行 |
| Python 3.11 + torch 2.15(CPU) + onnx/onnxruntime + Pillow + pypdf + python-docx + rapid_latex_ocr | ✅ 可用 | 训练工程、评估/导出校验/拟合/公式/基准/错误分类工具与 68 项单测 |
| .NET SDK 6.0.301 | ✅ 可用 | `OCRPro.Core` 与其测试在 Linux 上实际构建运行（5 组测试通过） |
| GitHub 推送与 CI | ✅ 可用 | 全部提交已推送；四条 Actions 历次修复后曾全绿，最终状态以最新提交实跑为准（无本地 Android SDK/Windows 主机） |
| Windows 构建（CI） | ✅ 已验证 | GitHub Actions 构建 + .NET 核心测试通过；未做桌面交互测试 |
| Android 构建（CI） | ✅ 已验证 | assembleDebug 成功（含 onnxruntime-android 1.22、JNI 原生引擎、模型下载校验 UI）；未做真机下载/推理验证 |
| GPU 执行提供程序 | 🟡 已实测（外部 Windows 机器） | RTX 2060 6GB / Win11：CUDA 可运行（结果与 CPU 一致，但 8 页 138 s vs CPU 7.4 s，性能异常待查）；DirectML 可运行（9.98 s，需 DirectML.dll ≥1.15.4）；TensorRT 缺 TensorRT 10 运行时不可用；沙箱本机仍无 GPU |
| ONNX Runtime 推理 | 🟢 双端已接入原生引擎 | C++ det+rec（PP-OCRv4/v5/v6 ONNX）+ CTC + 版面 + 校准 + 分块接缝拼接 + 低内存会话；C ABI/JNI/PInvoke 全链路；Android 直链/断点续传模型下载、Room/WorkManager；Windows 模型注册表加载/URL 下载与运行时打包 |
| OCR 模型文件 | 🟢 8 个可下载清单 + 1 个自研实验模型 | PP-OCRv4、v5 mobile/server、v6 tiny/small/medium、RapidLaTeXOCR（Apache-2.0/MIT，SHA-256 全核对，不入库）；手写专用、版面、深度复核仍候选 |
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
| 七 编辑器 | 🟡 部分 | 双端黄色提醒、编辑/确认/撤销/保存/导出、原图预览+框高亮+定位、Windows 多窗口/快捷键 | 自动保存、批量确认、重做（redo）、Android 多页手势 |
| 八 导出模块 | 🟢 核心完成 | 可编辑 DOCX（布局校准+内嵌裁剪图片+OMML）、文字版/保真 PDF、TrueType CJK 子集嵌入+ToUnicode、导出校验 | PDF 图片块仍占位、复杂公式 LaTeX→OMML 子集有限 |
| 九 AI 自主持续优化 | 🟡 部分 | 合成样本回归、基准、指标与回归比较脚本、迭代日志 | 真实模型迭代闭环依赖模型与真实样本 |
| 十 发布准备 | 🟡 部分 | 模型注册表/许可证/部署脚本/文档/基准工具 | APK 签名、Windows 安装包、真机性能报告、人工核实准确率报告 |

## 3. 已验证的测试与数据

- C++ 单元测试：**62 项通过**（ODM、置信度、图像、检测、模型管理、版面、管线、DOCX、PDF、C ABI）。
- Python 单元测试：**21 项通过**（指标 + 导出校验 + PDF 导入 + ONNX 工具）。
- .NET 核心测试：**6 组通过**（含可选真实模型 P/Invoke 端到端）（原生编辑/导出、ODM 模型、仓库原子保存、模型下载/续传/校验/回滚）。
- 导出实测：DOCX 可被 python-docx 打开（9 段 + 1 表）；文字版 PDF 与保真 PDF 可被 pypdf 提取中文文本；保真 PDF 含 1 张页面图像。
- 基准（合成基线，8 页）：平均 **4.83 ms/页**（仅灰度预处理+经典检测），峰值内存 **14.0 MB**；检测召回率 5 个场景均 **1.00**（IoU≥0.5）。**不包含**模型推理耗时。

### 真实样本闭环（迭代 23）
- 用户 8 页中英混合扫描 PDF（本地，不上传）→ RapidOCR PP-OCRv4 ONNX：359 节点，1.08–1.66 s/页（沙箱 CPU）；
- C++ `ocrpro_cli layout`：313 块（paragraph 292 / formula 13 / list 5 / heading 3），32 个待复核节点；
- 导出 DOCX（325 段，0 黄色泄露）与 8 页 PDF 并通过 `validate_exports.py` 校验。

## 4. 未验证/未完成摘要

- 真实手写：仅有用户提供参考（`user_provided`，未独立核实）下的 CER/WER 基线（最佳 v6 small 0.222，远未达 5% 目标）；`verified_human` 准确率与检测召回（需框标注）仍缺。
- CI 已构建出 Android debug APK 与 WinUI 3 应用（已编译），但尚未在真机/模拟器上做交互与性能验证。
- 已完成推送：仓库采用 SHA-256 对象格式，本地仓库已重建为 SHA-256 并推送 21 个提交；描述/topics 已写入，License 被 GitHub 识别为 AGPL-3.0；Actions 首次运行排队中。

## 5. 下一步（Top 5）

1. 获得 GitHub token → 推送本地迭代并验证 4 条 Actions。
2. 接入 ONNX Runtime（Windows 优先）并实现 `OnnxRecognitionEngine`，加载 PP-OCRv5/v6 候选模型。
3. 取得真实手写样本并人工核实，建立 CER/WER 基线；重做置信度校准拟合。
4. 补齐公式后端与 DOCX OMML/PDF 嵌入字体。
5. Android 端接入 PDF 导入、Room 数据库、WorkManager 后台任务与真实模型下载。
