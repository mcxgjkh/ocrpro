# AI 迭代日志（AI_ITERATION_LOG）

环境：Ubuntu 24.04 沙箱，无 Android SDK、无 Windows 主机、无模型文件。每轮迭代均本地构建/测试并提交独立 commit。

| # | Commit | 迭代内容 | 验证结果 |
| --- | --- | --- | --- |
| 1 | `e1a07c4` | 仓库骨架、AGPL-3.0、CMake、ODM v1.0.0 模型与 JSON/编辑/撤销 | C++ 7 项通过 |
| 2 | `19af687` | 置信度 Platt 校准、阈值分级、提醒/荧光笔分离 | C++ 13 项通过 |
| 3 | `38f03dd` | 图像解码与预处理（旋转/裁剪/去阴影/阈值/倾斜/透视/分块） | C++ 28 项通过 |
| 4 | `343b8c6` | 文本检测接口与经典连通域行检测基线 | C++ 31 项通过 |
| 5 | `31182b3` | SHA-256、模型注册表（许可证门禁）、模型存储（校验/激活/回滚）、识别接口/Replay 夹具、运行时探测 | C++ 36 项通过 |
| 6 | `24e908b` | 版面分析：XY-cut、标题/列表/公式/段落、缩进；修复 UTF-8 正则误匹配 | C++ 41 项通过 |
| 7 | `8a35840` | 管线编排：分块检测、级联/回退、坐标逆映射、预处理仿射跟踪 | C++ 45 项通过 |
| 8 | `10ddb25` | DOCX 导出（ZIP/OpenXML/编号/表格/布局帧/高亮策略） | C++ 49 项；python-docx 打开验证 |
| 9 | `c69d305` | PDF 导出（文字版 + 保真图像+不可见文字层） | C++ 52 项；pypdf 中文提取验证 |
| 10 | `1c0323f` | 共享 C ABI 库 libocrpro | C++ 54 项通过 |
| 11 | `53ff626` | Python OCR 指标（CER/WER/行匹配/检测召回/临时标注隔离） | Python 6 项通过 |
| 12 | `33bc71a` | 合成样本生成器（8 图+1 PDF）与导出校验工具 | Python 9 项通过；真实导出文件校验通过 |
| 13 | `1f5de6d` | Android Kotlin/Compose 骨架 + JNI + 文档存储/编辑器 | 未构建（无 SDK），已标注未验证 |
| 14 | `a3850f3` | Windows .NET 核心 + WinUI 3 骨架 + 模型下载续传/文档仓库 | .NET 5 组测试在 Linux 通过；WinUI 未验证；修静态字符串误 free |
| 15 | `355eb69` | 构建/测试/基准脚本（sh+ps1）与 4 条 GitHub Actions | 脚本语法/本地可执行部分已验证 |
| 16 | `c37ff32` | 检测修复：细小符号（"=" 等）与同行碎片合并 | 合成基线检测召回 0.33/0/0.25/0.17/0 → 全部 1.00；54 项通过 |
| 17 | `849f026` | C++ 基准工具（逐页延迟、召回、峰值内存） | 4.83 ms/页，峰值 14.0 MB |
| 18 | `ba4d63d` | 文档体系补全（README/AGENTS/架构/状态/TODO/评估/基准/已知问题/模型注册表/隐私/使用说明） | 与实测数据一致 |

## 问题与修复记录

- **发现**：检测器在真实感渲染字体上把一行拆成词块且漏掉 "=" 等细笔画，检测召回仅 0–0.33。  
  **定位**：细小连通域在行分组阶段因高度比被拒绝，随后被行高阈值过滤。  
  **修复**：保留小行组到合并阶段；后处理将处于大行垂直带内的小碎片按间距吸收；合并后再按最小行高过滤。  
  **回归**：3 项检测单测 + 54 项全部通过；合成基线 5 场景召回均为 1.00。
- **发现**：Windows `.NET` 测试首次运行 `free(): invalid pointer`。  
  **原因**：`ocrpro_version()` 返回静态字符串却被 `ocrpro_free` 释放。  
  **修复**：区分静态字符串（不释放）与 malloc 字符串（释放）；测试通过。
- **发现**：中文标题/列表正则使用多字节字符类导致匹配失败。  
  **修复**：改用 UTF-8 前缀匹配与 ASCII 解析；相关单测通过。
| 19 | `7c92925` | PDF 导入工具（原生文字层优先/否则渲染）；真实 8 页样本本地导入（gitignored，不上传） | Python 11 项通过 |
| 20 | 本次 | 真实扫描检测鲁棒性修复：噪点/横竖长线过滤、稳健中位字高行聚类、保守碎片合并、新增边框过滤单测 | C++ 55 项通过；合成召回 5×1.00；真实第1页由 1 个整页框恢复为可分行框（8 页 44/19/43/15/46/12/19/49，无真值未算召回） |

## 19-20 轮问题与修复

- **发现**：真实扫描 PDF 页包含黑色扫描边框、浅灰横线（本子横格）与大量 2–6px 噪点，初始检测只输出 1 个整页框。  
  **定位**：垂直页边线（3×478px）与横向框线未被过滤，成为高度异常的“行”；同时大量噪点把中位字高拉到 7px，行聚类半径失真。  
  **修复**：过滤长细横/竖线；用面积≥20 且高≥6 的连通域估计中位字高；小噪点不新建行；碎片合并改为保守规则（碎片中心必须落在大行垂直带内、相对大行高度限距，禁止逐步横向/纵向链式扩张）。  
  **验证**：54→55 项单测通过；合成基线召回保持 1.00；真实第 1 页不再出现整页单框，页边横线不再成为区域。
