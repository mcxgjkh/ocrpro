# OCR Pro 阶段性审核报告

报告日期：2026-12-19 · 版本：0.2.0-dev · 当前提交：`78878fb`（`main`，共 62 个提交）
仓库：<https://github.com/mcxgjkh/ocrpro> · 许可证：AGPL-3.0-only

> 用途：提交规划总调度审核。所有数字均来自仓库中脚本的实际运行与 CI 日志；明确区分「已验证 / 仅 CI 构建 / 未验证」。用户真实样本仅存于本地 gitignored `testdata/real/`，不在仓库或本报告中出现正文。

---

## 1. 执行摘要

- 按《OCR Pro 多平台智能手写笔记识别软件规划》完成 **阶段一至阶段八的核心工程与阶段九的自动化迭代体系**；**P0 / P1 可执行开发项已全部实现**，剩余阻塞为需要人工/真机资源的事项（见 §6）。
- 双端（Android Kotlin/Compose + Windows .NET 6/WinUI 3）共享 C++20 核心引擎与统一 ODM v1.0.0 文档模型；原生 ONNX Runtime 推理（PP-OCRv4/v5/v6 + RapidLaTeXOCR）经 C ABI / JNI / P/Invoke 全链路接入。
- 已实测能力：
  - 7 个可下载模型包（17 个文件，Apache-2.0/MIT）真实下载并逐一核对 SHA-256；
  - 导出：可编辑 DOCX（布局校准、内嵌裁剪图片、公式 OMML）、文字版/保真 PDF（TrueType CJK 子集嵌入 + ToUnicode，文字可复制搜索）；
  - Android：Room 文档库/全文搜索、WorkManager 后台识别/重试、数字版 PDF 原生文字层快路径、原图叠加框预览；
  - Windows：批量/多页/PDF 导入、原图预览与节点框联动、多窗口/快捷键、共享模型注册表与直链下载、运行时与注册表自动打包；
  - 检测：分块接缝片段拼接、低内存 ONNX 会话（真实 8 页峰值 RSS 下降 42%–54%）、`box_expand` 调优（真实样本 CER 0.2222→0.2038）。
- 质量现状：真实 8 页样本在**用户提供参考（`user_provided`，未独立核实）**下，最佳模型 PP-OCRv6 small CER **0.2038**、拉丁词 WER **0.2707**；距规划 5% 挑战目标仍有差距，**尚无 `verified_human` 准确率与框级检测召回**。
- 自动化：C++ **75** 项、Python **45** 项、.NET **9** 组测试通过；4 条 GitHub Actions 在最新相关提交上均 success（见 §5）。
- 未验证边界：无 Android 真机/模拟器运行、无 Windows 桌面交互运行、无真实人工核实标注、无 GPU 后端与真机性能数据。

---

## 2. 仓库与交付物一览

| 项目 | 内容 |
| --- | --- |
| 仓库 | `mcxgjkh/ocrpro`（私有，SHA-256 对象格式），62 commits，main 分支已同步 |
| 许可证 | AGPL-3.0-only（完整 LICENSE 文本，GitHub 已识别） |
| 代码规模 | 引擎/导出/CLI 约 1.09 万行 C++；引擎、导出、工具、双端共 121 个源文件 |
| 核心目录 | `engine/`（C++20 核心与原生 ONNX）、`exporter/`（DOCX/PDF/公式 OMML/TrueType 子集）、`ml/`（注册表、校准配置、运行时探测）、`tools/`（评估/拟合/公式/基准/校验，含 45 项测试）、`apps/android`、`apps/windows`、`apps/cli`、`.github/workflows` |
| 模型策略 | 模型二进制**不入库**（gitignored `OCRProData/Models`），注册表记录 URL/大小/SHA-256/许可证；`tools/fetch_models.py` 支持 wheel 与直链断点续传校验安装；`tools/fetch_fonts.py` 获取文泉驿微米黑（Apache-2.0，SHA-256 校验） |
| 测试字体 | `testdata/fonts/wqy_microhei_subset.ttf`（42 KB，Apache-2.0 子集，仅 ASCII+少量汉字）用于 PDF 字体单测 |
| 文档 | `README / ARCHITECTURE / PROJECT_STATUS / TODO / TEST_REPORT / OCR_EVALUATION / MODEL_REGISTRY / KNOWN_ISSUES / AI_ITERATION_LOG / CHANGELOG / AGENTS / docs/USER_GUIDE / docs/PRIVACY` |

