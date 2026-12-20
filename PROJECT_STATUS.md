# 项目状态（PROJECT_STATUS）

更新时间：2026-12-20 · 版本：0.4.0-dev（第四阶段迭代 76；第三阶段总结 `STAGE3_REPORT.md`、基线 `LINUX_ENVIRONMENT_REPORT.md` / `LINUX_TEST_REPORT.md`、第四阶段清单 `STAGE4_PLAN.md`、模型门禁 `MODEL_GATE_REPORT.md`）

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
| 七 编辑器 | 🟡 部分（代码完成） | 双端黄色提醒、编辑/确认/撤销/重做/全部确认/自动保存、原图预览+框高亮+定位、Windows 多窗口/快捷键 | 真机/桌面实际运行验收 |
| 八 导出模块 | 🟢 核心完成 | 可编辑 DOCX（布局校准+内嵌裁剪图片+OMML）、文字版 PDF（Image 块裁剪图 XObject + TrueType 子集嵌入 + ToUnicode）、保真 PDF、CFF/OTF 安全回退、导出校验 | 复杂公式 LaTeX→OMML 子集有限、CFF 字形子集嵌入未支持、PDF 表格/批注结构未做 |
| 九 AI 自主持续优化 | 🟡 部分 | 合成样本回归、基准、指标与回归比较脚本、迭代日志 | 真实模型迭代闭环依赖模型与真实样本 |
| 十 发布准备 | 🟡 部分 | 模型注册表/许可证/部署脚本/文档/基准工具 | APK 签名、Windows 安装包、真机性能报告、人工核实准确率报告 |

## 3. 已验证的测试与数据

- C++ 单元测试：**97 项通过**（ODM、置信度、图像、检测、模型管理、版面、管线与多页并发、公式识别、DOCX、PDF 含图片块、C ABI）。
- Python 单元测试：**73 项通过**（指标/评估/导出校验/PDF 导入/公式工具/基准/模型门禁/标注工具）；训练工程 **13 项通过**。
- .NET 核心测试：**12 组通过**（含可选真实模型 P/Invoke 端到端、公式识别与 ODM 回填）。
- 导出实测：DOCX 可被 python-docx 打开；文字版 PDF 与保真 PDF 可被 pypdf 提取中文文本；文本 PDF 的 Image 块嵌入裁剪图 XObject；OTF(CFF) 字体安全回退 STSong。
- 公式运行时：真实样本 6 页 13 个 Formula 块，C++ 13/13 输出非空且与修正通道顺序后的 Python 参考 13/13 逐字符一致（无 verified_human 真值，不声称准确率）。
- 真实样本基线（`user_provided` 参考，未核实）：v6 small CER 0.2038 / 拉丁 WER 0.2707；分语言 zh 0.2186 / en 0.1517。
- 训练实验（仅合成数据，`experimental`）：预训练印刷 CER 0.0000；单域微调 seen 0.0663 / unseen 0.4177 / print 0.3072；冻结 backbone 0.1382/0.5323；域平衡混合 seen 0.0799 / unseen 0.4188 / **print 0.0005**。
- Windows GPU 外部实测（RTX 2060 6GB / Win11）：CPU 8 页 7.414 s；DirectML 9.978 s（需 DirectML.dll 1.15.4）；CUDA 138.123 s（结果与 CPU 一致但性能异常待诊断）；TensorRT/OpenVINO provider 不可用，回退语义验证通过。
- 模型门禁（`ml/models/model_gate_report.json`）：artifact_verified 9、runtime_verified 8、benchmark_verified 0、deployment_ready 0、production 0、experimental 2。

### 真实样本闭环（迭代 23，历史记录）

- 用户 8 页中英混合扫描 PDF（本地，不上传）→ RapidOCR PP-OCRv4 ONNX：359 节点，1.08–1.66 s/页（沙箱 CPU）；
- C++ `ocrpro_cli layout`：313 块（paragraph 292 / formula 13 / list 5 / heading 3），32 个待复核节点；
- 导出 DOCX（325 段，0 黄色泄露）与 8 页 PDF 并通过 `validate_exports.py` 校验。