- **环境阻塞**：GitHub 连接器 token 可读仓库但无法写入（推送 403、PATCH 403 “Resource not accessible by integration”）。所有 commit 仍只在本地，等待有写权限的细粒度 PAT 或调整连接器权限。
| 21 | 本次 | 仓库转换为 SHA-256 对象格式以匹配 GitHub 仓库；推送 21 个提交；写入仓库描述/topics；文档同步新哈希 | 推送成功，GitHub 识别 License=AGPL-3.0；3 条 Actions 排队 |
| 22 | `f98c4ef` 等 | 仓库切换 SHA-256 对象格式并推送；修复 checkout v7、跨平台测试临时路径、CI 依赖、NDK 多字节字符、Android C ABI 链接、Kotlin 字符串模板；四条 Actions 全绿 | 55 C++ / 14 Python / .NET / Android APK / WinUI 构建全部通过 |
| 23 | 本次 | 真实模型闭环：`tools/onnx_ocr.py`（RapidOCR PP-OCRv4 ONNX）+ `ocrpro_cli`（layout/export）+ 模型注册表 SHA-256 + 真实 8 页样本实测 | 359 节点、318 块、32 待复核、1.1–1.7 s/页；DOCX/PDF 导出校验通过；14 Python 测试通过 |

## 22-23 轮问题与修复