模型注册表：9 个条目，其中 **7 个已核查许可证并登记文件**（PP-OCRv4、PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium、RapidLaTeXOCR），2 个候选无文件（手写专用、版面分析）；17 个文件全部实际下载核对哈希一致。

---

## 3. 规划阶段对齐

| 规划阶段 | 状态 | 说明 |
| --- | --- | --- |
| 一 环境与架构 | ✅ 完成 | Monorepo、CMake/Ninja、ODM v1.0.0、插件接口、测试与日志体系、4 条 CI |
| 二 双平台最小流程 | ✅ 代码完成，待真机运行 | 双端导入→识别→保存→编辑器→导出全链路；Android/Windows 均仅 CI 构建验证 |
| 三 手写识别系统 | 🟡 部分 | 多模型真实实测、置信度校准（合成 + `user_provided` 候选）、公式后端与 OMML；缺人工核实标注、手写专用/英文 Transformer 模型未接入 |
| 四 Windows 高性能引擎 | 🟡 部分 | 原生 ONNX det+rec、分块拼接、低内存会话、模型管理/直链下载；GPU 后端/显存管理未实现 |
| 五 Android 优化 | 🟡 代码完成，待真机 | 轻量模型下载/续传、Room、WorkManager、PDF 文字层、原图预览；无真机性能/稳定性数据 |
| 六 版面与文档结构 | ✅ 核心完成 | XY-cut、标题/列表/公式/段落/缩进、坐标映射、编辑历史/撤销；表格/批注/下划线等属 P2 未做 |
| 七 编辑器 | 🟡 部分 | 黄色提醒、编辑/确认/撤销/保存、原图预览+定位联动、多窗口/快捷键；自动保存/重做/批量确认未做 |
| 八 导出模块 | ✅ 核心完成 | DOCX（布局/图片/OMML）、文字版与保真 PDF（TrueType 子集嵌入）；PDF 图片块仍占位、复杂 LaTeX 有限 |
| 九 AI 自主迭代 | ✅ 运行中 | 合成回归、真实样本基线、拟合/评估/基准工具、回归对比；RSI 迭代 50–51 已产出 |
| 十 发布准备 | 🔴 未开始 | APK 签名、Windows 安装包、真机性能报告、正式核实准确率报告 |

---

## 4. P0 / P1 完成情况

### 4.1 P0

| 任务 | 结论 | 证据 / 缺口 |
| --- | --- | --- |
| 模型注册表可下载清单（PP-OCRv5/v6 等） | ✅ 完成 | 7 模型包/17 文件真实大小、SHA-256、URL、许可证说明；`fetch_models.py` 直链续传与校验失败清理有单测与实际安装验证 |
| 真实 8 页样本人工核实 → 首批 CER/WER 与检测召回 | 🟡 部分 | 用户上传 `识别结果.md`（明确为**其他工具生成**）→ 导入为 `user_provided`（非核实）参考，产出 6 模型 CER/WER 基线；**`verified_human` 与框级检测召回**仍待人工 |
| 双端「导入→识别→展示→保存」流程 | ✅ 代码完成 / 待运行 | Android 图片/PDF/批量后台识别+编辑器预览定位；Windows 图片/批量/数字版 PDF 文字层/扫描版渲染 OCR + 预览联动；CI 构建通过，未真机/桌面运行 |

### 4.2 P1