## 4. 未验证/未完成摘要

- **真实手写人工核实标注**（`verified_human`、框/版面/公式标注）缺失 → 正式 CER/WER、跨书写者、检测召回、版面与公式准确率均未认证；模型门禁因此无 `deployment_ready`。
- Windows GPU：CUDA 性能异常根因未诊断；TensorRT 10 运行时未补齐；WinML 未实测；异步推理流水线、显存峰值监控、内存/显存预算 OOM 策略仍缺（已实现检测 OOM 降尺寸重试、识别批次回退逐条、DirectML 版本门禁）。
- 真实手写专用模型 / SVTR / Transformer+CTC / TrOCR 等候选未接入对比。
- Android 真机与 Windows 桌面交互/性能验收未执行；签名 APK 与 Windows 安装包未产出。
- 公式：无 `verified_human` 公式标注（准确率未测）；平台 UI 一键触发按钮未接。
- 版面：PP-DocLayoutV4 对比、表格结构、批注/箭头/划线识别未做。
- CFF(Type1/CFF OTF) 字形子集嵌入未支持（已安全回退 STSong）；复杂公式 LaTeX→OMML 仅支持子集。

## 5. 下一步（Top 5）

1. 用 `tools/annotation_kit.py` + `provisional_eval.py` 完成一小批真实手写人工核实标注，产出首批 `verified_human` CER/WER、跨书写者、检测召回与公式准确率。
2. 基于真实标注做候选模型对比与真实数据微调（任务 2/3），通过 `tools/model_gate.py` 补齐 benchmark/deployment 证据。
3. Windows GPU：诊断 CUDA 性能异常（ORT profiling）、补 TensorRT 10 运行时、WinML 实测、异步流水线与显存/内存预算。
4. Android 真机全流程测试（下载/离线识别/编辑/导出/后台恢复/内存温度）与 Windows 桌面验收。
5. 发布：签名 APK、Windows 安装包、升级/卸载验证与最终测试报告。

## 6. 第三阶段（规划任务 0-11）进度

| 任务 | 状态 | 说明 |
| --- | --- | --- |
| 0 文档一致性 | ✅ 已做（持续维护） | 迭代 61/73 全量核对 README/PROJECT_STATUS/ARCHITECTURE/TODO 等 |
| 1 真实数据与基准 | 🟡 工具就绪，标注阻塞 | `annotation_kit.py`、`provisional_eval.py`、目录/清单/哈希；无 verified_human |
| 2 候选模型对比 | 🟡 部分 | v4/v5/v6/CTC-CRNN 合成与 user_provided 对比；SVTR/TrOCR 等未接入 |
| 3 真实数据训练 | 🟡 合成对照完成，真实微调阻塞 | 预训练/微调/冻结/域平衡混合（print CER 0.0005）；需真实标签 |
| 4 模型门禁 | ✅ 工具与报告 | 6 态区分 + 7 条件；0 deployment_ready |
| 5 Windows GPU | 🟡 外部实测 + 脚本/门禁/OOM | CUDA 性能异常、TensorRT/WinML、异步/显存监控待续 |
| 6 Android 真机 | 🔴 阻塞 | 无真机；仅 CI 构建 |
| 7 公式运行时 | ✅ C++/CLI/C ABI/双端绑定 | 13/13 真实公式块一致；UI 按钮待接；准确率待标注 |
| 8 布局优化 | 🟡 部分 | PP-DocLayoutV3 已接入；V4/表格/批注未做 |
| 9 编辑与导出验收 | 🟡 部分 | PDF 图片块嵌入、OTF 回退、双端代码；真机/桌面验收阻塞 |
| 10 发布准备 | 🟡 部分 | 许可证/部署/签名打包脚本；安装包实测阻塞 |
| 11 AI 自主迭代 | ✅ 持续 | `AI_ITERATION_LOG.md` 至迭代 72 |