- GitHub 仓库为 SHA-256 对象格式：连接器 token 无写权限（改用用户细粒度 PAT）；本地 SHA-1 仓库改为逐提交重建的 SHA-256 仓库；`actions/checkout@v4` 不支持该格式 → 升级 v7。
- CI 首跑失败逐项修复：poppler-utils/reportlab/fonts-noto-cjk 缺失、Windows 测试硬编码 `/tmp`、`setup-android@v3` 失效 → v4、NDK 拒绝多字节字符字面量、JNI 未链接 `ocrpro_c_api.cpp`、Kotlin label 模板语法。
- 真实 OCR：以 Apache-2.0 的 RapidOCR PP-OCRv4 ONNX 验证参考链路（模型不入库，SHA-256 入注册表），真实样本仅本地处理未上传。
| 24 | 本次 | 公式误报修复：真实词汇笔记中的同义词等号（despair = hopelessness）被判为公式；新增短 token/数学符号判据并排除含 CJK 的等号行；真实样本公式块 31→13，段落块 279→292 | C++ 56 项通过 |
| 25 | 本次 | Android PDF 导入：`PdfImporter` 用 PdfRenderer 逐页渲染 PNG 到应用私有目录并接入首页「导入 PDF」；文档更新 | 由 Android CI 编译验证（本地无 SDK）；待真机验证 |
| 26 | 本次 | 模型获取工具 `tools/fetch_models.py`：PyPI 下载 wheel、按注册表 SHA-256 校验、原子安装到 `<Models>/<Category>/<id>/<version>`、CURRENT/HISTORY 激活；3 个新测试 | Python 21 项通过；RapidOCR 3 个模型文件实际校验安装到 gitignored `OCRProData/Models` |
| 27 | 本次 | 新增 `tools/validate_odm.py`（结构不变量校验）+ 3 个测试；真实样本 ODM 校验通过（0 issues） | Python 21 项通过 |
| 28 | 本次 | 引入 ONNX Runtime 1.18.1 C API 头（MIT）与动态加载封装：`OnnxRuntimeLibrary`/`OnnxSession`（元数据、张量推理、错误处理）；真实 PP-OCRv4 rec 模型元数据 6623 字符表与 6625 类输出验证 | C++ 57 项；env 下真实模型会话通过 |
| 29 | 本次 | C++ 原生 `OnnxRecognitionEngine`（IRecognitionEngine）：裁剪预处理 NCHW 48 高归一化、动态宽度、CTC greedy（概率/对数兼容）、元数据字符表；印刷行裁剪实测 "Force equals mass times acceleration." conf=0.96 | C++ 60 项；env 下真实模型推理通过；真实手写裁剪受经典检测框质量限制 |
| 30 | 本次 | C++ 原生 ONNX DBNet 文本检测器 `OnnxTextDetector`（ITextDetector）：min-side 缩放至 32 倍数、概率图阈值/2x2 膨胀/连通域框、均值过滤与回映原图；`ocrpro_cli recognize` 串联原生检测+识别+版面+校准+ODM；真实第1页实测 67 节点/61 块/均值置信度 0.713/总耗时 2.07s/RSS 611MB | C++ 61 项；真实页检测 59 区域，原生 OCR 可输出结构化 ODM（识别文本仍有错字，需后续精度优化与真实标注评估） |
| 31 | 本次 | C ABI 新增 `ocrpro_engine_create_onnx/process_images/destroy`；Android JNI `NativeBridge` + `RecognitionService` 真正调用原生引擎生成 ODM 并保存打开编辑器；Windows P/Invoke `OcrEngineService` + MainViewModel 识别图片并落库；C++/C# env-gated 端到端测试 | 本地 C++ 61 项 + .NET 测试（含真实模型 P/Invoke 识别）通过；Android CI 重新编译验证 |
| 32 | 本次 | Android 打包 `onnxruntime-android` 1.22.0（提供 libonnxruntime.so）；资产注入模型注册表；`ModelInstaller` 从 PyPI 下载 wheel、逐文件 SHA-256 校验、原子安装并写 CURRENT；模型页下载/状态 UI；INTERNET 权限仅在显式下载时使用 | Android CI 编译验证；待真机下载验证 |
| 33 | 本次 | 部署脚本 `scripts/fetch_onnxruntime.ps1/.sh`（官方 GitHub release 1.18.1）；使用说明补充真实模型/运行时部署步骤；修复 Windows CreateSessionW 宽字符路径与 Android ORT Maven 版本 | 脚本本地可执行；Windows/Android CI 验证中 |
| 34 | 本次 | 文档与状态同步到迭代 33：原生 C++ ONNX 全链路实测数据、C ABI/JNI/PInvoke 接入、真实模型部署脚本、测试计数（C++ 62 / Python 21 / .NET 6 组） | 与当前代码和 CI 状态一致 |
| 35 | 本次 | P0 模型清单：登记 PP-OCRv5 mobile/server、PP-OCRv6 tiny/small/medium 共 5 个模型包的直链、大小、SHA-256、Apache-2.0 许可证依据（RapidOCR 3.10.1）；`fetch_models.py` 支持直链断点续传校验安装与 `--model list`；`ModelFile` 增加 `url` 字段与校验；C++ 引擎原样兼容 v5/v6 模型 | C++ 62 项、Python 24 项通过；10 个模型文件实际下载哈希与 RapidOCR 清单逐一一致；真实第1页 v5 mobile 49 节点/2.42s/557MB，v6 tiny 36 节点/0.83s/357MB |
| 36 | 本次 | P0/P1 评估闭环：`tools/provisional_eval.py`（多模型几何聚类共识临时参考、CSV 人工核对表、`verified_human` 回写、页级 CER/WER 评估且强制区分核实状态）+ 5 项单测；6 模型 8 页实测耗时/内存与临时 CER 对比写入 OCR_EVALUATION | Python 29 项通过；临时参考 570 行（272 共识/298 分歧，非核实）；v6 medium/v5 server/v6 small 临时 CER 0.269/0.279/0.272 领先，v6 tiny 0.77 s/页 679 MiB 最快最省；正式 CER/WER 待人工核对 |
| 37 | 本次 | P0 双端流程补齐：Android 图片/PDF 后台识别→保存→编辑器，编辑器显示原图+待复核黄框+点节点定位/"原图定位"，模型页支持 v6 tiny/v5 mobile/v4 直链断点续传下载与 SHA-256 校验；Windows 支持图片/批量/PDF（Windows.Data.Pdf 渲染）识别→保存→原图预览+框高亮联动，模型自动发现 v6 tiny→small→v5m→v4 | .NET 6 组测试通过；Android/Windows 由 CI 构建验证（无本地 SDK/Windows 主机运行验证） |
| 38 | 本次 | P1 DOCX：图片块裁剪原图并以 PNG 内嵌（word/media + rels + content type，缺失原图降级占位）、`image_root` 相对路径解析；`preserve_layout` 按页面真实像素尺寸映射到 A4 可打印区域（1 英寸页边距）并限幅 | C++ 64 项通过；python-docx 打开含图片 DOCX：1 inline shape（120px→1,143,000 EMU）；validate_exports 校验图片关系与媒体通过 |
| 39 | 本次 | P1 公式链路：`exporter/formula/latex_omml`（分数/根号/上下标/希腊字母/运算符/函数→OMML，不支持则安全回退文本，不编造）；DOCX Formula 块输出 `<m:oMathPara>`；`tools/formula_ocr.py` 接入 RapidLaTeXOCR ONNX（Apache/MIT 归属登记、4 文件哈希核对）裁剪公式块填 `formula_latex`，失败标 `unrecognized`；新增公式注册表条目 | C++ 66 项、Python 34 项通过；合成公式 `E = mc^2`→LaTeX `E=m c^{2}`→DOCX OMML 校验通过；合成复杂分式有字符混淆，公式准确率未测 |
| 40 | 本次 | P1 PDF 字体：`exporter/pdf/ttf_font`（TTF/TTC 解析、cmap 4/12、复合字形闭包、字形/CID 重映射、hmtx/hhea/maxp/head/cmap/loca/glyf/post 子集重建、ToUnicode CMap、UTF-16BE 代理对）；PDF 嵌入 CIDFontType2/Identity-H/FontFile2；文字版与保真版均可用，无字体/失败回退 STSong；CLI `--font`；`fetch_fonts.py`（文泉驿微米黑 Apache-2.0，哈希校验）；提交 42KB 测试字体子集 | C++ 68 项通过；真实 8 页样本用完整 5.2MB TTC 导出 8 页嵌字 PDF：0.03 s、嵌入子集 1239 字形 143 KB、pypdf 抽取 8291 字符、fontTools 解析子集通过；`validate_exports.py --pdf` ok |
| 41 | 本次 | P1 置信度校准：`tools/fit_calibration.py`（仅接受 verified* 参考、镜像 C++ Platt 拟合、ECE/Brier/黄色提醒 P/R、输出 Calibrator JSON）；CLI `recognize --calibration` 加载应用；在 8 张合成验证页（v6 small，28 节点，准确率 0.679）拟合全局参数 a=0.493 b=-0.751 | C++ 69 项、Python 38 项通过；合成集 ECE 0.258→0.122、Brier 0.270→0.203；提醒召回 0→0.778（查准 0.368，19/28 被标）；仅合成验证，未用于真实手写 |
| 42 | 本次 | P1 分块边界拼接（跨相邻块接缝的同行/同列片段合并，容差≤12px，不合并同块词/异行）+ 低内存 ONNX 会话（禁 arena/mem pattern）+ 检测长边限幅 2048 + CLI 参数 `--det-max-side/--det-low-memory`；3 项拼接单测 | C++ 72 项通过；合成基准召回 5×1.00；真实 8 页 v6 small RSS 1180→655 MiB（−44%）耗时持平，v6 tiny 6.12→5.42 s/RSS −42%，v5 mobile RSS −54% 但耗时 +25% |
| 43 | 本次 | P1 Android + PDF：C++ 原生 PDF 文字层提取（Flate/ASCII85/ASCIIHex、ToUnicode bfchar/bfrange、Tj/TJ、CLI `pdf-text`）+ C ABI/JNI；Android `PdfImporter.importSmart` 数字版 PDF 走原生文字层直建 ODM，扫描版渲染后交 WorkManager；Room 数据库（文档/节点索引、`LibraryRepository`、首页全文搜索）；`RecognitionWorker`（WorkManager 后台识别、重试、进度、Room 索引）；编辑器保存同步索引 | C++ 73 项通过；reportlab 2 页 PDF 正确提取 35 字符、真实扫描样本正确回退渲染；Android 编译由 CI 验证（无本地 SDK/真机） |
| 44 | 本次 | P1 Windows：`ModelRegistry` 加载共享注册表（仅 license_checked 且有文件条目）、`ModelFileSpec.Url` 逐文件直链下载；csproj 自动复制 `OCRProData/Runtime/onnxruntime.dll` 与注册表到输出；WinUI 新窗口（多窗口）与 Ctrl+O/S/Z 快捷键；新增 2 组 .NET 测试 | .NET 8 组测试在 Linux 通过；WinUI 构建由 Windows CI 验证 |
| 45 | 本次 | P0/P1 收尾：`tools/benchmark_native.py`（按共享注册表自动定位已安装模型、CLI 端到端耗时/RSS/节点数）+ 2 项单测；真实样本前2页实测 v6 tiny 0.68 s/页 345 MiB、v6 small 1.70 s/页 528 MiB、v4 2.05 s/页 519 MiB；全量测试与文档（PROJECT_STATUS/TEST_REPORT/TODO/KNOWN_ISSUES）同步 | C++ 73、Python 40、.NET 8 组通过；四条 CI 以最新提交为准（Android/Windows/WinUI 仅 CI 构建，未真机/桌面运行） |
| 46 | 本次 | 用户上传 `识别结果.md` 参考接入：`import_provided_reference.py`（`user_provided` 非核实状态、本地 gitignored）+ `evaluate_real.py`；当前引擎重跑 6 模型 8 页：v6 small CER 0.222/拉丁WER 0.346 最佳，v6 medium 0.228、v5 server 0.242、v6 tiny 0.261、v5 mobile 0.280、v4 0.475；v6 small 真实样本校准拟合（节点CER≤0.2 正确率 0.487，ECE 0.400→0.075，阈值 0.45 时查准 0.921/查全 0.252，未设默认）；Windows 默认模型顺序改为 v6 small 优先 | Python 45 项通过；参考未独立核实且无框标注，检测召回与 verified 准确率仍待确认 |
| 47 | 本次 | P1 Windows PDF 原生文字层快速路径：P/Invoke `ocrpro_pdf_extract_text`、`PdfTextLayerService`、`TextLayerDocumentBuilder`（每页一段 ODM，未还原版面），`OnImportImage` 数字版 PDF 直建文档/扫描版回退渲染；新增 .NET 测试 | .NET 9 组测试通过；与 Android 文字层路径对齐（Windows 桌面运行待验证） |
| 48 | 本次 | P1 校准配置可用化：`Calibrator` 支持可选 `thresholds` 字段（JSON 往返、非法排序忽略）、CLI `--model-id` 与阈值随配置生效；修复 CLI 结尾重复 `apply(doc)` 使用默认阈值覆盖校准结果的 bug；真实样本 profile 移除过拟合的按类参数（仅全局参数 + high 0.52/medium 0.45/low 0.35） | C++ 74 项通过；真实 8 页 CLI 端到端：review 38/271（High 57 / Medium 176 / Low 32 / VeryLow 6），对 user_provided 参考查准 0.921/查全 0.252（参考未核实，仍非默认） |
| 49 | 本次 | 真实样本公式链实测：8 页 v6 small 布局出 3 个 Formula 块，RapidLaTeXOCR 3/3 输出 LaTeX（0 失败，4.84 s 含加载，RSS 335 MB）；扩展 LaTeX→OMML：aligned/array/cases/matrix 环境→eqArr（cases 带定界符）、\dot/\hat/\bar/\vec/\tilde 重音→m:acc、\displaystyle 等样式 no-op、\mathcal/\mathbb 与 \ell/\varrho/\implies 等符号；空单元格容忍；真实 3 个公式中 1 个括号平衡输出 OMML（带 4 个重音），2 个模型输出本身括号不平衡→按设计回退可编辑 LaTeX 文本 | C++ 75 项通过；validate_exports 校验真实公式 DOCX 通过 |
| 50 | RSI | 真实样本（user_provided 参考）上做检测框扩张/阈值扫描：box_expand 0.08→0.28 使 v6 small CER 0.2222→0.2038、拉丁 WER 0.3457→0.2707，节点数不变；0.32/0.36 收益趋平。默认值更新为 0.28（检测器配置与 CLI），C++ 测试无回归；CLI 暴露 `--det-thresh/--det-box-thresh/--det-box-expand` | C++ 75 项通过；合成基准召回未变；参数基于单一未核实参考，需独立样本复核 |
| 51 | 本次 | 校准 profile 与 RSI 调优后输出的一致性复核：同一参数在新输出上复核 24/271（查准 0.917/查全 0.168，High 96/Medium 151/Low 21/VeryLow 3）；在调优后数据上重拟合会使斜率触底 0.05（原始置信度区分度弱），故保留原参数并同步文档/notes | C++ 75 项通过；所有文档数字与实际 CLI 输出一致 |
| 52 | 第二阶段 P0 | 仓库审计（`STAGE2_AUDIT.md`：真实调用路径/现状清单/阻塞项）；禁止管线静默回退传统检测器（未提供神经网络检测器即抛异常，`allow_classical_detector` 显式开启）；新增 GPU Backend Manager（`gpu_backend.{hpp,cpp}`：EP 探测/追加/回退/记录，`OnnxSession` 支持 provider 与 `allow_cpu_fallback`）；ODM 1.1.0 新增 `engine_info` 记录真实 detector/recognizer/provider；CLI `backends`/`--provider`/`--no-cpu-fallback`；C ABI `ocrpro_engine_create_onnx_ex` | C++ 77 项通过（含 2 项新增）；本机实测 CPU 可用、CUDA/TensorRT/OpenVINO/DML/XNNPACK/NNAPI 全部 unavailable（无 GPU 硬件，如实记录）；CLI 回退与严格模式行为实测 |
| 53 | 第二阶段 P1 | 语言路由 `engine/language/language_router`（脚本统计、zh/en/mixed/number 判定、提示不得推翻文本、分歧降权 0.6）；管线 `ModelBinding::language_models` + `enable_language_routing`（仅在文本支持时调用专用模型，分歧降置信度并保留原图区域）；CLI `--rec-zh/--rec-en/--rec-mixed` 与新命令 `rec-lines`（整行识别，排除检测粒度干扰）；`tools/evaluate_language.py`（字符脚本过滤分语言 CER/WER）+ `tools/build_language_eval.py` + `tools/evaluate_language_sets.py` | C++ 79 项、Python 50 项通过；真实 8 页（user_provided）分语言：v6 small zh 0.2186/en 0.1517/WER 0.2707 最佳；合成手写风格集（verified_synthetic）zh 0.164–0.249、en 0.025–0.045、mixed 0.217–0.281、印刷对照≈0；检测粒度可使同一集 CER 从 0.003 虚高到 0.613 |
| 54 | 第二阶段 P2 | 训练工程落地：`training/`（datasets/annotation/models/train/evaluate/export/quantization/configs/experiments/tests）；按书写者隔离的数据集（3000 印刷 + 3000 手写风格 + 留出书写者验证，manifest 记录哈希与分组）；自研 CTC-CRNN（2.42M 参数）；预训练→微调→冻结对照三组实验；导出 ONNX 并通过 Python/ORT/C++ 一致性验证；动态 INT8 量化对比；模型注册表新增 `experimental` 条目（local_only） | 训练：印刷域预训练 val_print CER 0.0000（手写域 0.9483/0.9338）；全模型微调 val_hand_seen 0.0663、val_hand_unseen 0.4177、val_print 0.3072；冻结 backbone 0.1382/0.5323/0.3957；导出 Python↔ORT 最大差 1.3e-05、C++ 引擎输出一致；INT8 更慢（14–17 ms/行 vs 4.5–5.8）不采用；Python 51 项、training 9 项通过 |
| 55 | 第二阶段 P3（部分） | 性能工程：识别批量推理（`IRecognitionEngine::recognize_batch` + `OnnxRecognitionEngine` 批量实现 + 管线两阶段改造，`--batch-size`）；模型预热（`OnnxSessionConfig::warmup`）；`WINDOWS_GPU_BACKENDS.md` 与 `scripts/run_windows_benchmark.ps1`（采集硬件/驱动/CUDA/耗时/内存） | C++ 80 项通过；真实 8 页实测 batch=1 10.68 s/563 MB/CER 0.2038，batch=8 11.91 s/895 MB/CER 0.2018 → CPU 上批量不划算，默认关闭；预热不改变结果；**GPU 仍无硬件实测** |
| 56 | 第二阶段 P4 | 神经版面：下载 PP-DocLayoutV3 ONNX（Apache-2.0，130.5 MB，SHA-256 核对）；`OnnxLayoutDetector`（800x800、0..1 归一化、im_shape/scale_factor 多输入）+ `OnnxSession::run_multi`；`apply_neural_layout` 把区域映射为 ODM 块（heading/paragraph/formula/table/image/annotation）并保持阅读顺序；管线 `--layout` 接入；修复多输入模型预热（改为显式 warmup_shape，检测器 640x640、识别器 48x320） | C++ 83 项通过（含 3 项新增，真实模型 env-gated 通过）；真实 8 页：51 块（49 段落 + 2 标题）、271 节点全部归属、CER 不变 0.2038、16.93 s、峰值 RSS 1.45 GB；版面分类准确率无真值未测 |
| 57 | 第二阶段 P5（部分） | Android：JNI `engineCreateOnnxEx`（provider + allowCpuFallback）、`RecognitionService` 模型分级（Lite/Standard）与 provider 偏好（默认 cpu，可选 nnapi/xnnpack）、模型页显示分级并新增 v6 small；量化评估：v6 tiny rec 动态 INT8（1.24 MB）精度完全破坏（zh/en/mixed/印刷 CER≈1.0），且 C++ 侧 ORT 1.18.1 缺 ConvInteger 无法加载 → 明确不可用 | C++ 83 项、Python 52 项通过；量化结论写入 ANDROID_BENCHMARK.md；**真机测试仍缺** |
| 58 | 第二阶段 P6 | 编辑器完善：ODM 核心新增 `redo_last_action()`（运行时重做栈，新编辑清空）与 `confirm_all_review_nodes()`；C ABI/JNI/.NET 全部暴露；Android 编辑器新增撤销/重做/全部确认/30 秒自动保存与脏标记；Windows 新增重做、全部确认按钮与 30 秒自动保存计时器 | C++ 84 项、Python 52 项、.NET 10 组通过；双端 UI 由 CI 构建验证 |
| 59 | 第二阶段 P7 | 自主优化闭环：`tools/error_analysis.py`（替换/插入/删除统计、高频混淆对、碎片率）+ 2 项单测；`scripts/run_regression.sh`（C++ 测试 → 真实 8 页识别 → 指标 → 错误分类 → 与基线比较并写 `SOFTWARE_REGRESSION_LOG.md`）；`scripts/rollback.sh`（显式目标才回滚，工作区脏时拒绝）；`.github/workflows/training-ci.yml`（训练单测、字体校验、冒烟训练、ONNX 元数据检查）；数据集构建支持 `--scale` | C++ 84、Python 54、.NET 10 组通过；真实样本错误分析：整体替换 504/插入 488/删除 369，英文插入偏多（388），碎片率 1.46 节点/参考行；回归基线 CER 0.2038 |
| 60 | 第二阶段 P8 | 发布准备：`LICENSES.md` 许可证清单、`docs/DEPLOYMENT.md` 部署说明、Android release 签名配置（无 keystore 时未签名构建）、`scripts/package_windows.ps1` 打包脚本、模型注册表整理；`STAGE2_REPORT.md` 阶段总结与 `PROJECT_STATUS.md` 同步 | C++ 84 项、Python 54 项、.NET 10 组通过；Android/Windows 打包由 CI 构建验证，签名安装包与真机/桌面运行未执行 |
| 61 | 第三阶段任务 0 + P0 | 文档一致性修复（版本/测试数/ODM 1.1.0/神经检测与版面/两阶段管线/参数量 2,421,628/user_provided 与 verified 区分）；错误不得伪装为空结果（调用级 `DetectResult`、检测/识别失败抛错、部分失败计数）；DirectML.dll 版本门禁（<1.13 拒绝，未加载时主动加载）与 WinML 枚举；多页并发 `process_pages` + `--page-threads`；外部 Windows GPU 实测报告与数据入仓（脱敏） | C++ 87 项通过；真实 8 页 CPU 多页并发 1/2/4 线程 10.54/11.81/8.96 s、峰值 RSS 583/972/1755 MB，文本逐节点一致（默认 1；CPU 上 ORT 已多线程，并发收益有限且内存近似线性增长）；GPU 实测来自外部 Windows 机器，未虚报通过 |
| 62 | 第三阶段任务 5（脚本） | 重写 `scripts/run_windows_benchmark.ps1`：硬件/驱动/ORT/DirectML/nvcuda 版本与哈希、模型与图片 SHA-256、backends 探测、逐 run 的 engine_info/fallback_reason/strict/耗时/峰值工作集与私有字节/CPU 时间/显存与利用率峰值/stderr 尾部；`-Strict`（`--no-cpu-fallback`）、`-PageThreads`；`WINDOWS_GPU_BACKENDS.md` 更新用法与字段说明；新增 4 项静态测试 | Python 58 项通过；脚本经 PowerShell 7.4.6 语法解析并用模拟 CLI 在 Linux 实跑生成完整 JSON（Windows 专属 cmdlet 未实机验证，已如实记录）；GPU 性能数据仍来自外部实测 |
| 63 | 第三阶段任务 5（OOM 处理） | `core/errors.hpp` OOM 错误分类（匹配 out of memory/bad_alloc/allocation 等）；`OnnxTextDetector::detect_checked` 遇 OOM 时检测输入长边上限减半重试一次（不低于 1024），其余错误原样上抛；识别批次失败回退逐条重试的既有逻辑在文档明确；`WINDOWS_GPU_BACKENDS.md` 更新 | C++ 88 项通过；真实第 1 页 v6 small 回归 39 节点、文本与改动前完全一致；仍缺显存/内存预算监控与异步流水线（如实记录） |
| 64 | 第三阶段任务 4（模型门禁） | `tools/model_gate.py`：状态六分（artifact/runtime/benchmark/deployment_ready/production/experimental）+ 7 项 deployment 条件 + 本地文件 SHA-256 复核 + 证据模板/读取；为 8 个通用/版面/自研模型登记真实 runtime 证据（公式模型注明仅 Python 工具链）；输出 `ml/models/model_gate_report.json` 与 `MODEL_GATE_REPORT.md`；新增 10 项单测（含 user_provided/合成参考绝不计数断言） | Python 68 项通过；门禁结果：artifact_verified 9、runtime_verified 8、benchmark_verified 0、deployment_ready 0、production 0、experimental 2；无 verified_human 基准故不进入 deployment_ready |
| 65 | 第三阶段任务 7（前置） | `OnnxSession::run_typed` 支持 float32/int64/bool 输入（typed tensor + make_* helpers），解决公式 decoder 的 int64 token/bool mask 输入；env-gated 测试用真实 encoder/decoder：encoder 32×32 输入得到 context，decoder 一步输出 [1,1,8000]，数据尺寸不匹配报错 | C++ 89 项通过（含真实公式模型测试，ORT 1.18.1 CPU）；尚未实现 C++ 公式识别器本体 |
| 66 | 第三阶段任务 7（C++ 公式识别器） | `engine/formula/formula_recognizer.{hpp,cpp}`：`IFormulaRecognizer`/`OnnxFormulaRecognizer`（resizer 自适应宽度循环、encoder、贪心 decoder、tokenizer 解码、LaTeX 后处理）；移植 Pillow 8bpc Bilinear/Lanczos 重采样与 rapid_latex_ocr 预处理；`apply_formula_recognizer` 回填 ODM Formula 块（失败标 unrecognized、不编造）；ARCHITECTURE 模块表更新 | C++ 93 项通过；env-gated 真实模型对 `testdata/original/formula/formula_notes_01.png` 输出与 Python rapid_latex_ocr 逐字符一致（4 行 array，confidence 0.978）；空白图明确失败 |
| 67 | 第三阶段任务 7（CLI + C ABI） | CLI 新命令 `formula <in.json> <out.json> --model-dir`（按页面原图裁剪 Formula 块并回填，失败标 unrecognized）；C ABI 新增 `ocrpro_formula_recognizer_create/destroy`、`ocrpro_formula_recognize_rgb`、`ocrpro_document_apply_formulas`；ARCHITECTURE/TODO 更新 | C++ 95 项通过；CLI 端到端 `candidates=1 recognized=1` 输出与 Python 一致；C ABI 测试覆盖参数校验与真实模型识别/回填；JNI/PInvoke/UI 绑定待接 |
| 68 | 第三阶段任务 7（平台绑定） | Android：JNI 公式接口 + Kotlin `FormulaService`（识别单块、ODM 回填）；Windows：P/Invoke + `FormulaRecognizerService` + `OcrDocumentService.ApplyFormulas` + 2 组 .NET 测试；TODO/KNOWN_ISSUES 更新 | .NET 12 组测试通过（含 env-gated 真实模型回填：candidates=1 recognized=1、formula_latex 含 \begin{array}）；C++ 95 项、Python 68 项不变；Android 由 CI 构建验证，UI 按钮未接 |
| 69 | 第三阶段任务 1（标注工具） | `tools/annotation_kit.py`：从 ODM 预标注（框/版面/公式，全部 pseudo_label、verified=false）→ 逐项 verify → finalize（全部核实 + verified_by 才升 verified_human）→ validate → manifest（SHA-256/版本/状态）；新增 `testdata/{verified_human,pseudo_labels,detection_annotations,layout_annotations,formula_annotations}`（gitignored）+ `docs/LOCAL_ANNOTATION.md`；5 项单测 | Python 73 项通过；工具就绪但真实人工核实标注仍为阻塞项，未产生任何 verified_human 准确率 |
| 70 | 第三阶段任务 7（真实公式一致性） | 修复灰度四舍五入与 float→uint8 截断（对齐 PIL）；`tools/formula_ocr.py` 补偿 rapid_latex_ocr 内部 RGB→BGR 通道交换；真实样本 6 页 13 个公式块：C++ 13/13 输出、与修正后的 Python 参考 13/13 逐字符一致（不打印/不提交 LaTeX 文本） | C++ 95 项、Python 73 项通过；仅一致性验证，无 verified_human 真值，不声称公式准确率 |
| 71 | 第三阶段任务 3（域平衡混合） | 训练器支持 `mixed_train_splits`（ConcatDataset + 等期望份额 WeightedRandomSampler，epoch 长度不变）与 `--mix-splits`；新增配置 `finetune_handwriting_balanced.json`；真实跑 30 epoch（1513 s）实验 6：val_hand_seen 0.0799 / val_hand_unseen 0.4188 / val_print 0.0005（对照单域微调 0.0663 / 0.4177 / 0.3072）；更新实验日志与训练文档 | training 10 项单测通过；印刷域遗忘基本消除（0.3072→0.0005）、seen 略升、跨书写者无改善；仍仅合成数据，状态 experimental |
| 72 | 第三阶段任务 9（PDF 导出） | 文本 PDF 导出支持 Image 块：按 `original_image`/`page_images` 裁剪 bbox 后作为 XObject 嵌入页面内容流（ET/Do/BT 交错 + 资源字典多 XObject），支持 `embed_images=false` 回退占位；`PdfExportOptions::image_root` 与 CLI `--image-root`；OTF(CFF) 字体实测安全回退 STSong 并保留 ToUnicode；新增测试 | C++ 96 项通过；OTF 回退导出 1638 B、STSong+ToUnicode 存在（CFF 子集嵌入未实现）；真机/桌面运行验收仍阻塞 |
| 73 | 第三阶段文档一致性（任务 0/11） | 全量同步 README（状态/能力表/测试数）、PROJECT_STATUS（重写第 3-6 节：实测数据、阻塞项、下一步、第三阶段任务 0-11 进度表）、USER_GUIDE（C++ 公式命令、多页并发/GPU、PDF 图片块与 OTF 回退） | 纯文档同步（无代码改动）；数字与当前代码/实测一致（C++ 96、Python 73、.NET 12、训练 10；verified_human 仍未认证） |
| 74 | 第三阶段任务 5（诊断工具） | ONNX 会话新增 `log_severity_level`/`profile_prefix`（EnableProfiling + 析构 SessionEndProfiling）；检测/识别配置透传；CLI `recognize --ort-log-level N --ort-profile <prefix>`；`WINDOWS_GPU_BACKENDS.md` 诊断章节 | C++ 97 项通过（env-gated profiling 文件生成测试通过）；仅提供诊断能力，CUDA 性能异常根因仍待在真实 Windows GPU 机器上采集分析 |
| 75 | 第三阶段阶段报告 | 汇总迭代 61-75：`STAGE3_REPORT.md`（完成项、测试计数、实测数据、结束条件 12 条对照、阻塞项与所需条件、复现命令）；README 添加链接 | 文档类；测试状态为 C++ 97 / Python 73 / 训练 10 / .NET 12 全通过；明确 1/2/3/6 条阻塞与 5/7/8 缺口，不虚报发布就绪 |
| 76 | 第四阶段 P1（基线与审计） | 仓库/环境审计：新增 `LINUX_ENVIRONMENT_REPORT.md`（Ubuntu 24.04.5/5 vCPU/8.2GiB/无 GPU/工具版本/CI 状态）、`LINUX_TEST_REPORT.md`（本轮实跑 C++ 97、Python 73、训练 10、.NET 12 组全通过；记录未执行项）、`STAGE4_PLAN.md`（实施清单与阻塞项）；`LICENSE` 替换为 gnu.org 官方 AGPL-3.0 原文（661 行，diff 一致）；发现并修复 Windows CI 自迭代 66 起的编译失败（`fbb2793` `M_PI` 未定义；`4b1df82` `EnableProfiling` 需宽字符——由 Actions 日志定位） | 4 套本地测试全部通过；Core CI #53 成功、Windows CI #51 成功、Android CI #51/#52 成功（#53 构建中）；无 GPU/真机项如实未执行 |
| 77 | 第四阶段 P2（许可与数据集接入） | 新增 `datasets/registry/{datasets,licenses}.yaml` + `tools/dataset_manager.py`（门禁/断点续传/SHA-256/安全解压/状态）、`tools/datasets/{gnt,dgrl,schema,splits}.py`、`DATASET_AUDIT.md`、`DATA_LICENSES.md`、`NOTICE`；核查官方源：CASIA-HWDB 学术直链可达（2020 起免申请表，仅学术非商业、权重发布未授权），SCUT-EPT/IAM/onDo/DCOH-120K 均需人工申请/注册（拒绝自动下载）；后台开始下载 CASIA-HWDB2.0–2.2 + 1.1（约 4.63 GB） | Python 87 项通过（+14）；GNT/DGRL 解析器经合成 fixture 单测；真实数据校验待下载解包后进行；未伪造任何申请授权或 GPU 结果 |
| 78 | 第四阶段 P4（候选模型与训练体系） | 新增 `training/models/svtr.py`（SVTR 风格，999,052 参数，T=240）与 `transformer_ctc.py`（CNN+Transformer，1,364,764 参数，T=80）；工厂 `build_model`；训练器支持 `arch` 与 `resume_checkpoint`（恢复 optimizer/scheduler/epoch/best/patience，架构一致性校验）；评估器按 checkpoint arch 自动构建；`TRAINING_EXPERIMENTS.md` | 训练测试 12 项通过（架构前向形状/参数量、断点续训、架构不匹配报错、合成数据 2-epoch 续训实测）；CASIA 下载进行中 |
| 79 | 第四阶段 P2/P3（真实数据转换与统一训练链路） | 修 DGRL 真实格式（`DGR` 头、ASCII 标签 `\x00`）；`convert_casia.py` 转换 HWDB2.0 Test：415 页/4137 行→3865 行、99,763 字、1172 类、173MB（17.4s，garbage 272 行计数排除）；`make_splits.py` 书写者隔离划分；`classroom_dataset.py` 版本化词表+统一清单 Dataset（未知字符报错不静默）；训练/评估接入 unified 模式；`char_inventory.py` 生成 1441 类 `classroom_notes@1.0` 词表与 `CHARACTER_INVENTORY.md` | Python 93 项、训练 13 项通过；真实 Test 集转换实测完成，Train 下载进行中（~319MB/727MB） |
| 80 | 第四阶段 P4/P5/P7（评估与导出适配） | `export_onnx.py`/`verify_export.py`/`evaluate_onnx.py` 泛化到 arch/动态类别/统一词表（SVTR 与 Transformer-CTC 冒烟导出 4.2MB/5.5MB 并在 ORT 输出 [1,240,30]/[1,80,30]）；新增 `formula_eval.py`、`datasets/online_stroke.py`、`ort_profile_summary.py`、`MODEL_EVALUATION.md`；CLI `recognize --threads` 与识别器诊断透传；训练中 `classroom_dataset` 接入训练器/评估器 | Python 100 项、训练 13 项通过；合成架构对照 10 epoch 与真实数据下载在后台进行 |
| 81 | 第四阶段 P4（合成架构对照 + 真实数据 prep） | 新增 `svtr_lite`（979,692 参数，T=120）；完成 4 架构 10 epoch 从零合成对照：crnn 0.9972 / transformer_ctc 0.7913 / svtr 0.2595 / svtr_lite 0.1660（耗时 452/523/840/316 s）；转换真实 HWDB2.0（train 15,296 行+test 3,865 行）与 HWDB2.1（train 13,550+test 3,432 行）；词表 v1.0 更新为 1,482 类；生成 HWDB2.0 书写者隔离划分（13,747/1,549/3,865，无泄漏） | 训练 13 项、Python 100 项通过；2.2 下载中；合成结论明确仅用于架构/链路验证，不代表真实手写准确率 |