| 任务 | 结论 | 证据 / 缺口 |
| --- | --- | --- |
| 四类模型实测对比与选择 | 🟡 部分 | 6 个通用 ONNX + 公式模型在真实 8 页与合成集对比完成；手写专用/英文 Transformer 无许可证可核验的 ONNX 制品，仍为候选 |
| 置信度校准拟合与阈值标定 | ✅ 机制完成，候选未启用 | 校准 JSON 支持 `params`+`thresholds`、CLI `--calibration/--model-id`；合成 profile（ECE 0.258→0.122）；真实 `user_provided` profile（ECE 0.400→0.075；调优后 24/271 复核，查准 0.917/查全 0.168）；未设生产默认 |
| 公式识别后端 + DOCX OMML；PDF 公式排版 | 🟡 部分 | RapidLaTeXOCR 后端 + `formula_ocr.py`；OMML 支持分数/根/上下标/重音/希腊字母/`aligned` 等环境，失败安全回退；真实 3 公式 3/3 得 LaTeX、1/3 平衡可转 OMML；PDF 公式仍按文本排版（非真结构） |
| DOCX 内嵌图片块 | ✅ 完成 | 图片块裁剪原图以 PNG 内嵌（DrawingML/关系/内容类型），缺图降级占位；python-docx 读出 1 inline shape 120px→1,143,000 EMU |
| PDF TrueType CJK 子集嵌入 | ✅ 完成 | TTF/TTC 解析、cmap 4/12、复合字形闭包、子集重建、CIDFontType2/Identity-H/FontFile2/ToUnicode；真实 8 页完整 TTC 导出 0.03 s、1239 字形 143 KB、pypdf 提取 8291 字符、fontTools 解析通过；无字体回退 STSong |
| Android：PDF 文字层、Room、WorkManager | ✅ 代码完成 / 待真机 | C++ PDF 文字层解析（Flate/ASCII85/ASCIIHex、ToUnicode bfchar/bfrange、Tj/TJ）+ JNI；数字版 PDF 直建文档，扫描版渲染+OCR；Room 索引/搜索；WorkManager 重试/进度；CI 构建通过 |
| Windows：运行时打包、批量、多窗口、联动、快捷键 | ✅ 代码完成 / 待运行 | 注册表加载、逐文件 URL 下载、csproj 自动复制 dll/注册表、数字版 PDF 文字层、批量/多窗口/预览框联动/Ctrl+O/S/Z；.NET 9 组测试通过、CI 构建通过 |
| `preserve_layout` 坐标校准 | ✅ 完成 | 按页面像素尺寸映射到 A4 可打印区（1 英寸边距）并限幅；单测覆盖 |
| 分块接缝文本行合并 | ✅ 完成 | 仅合并相邻块接缝两侧、同行/同列（重叠≥60%、尺寸比≤2.2、容差≤12px）的片段；3 项新单测（横跨三块、同块词不合并、纵向接缝） |
| 端到端模型推理基准 | ✅ Linux 完成 | `tools/benchmark_native.py` + 6 模型 8 页实测；Windows/Android 真机/GPU 未测 |

---

## 5. 关键实测数据（可复现）

### 5.1 测试与 CI

- 本地：`./build/ocrpro_core_tests` **75 tests, 0 failed**；`python3 -m unittest discover -s tools/tests` **45 tests OK**；`dotnet run --project apps/windows/tests/OCRPro.Core.Tests` **9 组全部通过**。
- 导出校验：`tools/validate_exports.py` 校验 DOCX/PDF 结构与文本、图片关系、高亮策略；真实导出文件通过。
- GitHub Actions 最近相关提交：Core Engine CI `78878fb` success（含 Python 测试与导出校验）；Android CI `78878fb` success；Windows CI `78878fb` success；Python Tools CI 最近运行 `f741c15` success（`78878fb` 未改 `tools/**` 未触发该工作流，其 Python 测试由 Core CI 覆盖）。
- 构建修复记录（均已入日志）：Windows `checkout@v7`/SHA-256、NDK 多字节字面量、JNI 符号、ONNX Runtime 版本 1.22.0、ORT UAF/重复 softmax、WinUI x:Bind 转换器与 `Microsoft.UI.ColorHelper`、Core ctest 工作目录 fixture 路径、Windows 路径反斜杠转义、Android SnapshotStateMap/KSP→kapt。

### 5.2 真实 8 页样本 × 用户提供参考（`user_provided`，未独立核实）

参考由 `识别结果.md` 导入：8 页、约 7,951 字符、`reference_status=user_provided`、本地 gitignored。运行环境：Linux x64 CPU 沙箱，ORT 1.18.1，C++ 原生单进程逐模型 8 页。

| 模型 | 节点 | 8 页耗时 | 峰值 RSS | CER | 拉丁 WER | 备注 |
| --- | --- | --- | --- | --- | --- | --- |
| PP-OCRv6 small（调优 box_expand 0.28） | 271 | 11.03 s | 585 MiB | **0.2038** | **0.2707** | 当前最佳综合 |
| PP-OCRv6 small（原 0.08） | 271 | 15.97 s | 584 MiB | 0.2222 | 0.3457 | 迭代 46 基线 |
| PP-OCRv6 medium | 286 | 42.44 s | 1023 MiB | 0.2283 | 0.3333 | 0.08 基线，未重测 |
| PP-OCRv5 server | 295 | 43.86 s | 1572 MiB | 0.2421 | 0.4295 | 0.08 基线，未重测 |
| PP-OCRv6 tiny | 254 | 8.03 s | 394 MiB | 0.2605 | 0.5944 | 最快最省 |
| PP-OCRv5 mobile | 314 | 16.98 s | 510 MiB | 0.2800 | 0.5035 | 0.08 基线 |
| PP-OCRv4 | 416 | 20.45 s | 562 MiB | 0.4751 | 0.9162 | 旧基线 |

- 结论：Windows 默认模型顺序改为 v6 small → medium → v5 server → tiny → v5 mobile → v4；Android 保持 v6 tiny 优先。
- 约束：此表为 **`user_provided` 参考基线**，不是 `verified_human` 准确率；未计算检测召回（需框标注）。

### 5.3 检测性能与内存（同一真实 8 页）

| 模型 | 迭代 36 耗时 / RSS / 节点 | 迭代 42 后 耗时 / RSS / 节点 | 变化 |
| --- | --- | --- | --- |
| v6 small | 12.94 s / 1180 MiB / 296 | 12.81 s / 655 MiB / 271 | RSS −44%（节点减少含接缝片段合并） |
| v6 tiny | 6.12 s / 679 MiB / 258 | 5.42 s / 392 MiB / 254 | RSS −42%，耗时 −11% |
| v5 mobile | 12.93 s / 1142 MiB / 354 | 16.18 s / 521 MiB / 314 | RSS −54%，耗时 +25%（低内存会话重复分配；可用 `--det-low-memory 0`） |

低内存复用前峰值：v5 server 4.7 GiB、v6 medium 2.0 GiB（低内存后 v5 server 1.57 GiB、v6 medium 1.02 GiB）。合成检测基准 5 场景召回保持 **1.00**、平均 4.85 ms/页。

### 5.4 置信度校准（候选，未设为生产默认）

- 合成验证页（`verified_synthetic`，28 节点）：v6 small 全局 a=0.493、b=-0.751，ECE 0.258→0.122，Brier 0.270→0.203；提醒查全 0→0.778、查准 0.368。
- 真实样本（`user_provided`，未核实；调优前输出 271 节点、节点准确率 0.487，`node CER≤0.2` 判对）：全局 a=0.196、b=-0.533，配置文件附带阈值 high/medium/low = 0.52/0.45/0.35；ECE 0.400→0.075，Brier 0.391→0.245；复核 38/271，查准 0.921、查全 0.252。
- 检测框扩张 0.28 调优后（节点准确率 0.517），同一 profile：复核 **24/271**（High 96 / Medium 151 / Low 21 / VeryLow 3），查准 **0.917**、查全 **0.168**；用调优后数据重拟合会使 Platt 斜率触底 0.05（原始置信度区分度弱），故保留原参数。
- 配置文件：`ml/models/calibration/ppocrv6-small-synthetic-platt.json`、`ppocrv6-small-user-provided.json`；均为候选，生产默认仍为 identity。

### 5.5 公式、导出、字体

- 公式后端：真实 8 页布局出 3 个公式块，RapidLaTeXOCR **3/3** 输出非空 LaTeX（含加载 4.84 s、RSS 335 MB）。输出中 1/3 花括号平衡（可转 OMML，含 4 个重音结构），2/3 模型输出本身括号不平衡 → 按设计回退可编辑 LaTeX 文本，不编造公式结构。合成公式冒烟：`E = mc^2` → `E=m c^{2}`，复杂分式存在字符混淆，无公式准确率统计。
- DOCX：`validate_exports.py` + python-docx 验证文本/表格/图片/OMML/高亮策略；默认导出不含低置信黄色标记，真实荧光笔字段保留。
- PDF：真实 8 页用完整文泉驿微米黑 TTC 导出嵌字 PDF（0.03 s、子集 1239 字形 143 KB），pypdf 可提取 8291 字符；`--fidelity` 保真 PDF 图像 + 不可见可搜索文字层校验通过；不传字体时回退 STSong-Light。
- PDF 原生文字层：reportlab 2 页 PDF（ASCII85+Flate）正确提取；真实扫描样本正确判定无文字层并走渲染；自有导出 PDF（回退字体与嵌入子集）提取通过。

---

## 6. 未验证项、已知问题与合规声明

### 6.1 未验证 / 阻塞（需外部资源或人工）

1. **人工核实标注**：`识别结果.md` 为其他工具输出，按规则只能作为 `user_provided` 基线；`verified_human` 准确率、公式准确率与检测框召回均未成立。
2. **真机/桌面运行**：Android APK 与 WinUI 3 均只在 CI 构建通过，未在模拟器/真机/Windows 桌面交互验证（权限、JNI、P/Invoke、界面帧率、崩溃恢复、WorkManager 进程被杀恢复未知）。
3. **性能数据**：Windows/Android 真机、GPU 后端、显存均未测；现有均为 Linux x64 CPU 沙箱。
4. **模型候选**：手写专用、英文 Transformer、版面分析、深度复核模型未接入；`box_expand=0.28` 与校准参数基于单一未核实参考选择，存在过拟合风险。
5. **功能缺口**：PDF 公式仍为文本排版（非真结构）；PDF 图片块仍占位；表格/批注/下划线/删除线/文字颜色识别未实现；CFF/OTF 字体（含 Noto CJK CFF）不支持嵌入（仅 TrueType glyf）；复杂 LaTeX（矩阵/多行对齐等部分支持）覆盖有限；编辑器无自动保存/重做/批量确认。

### 6.2 隐私与合规

- 用户样本、参考原文、模型二进制、提取字体均存于 gitignored 本地目录，不进入仓库；公开文档/日志不含笔记正文；所有测试与报告只写聚合数字。
- 7 个已登记模型包均完成许可证核查并记录来源与说明（PP-OCR 系 Apache-2.0；RapidLaTeXOCR 仓库 MIT，PyPI 元数据标注 Apache-2.0 的不一致已在注册表注明）。
- 默认本地离线处理；仅在用户点击下载模型或字体时联网。

---

## 7. RSI 迭代记录与下一步

已执行自主改进闭环（迭代 50–51）：

1. 暴露检测参数 → 在真实样本上扫描 `box_expand`（0.08→0.36）与阈值组合 → 取拐点 0.28 → 默认值更新并验证 C++/合成基准无回归；
2. 复测校准 profile 在新输出上的一致性，针对「重拟合斜率触底」保留原参数并同步所有指标文档。

下一批 RSI 队列（按优先级）：

1. 在独立核实/多样本上复核 `box_expand` 与校准阈值（防过拟合）；
2. 最差页（第 4 页 CER≈0.37）错误分析：碎片框合并、裁剪预处理、行识别上下文；
3. PDF 公式真结构排版（分式/根号/上下标）与公式 LaTeX 不平衡容错；
4. 表格/批注/下划线/颜色识别（规划 P2）；
5. 应用内模型/校准管理 UI 与真机性能采样。

---

## 8. 复现验证命令

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/ocrpro_core_tests                      # 75 tests
python3 -m unittest discover -s tools/tests    # 45 tests
OCRPRO_LIBRARY_PATH=$PWD/build/libocrpro.so dotnet run --project apps/windows/tests/OCRPro.Core.Tests  # 9 groups
./build/ocrpro_bench --testdata testdata --out benchmarks/results/bench_latest.json

# 模型与字体（可选，需联网；写入 gitignored OCRProData/）
python3 tools/fetch_models.py --model ppocrv6-small-onnx
python3 tools/fetch_fonts.py --font wqy-microhei

# 真实样本参考导入与评估（本地，样本不入库）
python3 tools/import_provided_reference.py --markdown <本地参考.md> --out-dir testdata/real/user_mixed_01/references_provided/pages
python3 tools/evaluate_real.py --reference-dir testdata/real/user_mixed_01/references_provided/pages --model v6s=<本地ODM.json>
python3 tools/benchmark_native.py --models ppocrv6-small-onnx rapidocr-ppocrv4-onnx --images <本地页面.png>
```

---

## 9. 需总调度审核/裁决事项

1. 是否认可 `user_provided` 参考基线作为**阶段性内部指标**（不作为对外准确率），以及由谁/如何完成人工核实或框标注；
2. 是否提供 Android 真机/模拟器与 Windows 桌面运行环境，以把「CI 构建通过」升级为「运行验证通过」；
3. 手写专用 / 英文 Transformer 候选模型的选型与许可证批准（当前无可用 ONNX 制品）；
4. 下一阶段资源是否投入到识别精度（CER 0.204→更低）、PDF 公式真结构排版，还是表格/批注等 P2 能力。
