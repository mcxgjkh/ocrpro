# Changelog

遵循 [Keep a Changelog](https://keepachangelog.com/) 风格；本项目当前处于 0.1.x 预发布阶段。

## [0.8.0-dev] - 2026-12-26

### Fixed (迭代 122 · Windows 真机反馈修复)

- **自定义窗口与品牌字标**：`Window.ExtendsContentIntoTitleBar` + `SetTitleBar(TopBar)` 接管标题栏，去掉系统默认标题栏与重复的第二个「OCR Pro」；标题栏按钮透明化并随主题着色。品牌字体 `SourceSerif4-Semibold.ttf` 现在真正随发布包输出（`CopyToOutputDirectory` + CI 校验），字族名修正为 `Source Serif 4 Semibold`。
- **窗口缩小闪烁**：移除在 `SizeChanged` 中反复 `AppWindow.Resize` 的循环，改用 `SetWindowSubclass` 拦截 `WM_GETMINMAXINFO`（按当前 DPI 换算 900×580 DIP）由系统限制最小尺寸，无 resize 循环也不闪烁；初始窗口 1240×800 居中。
- **设置 / 模型中心改为桌面双栏**：设置左侧分类栏（外观 / 识别与保存 / 数据与诊断 / 关于）+ 右侧宽行控件，无手机式返回箭头与窄居中卡片；模型中心改为宽行单选列表 + 底部「设为当前识别模型」。
- **ⓘ 详情改为零延迟**：新增 `Controls/InfoTip` 自绘气泡，鼠标移入立即显示、移出立即消失，点击切换，点其他区域自动收起；替换主窗口全部系统 ToolTip 说明图标。
- **PDF 导入失败**（`Operation is not valid due to the current state of the object`）：原因是非打包应用无包标识，`ApplicationData.Current` 抛异常；改用 `%LOCALAPPDATA%\OCRProData\Cache\pdf_pages`，并按 2× 分辨率渲染页面供识别。
- **历史文档**：导入按源文件名命名并自动去重（`名称 (2)`），不再全部覆盖为同一个「OCR Pro」；保存/导入后刷新左侧文档列表并选中当前文档。
- **新建按钮**：左侧「文档」标题旁新增「＋ 新建」、更多菜单新增「新建文档」、`Ctrl+N`；新建会保存历史并回到空白导入工作区。
- **文字选区 ↔ 文本联动**：原图绘制全部当前页识别框（低置信度暖橙、选中松绿），点击任意选区或图片区域会定位并滚动到右侧对应文本；点击右侧文本会高亮原图选区并滚动预览到该区域。
- **模型说明**：模型中心标注各模型适用范围与官方 test CER（中文/英文手写为仅手写实验模型）；修正判定逻辑无变化。

验证：Windows CI [#51971972003](https://github.com/mcxgjkh/ocrpro/actions/runs/51971972003) 成功；新 `ocrpro-windows-x64.zip` 已核对包含 `Assets/Fonts/SourceSerif4-Semibold.ttf`、`ocrpro.dll`、`onnxruntime.dll`。

## [0.8.0-dev] - 2026-12-24

### Changed (迭代 117–118 · Fieldnote UI/UX 全面重构)

- 采用用户提供的 Fieldnote 设计包（`docs/design/`：mobile.html / desktop.html / design-tokens.json / DESIGN_NOTES.md）替换 Graphite Editorial。
- **Android**：新 Fieldnote 浅/深色 token（纸面中性色 + 松绿主色 + 暖橙辅助 + 黄色仅低置信度）、字号/行高/间距/圆角（卡片 18、按钮 13、对话框 22、面板 26、胶囊 999、最小触控 44dp）；主题与通用组件（主/次按钮、卡片、标签、分段、底部导航选中胶囊）重绘。
  - 首页按原型重排：品牌标识 + 「你的纸质工作区」大标题 + 单一主行动 Hero「导入文档」+ 两个次级小卡 + 最近文档空状态 + 本地隐私提示；来源面板改名「导入来源」。
  - 模型页改为「模型中心」：当前使用模型卡片 + 许可说明弹窗 + 分组（印刷文字（通用）/ 手写识别模型）+ 底部许可提示；保留离线安装/在线下载/本机导入/切换。
  - 设置页分组调整为 外观 / 识别与保存 / 存储 / 隐私与本地 / 支持与关于，页脚版本与许可；诊断日志与关于标签行横向滚动。
  - 版本 `0.8.0`（versionCode 8，固定个人签名不变）。
- **Windows**：`App.xaml` 全面替换 Fieldnote 主题资源；顶栏 64px + 品牌标识、左栏 252px 文档库、中栏 Hero 欢迎页与新预留预览、右栏 380px 检查器；导出支持 Ctrl+E；预览框/缩略图颜色按 token（松绿选中 / 暖橙提示）；模型中心/设置/总览沿用并适配；版本 `0.8.0`。
- **文档**：`docs/design/FIELDNOTE_IMPLEMENTATION.md` 落地说明；JVM 渲染截图更新（`docs/screenshots/stage7/`）；README/版本同步。

### Changed (迭代 121 · 说明文案统一收进 ⓘ 详情按钮)

- **Android**：新增通用 `Stage6InfoButton`（ⓘ 点击展开气泡，点其他区域/再点收起）。首页、模型中心、手写分组、模型卡片、设置开关行、编辑器提示的说明文字全部移入对应 ⓘ；页面只保留标题、状态与操作。模型中心/设置/首页进一步去除色块、副标题堆叠与重复文案。
- **Windows**：主窗口新增 `Stage6InfoButtonStyle`，14 处解释文字迁移到控件旁 ⓘ 的悬浮 ToolTip（移开自动消失）：识别文本区提示、欢迎页格式说明、设置各开关/数据行说明、模型中心说明与三模型描述、个人研究许可提示。
- 修复 Windows XAML 编译器崩溃：移除触发崩溃的占位属性组合（面板 ColumnSpan/Tag/空 OnContent 等改为代码设置与后续兄弟顺序保证层级），并用带 hover/pressed/focus 状态的 Border 按钮模板 + 松绿系统强调色覆盖替换原样式。
- 验证：Windows CI #51964912659、Android CI #51965698181 成功；Android 本地单测 14 项通过。

## [0.7.0-dev] - 2026-12-21

### Added (第七阶段 · 迭代 102–103)

- **自研手写模型上架 Android 模型页**（用户明确要求，个人研究用途）：模型页新增「手写识别（自研，仅识别）」分组，列出 `stage4-hwdb2all-svtrlite@0.2.1`（中文手写，HWDB2.x test CER 0.2928）与 `stage5-iam-en-svtrlite@0.1.0`（英文手写，IAM 锁定 test CER 0.374）。
  - 权重经 GitHub Release `personal-models-stage7` 提供（4 个文件：中/英各 `rec.onnx` + `rec.onnx.data`），注册表逐文件登记 URL/大小/SHA-256；权重不入库、不随 APK 打包。
  - `ModelInstaller`：新增自研模型选项与 `importLocal`（SAF 多选本机文件，按文件名匹配 + SHA-256 校验后落盘）。
  - `RecognitionService` + `ModelSelection`：自研模型为仅识别模型，复用已安装通用模型的检测器；支持「设为当前识别模型」（`AppPreferences.recognitionModelId`），无通用检测模型时明确判为不可用。
  - `ModelsScreen`：分组卡片、当前使用标签、下载/重新下载、本机导入按钮、无检测模型提示；移除旧的「因许可不提供下载」说明卡。
  - `Stage7ModelTest`（5 项）：选择规则、无检测器不可用、回退最轻通用模型、选项暴露、注册表可下载性。
- **文档统一（P0）**：`docs/stages/STAGE7_PLAN.md`、`docs/stages/STAGE7_REPORT.md`；README/PROJECT_STATUS/KNOWN_ISSUES/USER_GUIDE/MODEL_LICENSE_AUDIT/AI_ITERATION_LOG 同步，修正第六阶段已修复问题（M4/M6）的过期记录。
- **测试与发布工程（不需真机部分）**：
  - Robolectric 4.14.1 + Compose UI Test 集成测试 `ModelsScreenRenderTest`（模型页渲染自研分组/卡片，2 项）+ `Stage7DiagnosticsTest`（2 项）；JVM 渲染截图 `docs/screenshots/stage7/*.png`。
  - 版本统一 0.7.0（Android versionCode 7 / Windows 0.7.0）；双端本地崩溃日志（Android `CrashLog` + 设置→关于→诊断日志；Windows `%LOCALAPPDATA%\OCRPro\logs\crash.log`）。
  - Windows CI 增加 `ocrpro-windows-x64` zip 产物；Android CI 增加 secrets 驱动的签名发布步骤（`ocrpro-release-signed`，未配置时跳过）；`LICENSES.md` 补充测试依赖与自研权重说明；修正设置页模型许可/诊断日志/版本文案。
  - 新增 `docs/stages/STAGE7_DEVICE_GUIDE.md`（Android A1–A11 / Windows W1–W3 逐步操作与回传格式）。
- **诚实阻塞**：真机截图/安装卸载/耗电温度/Windows 桌面交互/真实笔记人工核实/正式签名 APK——本环境无设备/桌面/标注/keystore 条件，未伪造结果。

---

### Fixed (迭代 105 · 自研模型国内无法下载)

- **离线安装**：Android CI 构建前把自研中/英手写模型权重下载进 `app/src/main/assets/bundled/<modelId>/`（gitignore，不入库），APK 内置权重；模型页对自研模型显示「离线安装（APK 内置）」，安装时同样逐文件 SHA-256 校验，完全不依赖网络。`BundledModelInstallTest` 1 项（Robolectric，无内置资源时自动跳过）。
- **下载健壮性**：`ModelInstaller` 改为手动跟随 3xx 重定向（最多 6 跳）、加 User-Agent/Accept 头、读取超时 60s，HTTP 403/404 给出「可改用离线安装或本机导入」提示；进度回调按百分比去重，避免高频重组。
- 原因：PP-OCR 走 ModelScope 国内 CDN 可直连；自研权重此前仅托管在 GitHub Release（302 到 GitHub 资产 CDN），国内网络首字节迟迟不到，界面停在 0%。

### Changed (迭代 106 · 固定 Android 签名)

- 新增个人研究用签名密钥库 `apps/android/keystore/ocrpro-personal.jks`（别名 `ocrpro`，PKCS12，有效期至 2056，证书 SHA-256 `9e:e2:7d:4f:…:7d:97`）；`build.gradle.kts` 的 debug/release 默认都用该密钥签名（`OCRPRO_KEYSTORE*` 环境变量仍可覆盖为私有发布密钥）。CI 的 `ocrpro-apk` 中 debug 与 release APK 签名一致，可互相覆盖安装，升级不必卸载。
- 仅旧版不同签名的安装需最后卸载一次；此前 CI 每次用临时 debug keystore 导致每次都要卸载的问题解决。
- 该密钥仅用于个人研究构建，不用于公开应用商店发布。

### Added (迭代 107 · Windows 内置手写模型 + README 更新)

- Windows CI 在构建前下载 PP-OCRv6 tiny 通用模型（ModelScope）与自研中/英手写权重（GitHub Release `personal-models-stage7`）到 `Assets/BundledModels/`（gitignore，仅随构建 zip 分发），打包时一并写入 `ocrpro-windows-x64.zip`。
- Windows `MainViewModel`：模型查找支持 `%LOCALAPPDATA%\OCRProData\Models` 与包内 `Assets/BundledModels` 两个根目录；自研手写模式复用通用检测器 + 自定义 `rec.onnx`/`.onnx.data`；工具栏新增「模型」按钮（通用 / 中文手写 / 英文手写循环切换），缺模型给出明确提示。
- README 重写状态、获取安装包、模型来源、签名、许可证与文档索引。

### Changed (迭代 108 · 文档整理 + Windows 包内置 onnxruntime.dll)

- **文档归档**：根目录只保留 `README.md`、`AGENTS.md`、`CHANGELOG.md`、`LICENSES.md`（以及 `LICENSE`、`NOTICE`）；原 60+ 份根目录文档迁入 `docs/`：`stages/`（阶段计划/报告/审计/Linux 报告/STAGE7_DEVICE_GUIDE）、`status/`（PROJECT_STATUS、KNOWN_ISSUES、TODO、HANDOFF、AI_ITERATION_LOG、TEST_REPORT、SOFTWARE_REGRESSION_LOG）、`models/`（模型卡/溯源/评估/门禁/许可审计/训练实验，含 MODEL_PROVENANCE*.json、BASELINE_MODEL_MANIFEST.json）、`datasets/`（数据许可/审计/调查/字符表，含 DATASET_PROVENANCE.json、DATASET_LICENSE_REGISTRY.json）、`evaluation/`（识别/公式/版面/导出/错误分析）、`platforms/`（Android/Windows 验收、基准、GPU、规格）、`design/`（设计系统与 UI 规格）、`architecture/`（架构/训练/网络策略/模型注册表）。所有文档内相对链接与工具默认输出路径同步更新，内部链接 0 失效。
- **Windows CI 内置运行时**：`windows-ci.yml` 下载 ONNX Runtime 1.18.1 win-x64，将 `onnxruntime.dll` 一并放入 `ocrpro-windows-x64.zip` 根目录（与 `OCRPro.App.exe` 同级），解压即可运行，无需用户再单独放置 DLL。
- README 补充文档中心目录树；工具默认输出改为新位置（`tools/model_gate.py` → `docs/models/MODEL_GATE_REPORT.md`、`tools/char_inventory.py` → `docs/datasets/CHARACTER_INVENTORY.md`、`tools/error_analysis_stage5.py` → `docs/evaluation/ERROR_ANALYSIS_REPORT.md`、`tools/build_model_provenance.py` 默认输出到 `docs/models/`）。

### Fixed (迭代 109 · Windows 包改为自包含，免安装 Windows App Runtime)

- 用户实机反馈：解压运行 `OCRPro.App.exe` 弹出「requires the Windows App Runtime Version 1.5 (MSIX >= 5001.178.1908.0)」。
- 原因：此前包是框架依赖（framework-dependent），目标机必须预装 Windows App Runtime 1.5 与 .NET 运行时。
- 修复：Windows CI 增加 `dotnet publish -r win-x64 --self-contained true -p:WindowsAppSDKSelfContained=true`，打包改为取自包含发布目录，并校验 `Microsoft.WindowsAppRuntime*.dll` 与 `OCRPro.App.exe`、`onnxruntime.dll` 均在包内；解压即运行，无需安装任何运行时。

### Fixed (迭代 110 · Windows 导入 PDF 报找不到 ocrpro.dll；压缩包整理)

- **PDF 导入失败 `Unable to load DLL 'ocrpro' (0x8007007E)`**：打包步骤漏拷 C++ 原生引擎 `ocrpro.dll`。CI 现在把 `build/Release/*.dll`（`ocrpro.dll` 及 vcpkg 的 zlib 等运行时 DLL）复制进发布目录并校验 `ocrpro.dll` 存在。
- **压缩包整理**：zip 顶层改为单一文件夹 `OCRPro-Windows-x64/`（解压不再散落一地）；删除 `*.pdb`、`*.xml` 文档、除 `en-US`/`zh-CN`/`zh-TW` 外的语言资源目录、非 x64 的 `runtimes/` 子目录；新增 `README.txt` 快速上手与许可说明。

### Added (迭代 111 · Windows 桌面端对齐 Android 的功能与界面补强)

- **欢迎页/空状态**：无文档时居中显示品牌字标、主操作（导入图片/PDF、批量图片、打开文档）、当前模型与要点提示；打开/识别文档后自动隐藏。
- **文档列表**：由裸路径改为「友好名称 + 修改时间/大小」双行条目；左侧搜索升级为**全文件名 + 全文搜索**（本地读取 ODM JSON，不上传）。
- **页面缩略图条 + 页面总览**：中间预览上方显示页缩略图（当前页高亮、点击跳转，多页才显示）；工具栏「总览」打开 4 列缩略图网格对话框跳页。
- **模型中心对话框**：工具栏「模型」不再只是循环切换，而是列出通用 PP-OCRv6 tiny、自研中文手写 0.2.1、自研英文手写 0.1.0 的说明/指标/可用状态，可选择并持久化（`%LOCALAPPDATA%\OCRProData\settings.json`），附「打开模型目录」。
- **设置对话框**：浅/深主题（持久化）、当前模型、数据目录与清理缓存、本地崩溃日志查看/打开日志目录、关于与许可说明。
- **状态栏**：右侧常显当前识别模型。
- **识别线程修正**：识别引擎在后台线程只产出 JSON，ODM 加载/保存与集合更新回到 UI 线程执行，避免跨线程更新绑定集合。
- 文档同步：`STAGE7_DEVICE_GUIDE.md` W2 清单增加模型中心/设置/缩略图/总览测项；压缩包加入 `README.txt`。

### Added (迭代 112 · 本地验收采集脚本)

- `scripts/acceptance/windows_acceptance.ps1`：检查 DLL/模型哈希 → 用内置通用/中文手写/英文手写三种模型跑 OCR 自检（`OCRPro.App.exe --self-test`）→ 生成中英文测试图 → 可选启动 GUI 并截屏 → 收集崩溃日志与数据目录 → 打包 zip。
- `scripts/acceptance/android_acceptance.ps1`：通过 adb 安装/查版本、冷启动计时、uiautomator 尝试点击模型页/设置并截图、收集 crash logcat / 内存 / 电量 / 诊断日志（`run-as` 无权限自动跳过）→ 打包 zip。
- Windows 应用新增无界面 `--self-test <out.json> [--pdf file] [images...]` 自检入口（`SelfTest.cs`）；Windows zip 内附带 `windows_acceptance.ps1`。

### Fixed (迭代 113 · 修复验收脚本在 Windows PowerShell 5.1 下解析失败)

- 原因：两个 `.ps1` 以无 BOM UTF-8 保存，Windows PowerShell 5.1 按系统 ANSI（GBK）读取导致中文标点破坏字符串引号；报告段还有 `${($x)}` 非法变量语法与嵌套反引号。
- 修复：`windows_acceptance.ps1` 与 `android_acceptance.ps1` 全部改为 **UTF-8 with BOM**；报告生成段重写为纯拼接（无 `${()`、无嵌套反引号）；Windows zip 重新打包包含修正版脚本；CI 输出后同样保持 BOM。

### Fixed (迭代 114 · 根据首轮真机验收数据修复采集脚本)

- Windows 自检失败原因：PowerShell 数组里 `'"' + $selfOut + '"'` 的逗号优先级导致 `--self-test` 路径被拼成 `" path "`；改用带括号的显式参数数组 + `ProcessStartInfo` 传递；`SelfTest` 参数自动清洗引号/空白并在写入失败时回退到 exe 目录。
- Windows 截图文件名改为 ASCII（避免 zip 跨平台文件名乱码）。
- Android 脚本：底部导航改为按解析到的屏幕尺寸坐标点击（uiautomator 对底部 Tab 有时返回 0 边界）、进入手写区后多次下滑、设置页自动下滑查找诊断日志、选中模型后复核截图；新增 `app_files_tree.txt`。
- 验收记录：`ANDROID_DEVICE_ACCEPTANCE.md` §5（BRA-AL00 Android 12：冷启动 618 ms、PSS 133 MB、34°C、0 崩溃、两个自研模型已安装）、`WINDOWS_DEVICE_ACCEPTANCE.md` §5（依赖/模型哈希全通过、GUI 可启动、自检失败原因）。

### Fixed (迭代 115 · Android 诊断日志对话框显示不完整/无法滚动)

- 设置 → 关于 → 诊断日志：不再截断为最后 4000 字符，显示完整日志（文件上限 256 KB）；使用等宽字体 + `verticalScroll` + `horizontalScroll`（`softWrap=false`，长行可左右滑动），`SelectionContainer` 可选中，新增「复制日志」按钮。
- 其他「关于」对话框（开源/第三方/模型许可）文本增加最大高度与纵向滚动，长内容不再被裁切。

### Fixed (迭代 116 · Android「关于」标签行横向滚动)

- 设置 → 关于：`开源许可证 / 第三方依赖许可证 / 模型许可证 / 诊断日志` 标签所在行改为 `.fillMaxWidth().horizontalScroll(...)` 并在末尾留 8dp 间距，小屏/大字号下「诊断日志」按钮不再被裁切，可左右滑动全部标签。

## [0.6.0-dev] - 2026-12-20

### Added (第六阶段 · 迭代 94–101)

- **审计与规格**：`docs/stages/STAGE6_PLAN.md`、`docs/stages/STAGE6_UI_AUDIT.md`、`docs/stages/STAGE6_SCREEN_INVENTORY.md`、`docs/design/UI_SPEC_STAGE6.md`、`docs/platforms/ANDROID_INTERACTION_SPEC.md`、`docs/design/WINDOWS_UI_SPEC_STAGE6.md`、`docs/platforms/ANDROID_BUGFIX_REPORT.md`、`docs/platforms/ANDROID_DEVICE_ACCEPTANCE.md`、`docs/platforms/WINDOWS_DEVICE_ACCEPTANCE.md`、`docs/stages/STAGE6_REPORT.md`。
- **Android 设计系统**：Graphite Editorial 深/浅色板、`SmoothCornerShape`（超椭圆 n=4.2 连续曲率）、Source Serif 4 品牌字标（OFL，许可入 `LICENSES.md`）、字体缩放叠加、`Stage6Components.kt` 全套共享组件、`AppPreferences` 主题/字号持久化、Edge-to-edge + safeDrawing insets。
- **Android 页面全部重写（12 页）**：首页（主卡+2×2+最近项目+来源面板）、所有文档、搜索、导入确认（图片列表/PDF 信息页）、识别任务（逐页进度/取消/后台继续）、编辑器（顶栏/保存三态/LazyRow 缩略图/总览网格/文本·原图/缩放与框命中/底栏/30s 自动保存）、导出 SAF 面板+成功页（打开/分享）、模型中心（分类+真实字节进度+校验失败）、设置五组（外观/识别/文件/隐私/关于弹窗）。
- **三项真机反馈修复**：多页 LazyRow+稳定 pageId（`Stage6Logic.pageIdentityKey`）；统一导航栈+分层 BackHandler（规划 §9 优先级、编辑自动保存）；SAF `CreateDocument`+`ContentResolver` 导出（content:// 打开/分享，取消保留输入，失败重试）。
- **数据层增强**：`RecognitionService` 逐页识别+ODM 合并+失败页计数；`RecognitionWorker` 进度四字段；`ModelInstaller` 字节进度回调；`DocumentStore` 占用统计/删除。
- **Windows 三栏桌面编辑器**：顶栏（品牌/操作/导出 Flyout/主题）、左导航+标题搜索、中可缩放预览+检测框+翻页条、右当前页文本编辑+黄色待复核+底部操作；可拖分隔条（200–420 / 280–680）；响应式三档（≥1024/680–1023/<680）；浅/深 ThemeDictionaries；快捷键 Ctrl+O/S/Z/Y/F/Esc/PageUp/PageDown；`MainViewModel` 分页/搜索/`ExportPdfFidelity`。
- **测试/CI**：Android `Stage6LogicTest`（4 项）+ `testDebugUnitTest` 入 android-ci；Android CI #59 success、Windows CI #56 success；四套回归全过。

---

## [0.5.0-dev] - 2026-12-20

### Added (第五阶段 · 迭代 88–93)

- **基线冻结与审计**：`docs/stages/STAGE4_AUDIT_REPORT.md` / `docs/models/BASELINE_MODEL_MANIFEST.json` / `docs/stages/STAGE5_BASELINE.md`；5 处文档不一致修复；HWDB test 降级为开发参考集并建立锁定测试集策略。
- **IAM 英文数据**：Teklia/IAM-line 经 hf-mirror 渠道（10,373 行，官方划分保留；底层非商业许可逐项登记）；`tools/convert_iam.py`；字符表 100% 覆盖。
- **英文专用模型** `stage5-iam-en-svtrlite@0.1.0`：IAM val 0.3190 / **锁定 test CER 0.374**（较 v0.2.1 基线 0.9802 −62%）；`benchmark_verified`；ONNX（PyTorch↔ORT 1e-05）+ C++ 引擎加载。
- **统一混合模型失败记录**：zh+en 等份额混合 1-2 epoch 内崩塌中文（0.2878→1.37–1.54）；collate 灰色填充 bug 修复（白色 + 回归测试）后仍失败——域差距根因确认，切换语言路由方案。
- **错误分析体系**：`tools/error_analysis_stage5.py` + `docs/evaluation/ERROR_ANALYSIS_REPORT.md`（混淆/最差字符/分类别/书写者/行长/最难样本）。
- **许可与发布**：`docs/models/MODEL_LICENSE_AUDIT.md`、`docs/models/MODEL_RELEASE_GATE.md`（deployment_ready 与 weights_cleared 分立）；`docs/datasets/DATASET_SURVEY_STAGE5.md`、`docs/datasets/DATASET_LICENSE_REGISTRY.json`、`docs/datasets/DATASET_PROVENANCE.json`。
- **私有数据接口**：`private_data/`（gitignored）+ `tools/check_private_data.py` 守卫 + 单测。
- **评测框架**：公式/版面/导出回归报告（导出实跑 ok、黄色零泄漏）；`docs/stages/LINUX_STAGE5_TEST_REPORT.md`（稳定性矩阵 + 性能基准）。
- 训练器：`mixed_unified_manifests`、`resolve_manifest`、`--predictions-out`。
- 测试：Python 107（+6）、训练 17（+1）；12 个注册模型中 2 个 `benchmark_verified`。

---

## [0.4.0-dev] - 2026-12-20

### Added (第四阶段 · 迭代 86–87)

- **数据增强（§4.3）**：`training/datasets/augment.py`（seeded、结构保持：轻旋转/透视抖动/轻模糊/亮度对比度/Gaussian 噪声/笔画加粗；参数逐样本记录）；`TrainConfig.augment_train`/`--augment-train`；3 项单测（训练 16 项）。
- **最终模型 v0.2.1**：增强续训 4 epoch 后官方 test CER **0.2928**（zh 0.2913 / mixed 0.3697，较 0.2.0 再降 2.2%、累计较从零 −55%）；重新导出 ONNX（PyTorch↔ORT 2.8e-05）+ C++ 端到端（8 页 271 节点 9.15 s）；注册表/门禁证据/`docs/models/MODEL_PROVENANCE.json`/`docs/models/MODEL_CARD.md` 全部更新至 0.2.1，保持 `benchmark_verified`。
- **文档收尾**：README/PROJECT_STATUS/STAGE4_REPORT/TRAINING_EXPERIMENTS/MODEL_EVALUATION 同步至第四阶段实测状态。

### Added (第四阶段 · 迭代 85)

- **真实手写模型成果**：两阶段训练（HWDB1.1 孤立字符预训练 8×30,000 → HWDB2.0–2.2 连续文本微调 16×12,000）最终官方独立书写者 test CER **0.2993**（从零基线 0.6519，改善 **54%**；zh 0.2979 / mixed 0.3708），val/test 差距 0.005。
- **模型注册与门禁**：`stage4-hwdb2all-svtrlite@0.2.0` 注册（第 11 个模型）；ONNX 导出（7.4 MB，内嵌 4,239 字符词表）；PyTorch↔ORT 最大差 5.6e-05；C++ 引擎真实 8 页端到端（271 节点）→ **项目首个 `benchmark_verified`**；`docs/models/MODEL_PROVENANCE.json` + `docs/models/MODEL_CARD.md`（权重 `weights_not_cleared`，不公开发布）；门禁 `official_dataset_human_labels` 真值状态扩展。
- **Linux CPU 性能基准**：`tools/benchmark_linux_cpu.py` 实测（8 页 × 3 重复）：ORT 1/2/4 线程中位 14.23/9.88/9.37 s，峰值 RSS 508–555 MB（4 线程推荐）。
- **门禁汇总**：artifact 10 / runtime 9 / benchmark 1 / deployment_ready 0 / production 0 / experimental 3（共 11）。

### Added (第四阶段 · 迭代 84)

- **分语言评估**：`evaluate()` 输出按 script 分组（zh/en/mixed/symbols）的样本数/CER/字符数。
- **真实数据预训练**：`stage4_gnt11_pretrain_svtrlite`（8 epoch × 30,000，24 万曝光）：val CER 0.7808；官方 GNT test（234,228 字符/60 独立书写者）CER 0.802、单字符完全匹配 19.8%（zh 0.8098 / en 0.6761 / symbols 0.5968）。首轮 8 万曝光失败（CER 0.9989）确因为欠训练，已记录。
- **两阶段微调**：`stage4_hwdb2all_from_gnt_svtrlite` 从预训练 checkpoint 初始化（进行中，与从零对照）。
- **文档**：`docs/stages/STAGE4_REPORT.md` 骨架（迭代 76–84 汇总与 §14 完成标准对照）、`docs/models/MODEL_EVALUATION.md`/`docs/models/TRAINING_EXPERIMENTS.md` 回填实测。

### Added (第四阶段 · 迭代 83)

- **HWDB1.1 孤立字符接入**：GNT 全量解析（1,172,907 样本与官方一致，0 错误）；`--lazy` 惰性引用原始 GNT（manifest 记录 offset，按需解码，不复制 PNG）；ASCII 标签 NUL 修正；书写者隔离划分 844,814/93,865/234,228（216/24/60 writers）。
- **流式划分工具**：`make_splits.py` 重写为两遍流式（处理百万行清单不爆内存；大清单跳过逐图像哈希审计并如实记录）。
- **数据集加载器**：`UnifiedLineDataset` 支持 `image_format=gnt`（原始位图→48px 3 通道张量）。
- **词表**：`classroom_notes@1.1`（4,239 字符，覆盖 HWDB2.x 行文本 + HWDB1.1 字符标签）。
- **性能基准脚本**：`tools/benchmark_linux_cpu.py`（ORT 线程 × 页线程矩阵，多次重复取中位数，输出 JSON+MD）。
- **CI 修复**：`baseline_charset.py` 抽取基线字符表（纯 stdlib），修复 Core CI #59 / Python Tools #30 的 numpy 缺失失败。
- **分阶段训练配置**：`stage4_gnt11_pretrain_svtrlite.json`（孤立字符预训练）+ `stage4_hwdb2all_from_gnt_svtrlite.json`（连续文本微调，对照从零训练）。

### Added (第四阶段 · 迭代 82)

- **完整 HWDB2.x 数据合并**：HWDB2.2 转换完成（train 10,226 行 / test 2,541 行）；`tools/merge_manifests.py` 合并 2.0–2.2：训练 39,072 行、测试 9,838 行（约 126.1 万字符）；词表重建为 **2,919 类**（观测 2,697 不同字符，1,482→2,919）；合并划分 train/val/test = **35,131 / 3,941 / 9,838**（734/82/203 书写者，泄漏审计通过）。
- **训练采样与溯源**：`TrainConfig.samples_per_epoch`（每轮无放回随机采样，便于大训练集预算内多轮覆盖）；`tools/build_model_provenance.py`（生成 `docs/models/MODEL_PROVENANCE.json`/`docs/models/MODEL_CARD.md`：commit、checkpoint/ONNX/数据划分/词表哈希、指标、许可审查、状态）；真实训练配置 `stage4_hwdb2all_svtrlite.json`（svtr_lite，10 epoch × 12,000 样本，48×480）。
- **CI 修复**：Core CI #57 的 Python 测试失败因缺少 PyYAML → `core-ci.yml`/`python-tools.yml` 安装 `pyyaml`。
- **测试**：Python 101 项、训练 13 项通过。

### Added (第四阶段 · 迭代 81)

- **轻量 SVTR 变体 `svtr_lite`**：`training/models/svtr.py::SvtrLiteCtc`（两 stride-2 stem；979,692 参数，T=120@48×320；同配置批耗时 0.39 s vs svtr 1.76 s@48×480/batch32）。
- **合成数据 4 架构同协议对照（10 epoch 从零）**：`crnn` seen 0.9972 / `transformer_ctc` 0.7913 / `svtr` 0.2595 / `svtr_lite` **0.1660**（unseen 0.4872 / print 0.6529；耗时 452/523/840/316 s）；配置 `training/configs/recognition/stage4_synth10_*.json`。
- **真实数据转换**：HWDB2.0 全量（train 15,296 行 / test 3,865 行）+ HWDB2.1（train 13,550 / test 3,432 行）已转换；词表重建为 1,482 类；HWDB2.0 书写者隔离划分 train/val/test = 13,747/1,549/3,865（302/34/83 writers，无泄漏）；`downloaded.yaml` 记录官方 zip 字节数与 SHA-256。
- **文档**：`docs/models/TRAINING_EXPERIMENTS.md`、`docs/models/MODEL_EVALUATION.md`、`docs/datasets/CHARACTER_INVENTORY.md` 更新。

### Added (第四阶段 · 迭代 80)

- **训练/导出/评估适配新架构与词表**：`export_onnx.py` 按 checkpoint 的 `arch/num_classes/charset_path` 导出（元数据含 `character/arch/num_classes/charset_version`），SVTR 与 Transformer-CTC 冒烟导出并在 ORT 运行通过；`verify_export.py`、`evaluate_onnx.py` 支持新架构与统一清单/词表（`--unified-dir/--charset`）。
- **评估与诊断工具**：`tools/formula_eval.py`（公式 CER/完全匹配/空预测率/LaTeX 结构解析检查）、`tools/datasets/online_stroke.py`（DCOH JSON 轨迹解析，明确不作离线训练）、`tools/ort_profile_summary.py`（ORT profile JSON 按类别/provider/算子汇总）；`docs/models/MODEL_EVALUATION.md`（统一指标口径：CER/行完全匹配/未知字符率/WER 分词规则 `wer-convention-v1`/分项指标）。
- **CLI**：`recognize` 新增 `--threads N`（检测/识别 session 线程数）并补齐识别器 `--ort-log-level/--ort-profile` 透传。
- **测试**：Python 100 项通过。

### Added (第四阶段 · 迭代 79)

- **CASIA 真实数据转换**：`tools/convert_casia.py`（dgrl→文本行 PNG+统一 JSONL；gnt→孤立字符 PNG+JSONL；garbage/空标签显式计数不静默丢弃）；已在真实 `HWDB2.0 Test` 上运行：415 页 / 4,137 行 → 3,865 行（排除 272 garbage 行）、99,763 字符、1,172 类、173 MB 图像（17.4 s）。
- **统一格式训练链路**：`training/datasets/classroom_dataset.py`（版本化词表编码、未知字符显式报错、统一清单数据集、行宽上限）；训练器/评估器支持 `unified_manifest` + `charset_path`（`--unified-manifest/--charset/--line-max-width`），动态类别数/索引解码；`tools/datasets/make_splits.py`（官方 test 不变，train 按书写者划分 train/val 并做泄漏审计）。
- **字符词表审计**：`tools/char_inventory.py` + `docs/datasets/CHARACTER_INVENTORY.md`（合成+真实 Test 语料：1,204 个不同字符；`classroom_notes@1.0` 词表 1,441 类 = 基线 218 + 符号组 + 真实语料新字符；未知字符不丢弃/不换空格并统计）；真实 DGRL 解析修正（实际格式头 `DGR` 填充 + ASCII 标签 NUL 填充）。
- **测试**：Python 93 项、训练 13 项通过。

### Added (第四阶段 · 迭代 78)

- **候选识别架构**：`training/models/svtr.py`（简化 SVTR 风格：depthwise 局部卷积 + 全局上下文门控 + 通道 MLP；参数量 999,052；T=240）与 `training/models/transformer_ctc.py`（CNN stem + 2 层 Transformer Encoder + CTC；参数量 1,364,764；T=80）；`build_model(arch)` 工厂；`--arch`。
- **断点恢复**：`TrainConfig.resume_checkpoint` / `--resume-checkpoint`，checkpoint 保存 model/optimizer/scheduler/epoch/best/patience，从 epoch+1 续训至目标 epochs 并校验架构一致；`evaluate_recognition.py` 自动按 checkpoint `arch` 构建模型。
- **文档与测试**：`docs/models/TRAINING_EXPERIMENTS.md`；训练单测 12 项（新增架构前向/参数量与 resume/架构不匹配测试）。

### Added (第四阶段 · 迭代 77)

- **数据许可注册表**：`datasets/registry/licenses.yaml`（5 个许可：CASIA-HWDB / SCUT-EPT / IAM / CASIA-onDo / DCOH-120K，含学术/商业/再分发/权重发布/申请要求/引用）；`datasets/registry/datasets.yaml`（9 个数据集：CASIA-HWDB1.1/1.2/2.0/2.1/2.2、SCUT-EPT、IAM、CASIA-onDo、DCOH-120K，官方 URL、文件大小、统计与访问方式）。
- **数据集管理器**：`tools/dataset_manager.py`（validate / list / fetch / unpack）：许可门禁（需申请数据集自动下载一律拒绝；学术直连需 `--academic-research` 确认）、官方源断点续传下载、字节数与 SHA-256 校验、状态写入 `datasets/registry/downloaded.yaml`、zip 安全解压；所有原始/转换数据 gitignored。
- **格式解析与隔离**：`tools/datasets/gnt.py`（CASIA-HWDB1.x）、`tools/datasets/dgrl.py`（CASIA-HWDB2.x 页面/行）、`tools/datasets/schema.py`（统一 16 字段样本）、`tools/datasets/splits.py`（书写者重叠/重复页/重复文本/重复图像泄漏审计）。
- **文档**：`docs/datasets/DATASET_AUDIT.md`（逐数据集官方来源/条款/文件大小/可达性与接入决定；CASIA-HWDB 官方直链可达，正后台下载 HWDB2.0–2.2 与 HWDB1.1 约 4.63 GB；SCUT-EPT/IAM/onDo/DCOH 需申请，记录阻塞）、`docs/datasets/DATA_LICENSES.md`、`NOTICE`。
- **测试**：新增 14 项 Python 单测（87 项通过）。

### Added (第四阶段 · 迭代 76)

- **第四阶段启动审计**：`docs/stages/LINUX_ENVIRONMENT_REPORT.md`（环境实测）、`docs/stages/LINUX_TEST_REPORT.md`（Linux 基线复测：C++ 97 / Python 73 / 训练 10 / .NET 12 组通过）、`docs/stages/STAGE4_PLAN.md`（可立即执行项与外部阻塞项清单）。
- **许可证**：`LICENSE` 更新为 gnu.org 官方 AGPL-3.0 原文（仅修正 3 处 http→https 差异，内容一致）。
- **修复**：Windows CI 自迭代 66 起 `Build C++ engine` 失败（MSVC 未定义 `M_PI`）——公式识别器改用本地 `constexpr double kPi` 并补 `<cstddef>`。

---

## [0.3.0-dev] - 2026-12-19

### Docs (第三阶段 · 迭代 75)

- 新增 `docs/stages/STAGE3_REPORT.md`：迭代 61–75 汇总、测试与实测数据、12 条结束条件对照、阻塞项与复现命令。

### Added (第三阶段 · 迭代 74)

- **ORT 诊断开关**：`OnnxSessionConfig.log_severity_level`（`SetSessionLogSeverityLevel`）与 `profile_prefix`（`EnableProfiling`，析构时 `SessionEndProfiling` 写出剖析 JSON）；透传至检测/识别引擎配置（`OnnxDetectorConfig`/`OnnxRecognitionConfig`）；CLI `recognize --ort-log-level N`、`--ort-profile <prefix>`。
- **测试**：env-gated 测试验证启用 profiling 后会话结束时生成 profile 文件，97 项 C++ 测试；`docs/platforms/WINDOWS_GPU_BACKENDS.md` 增加诊断章节。

### Docs (第三阶段 · 迭代 73)

- 全量同步 `README.md`、`docs/status/PROJECT_STATUS.md`（实测数据、阻塞项、下一步与任务 0-11 进度表）、`docs/USER_GUIDE.md`（C++ 公式命令、多页并发/GPU、PDF 图片块与 OTF 回退）到迭代 72 的实际代码与测试计数。

### Added (第三阶段 · 迭代 72)

- **PDF 文本导出 Image 块**：文本模式不再只输出 `[图像区域]` 占位，而是从页面原图裁剪 `bbox` 并以 XObject（DeviceRGB + Flate）按版面流嵌入（`PdfExportOptions::embed_images`、`image_root`）；缺图/关闭时保留占位。CLI `export` 新增 `--image-root`。
- **CFF/OTF 字体**：验证 `.otf`（CFF）字体传入 `--font` 时安全回退 STSong（保留 ToUnicode 可搜索文本），不崩溃；CFF 字形子集嵌入仍不支持（已知限制）。
- **测试**：新增 PDF 图片块 XObject 嵌入/关闭对照测试，96 项 C++ 测试。

### Added (第三阶段 · 迭代 71)

- **域平衡混合采样**：`TrainConfig.mixed_train_splits`（`build_train_loader`：ConcatDataset + 等期望份额 WeightedRandomSampler，epoch 长度 = 主 split）+ `--mix-splits` CLI + 单测。
- **实验 6**：`finetune_handwriting_balanced_v1`（印刷/手写等比例混合）——`val_hand_seen` CER 0.0799、`val_hand_unseen` 0.4188、`val_print` **0.0005**（对照单域微调 0.0663 / 0.4177 / 0.3072）：印刷域遗忘基本消除，跨书写者泛化无改善；记录于 `docs/models/MODEL_EXPERIMENT_LOG.md` 与 `training/experiments/eval_finetune_handwriting_balanced_v1.json`。

### Fixed (第三阶段 · 迭代 70)

- **公式预处理与 rapid_latex_ocr 对齐**：RGB→灰度改为 PIL 相同的四舍五入（`(299r+587g+114b+500)/1000`），float→uint8 改为 PIL `convert("L")` 的截断；`tools/formula_ocr.py` 预交换通道以抵消 rapid_latex_ocr 内部 RGB→BGR 转换，使 Python 与 C++ 使用同一 RGB 语义。
- **真实样本公式一致性**：对真实 8 页样本（本地 gitignored）中 6 页共 13 个 Formula 块，C++ `formula` 命令 13/13 输出非空；与 Python 参考（修正通道顺序后）逐字符一致 13/13。无 `verified_human` 标注，**不作公式准确率声明**。

### Added (第三阶段 · 迭代 69)

- **本地标注工具**：`tools/annotation_kit.py`（`suggest`：从 ODM 生成 pseudo_label 预标注；`verify`：逐项标记核实；`finalize`：全部核实 + `--verified-by` 才升为 `verified_human`；`validate`：状态/字段/越界检查；`manifest`：文件 SHA-256、版本与状态清单）。
- **标注目录与隐私**：`testdata/{verified_human,pseudo_labels,detection_annotations,layout_annotations,formula_annotations}/`（内容 gitignored，仅 `.gitkeep` 入仓）；`docs/LOCAL_ANNOTATION.md` 工作流说明；`testdata/README.md` 同步。
- **测试**：5 项新 Python 单测（伪标注绝不自动成为人工真值、finalize 校验、越界检测、manifest 哈希、CLI 端到端），Python 共 73 项。

### Added (第三阶段 · 迭代 68)

- **Android 绑定**：JNI 新增 `formulaCreate/formulaDestroy/formulaRecognizeRgb/documentApplyFormulas`；Kotlin `FormulaService`（模型目录校验、单块识别、ODM 公式块回填，失败返回明确错误）。
- **Windows 绑定**：P/Invoke 新增公式接口；`FormulaRecognizerService`（识别+置信度、Dispose）与 `OcrDocumentService.ApplyFormulas`；新增 2 组 .NET 测试（缺失模型目录报错、env-gated 真实模型回填），共 12 组通过。
- 平台 UI 一键按钮仍未接入（阻塞于真机/桌面运行验证）。

### Added (第三阶段 · 迭代 67)

- **CLI 公式命令**：`ocrpro_cli formula <in.json> <out.json> --model-dir <dir> [--image-root dir] [--provider cpu|cuda|dml] [--threads n]`，按页面原图裁剪 Formula 块（4px 边距）回填 `formula_latex` 并输出候选/成功/失败/无图计数。
- **C ABI**：`ocrpro_formula_recognizer_create/destroy`、`ocrpro_formula_recognize_rgb`（内存 RGB/灰度图→LaTeX+置信度）、`ocrpro_document_apply_formulas`（ODM 批量回填与计数）。
- **验证**：CLI 在合成公式页上识别成功（`candidates=1 recognized=1`）；新增 2 项 C ABI 测试（参数校验 + env-gated 识别/回填），共 95 项 C++ 测试。

### Added (第三阶段 · 迭代 66)

- **C++ 公式识别器**：`engine/formula/formula_recognizer.{hpp,cpp}` —— `IFormulaRecognizer` + `OnnxFormulaRecognizer`（image_resizer 自适应宽度循环、encoder、贪心自回归 decoder、BPE `tokenizer.json` 解码、LaTeX 空白清理）；精确移植 Pillow 8bpc 重采样（Bilinear/Lanczos-3）与 rapid_latex_ocr 预处理，真实合成公式页输出与 Python 实现**逐字符一致**。
- **ODM 回填**：`apply_formula_recognizer()` 仅为空且未标 `unrecognized` 的 Formula 块识别；成功写 `formula_latex`，失败标 `unrecognized` 并保留原图证据，无图不计不改。
- **测试**：4 项新测试（LaTeX 清理对照、回填/失败语义、env-gated 真实模型整页识别与空白图拒绝），93 项 C++ 测试。

### Added (第三阶段 · 迭代 65)

- **ONNX typed 输入**：`OnnxSession::run_typed` 支持 float32/int64/bool 张量输入（`OnnxTypedInput` + `make_*_input`），用于 LaTeX 公式 decoder（token ids、attention mask、context）；`decoder.onnx` 实测一步输出 `[1,1,8000]`，尺寸不匹配在进入运行时前报错。
- **测试**：env-gated 真实公式 encoder+decoder 推理测试（89 项 C++ 测试）。

### Added (第三阶段 · 迭代 64)

- **模型生产门禁**：`tools/model_gate.py`（许可证/文件哈希门禁、`artifact_verified → runtime_verified → benchmark_verified → deployment_ready → production` 与 `experimental` 判定、7 项 deployment 条件、证据模板生成）；证据目录 `ml/models/gate_evidence/`；生成 `ml/models/model_gate_report.json` 与 `docs/models/MODEL_GATE_REPORT.md`。
- **证据约束**：`user_provided_unverified` / `pseudo_label` / `verified_synthetic` 不得计入 `benchmark_verified`；`handwriting-zh-specialized` 无文件/许可证；公式模型仅 Python 工具链验证不计 C++ runtime。
- **当前门禁结果**：artifact 9 / runtime 8 / benchmark 0 / deployment_ready 0 / production 0 / experimental 2。

### Added (第三阶段 · 迭代 63)

- **OOM 处理**：新增 `core::is_out_of_memory_error`（大小写不敏感匹配 ORT/CUDA/DirectML/`bad_alloc` 类错误）；`OnnxTextDetector::detect_checked` 在检测推理 OOM 时将长边上限减半重试一次（下限 1024），仍失败照常上抛错误；识别批次失败回退逐条重试的既有行为在文档中明确。
- **测试**：OOM 错误分类 9 条断言（真实页面回归：39 节点文本与改动前完全一致）。

### Changed (第三阶段 · 迭代 62)

- **Windows GPU 基准脚本**：`scripts/run_windows_benchmark.ps1` 重写，采集硬件（含 `nvidia-smi` 真实显存，规避 `AdapterRAM` 32 位溢出）、`onnxruntime.dll`/`DirectML.dll`/`nvcuda.dll` 版本与 SHA-256、模型与图片哈希、`backends` 探测输出；每个 provider×batch 记录实际 provider/`engine_info`/`fallback_reason`/严格模式/耗时/峰值工作集与私有字节/CPU 时间/整卡显存与利用率峰值/stdout-stderr 尾部；新增 `-Strict`、`-PageThreads`、`-SampleIntervalMs` 参数。
- **脚本验证**：在 Linux PowerShell 7.4.6 下用模拟 CLI 实跑验证输出 JSON 结构（无法在沙箱验证 Windows 专属 cmdlet）；新增 4 项静态契约测试。

### Added (第三阶段 · 迭代 61)

- **文档一致性**：README / PROJECT_STATUS / ARCHITECTURE / OCR_EVALUATION / NEURAL_NETWORK_STRATEGY / MODEL_EXPERIMENT_LOG / TODO 与代码逐项核对（版本、测试数、ODM 1.1.0、神经检测/神经版面、两阶段管线、CTC-CRNN 参数量 2,421,628、`user_provided` 与 `verified_*` 区分）。
- **错误传播**：`ITextDetector::detect_checked()` 返回调用级 `DetectResult`（含本次错误）；检测运行时失败抛 `text detection failed`，整页所有区域识别失败抛 `text recognition failed`，部分失败计入 `PipelineStats::primary_failures`；移除 `OnnxTextDetector` 共享 `last_error_`，多页并发无数据竞争。
- **DirectML 版本门禁与 WinML**：追加 provider 前读取 `DirectML.dll` 版本（未加载时先加载），`<1.13` 拒绝并提示（外部实测 1.15.4 可用、系统 1.8.0 失败）；新增 `WinML` provider 枚举与探测（代码路径，未实测）。
- **多页并发**：`pipeline::process_pages()` 有界线程池（输出顺序与输入一致、首个异常传播）+ CLI `--page-threads N`（默认 1）；真实 8 页 CPU 实测 1/2/4 线程 10.54/11.81/8.96 s、583/972/1755 MB，文本完全一致。
- **Windows GPU 外部实测资料**：入仓 `docs/platforms/WINDOWS_GPU_TEST_REPORT.md`、`benchmarks/results/windows_gpu.json`、`windows_gpu_script_sample.json`（报告与路径已脱敏）；`docs/platforms/WINDOWS_GPU_BACKENDS.md` 增补外部实测结果、DirectML 门禁与未完成项。

### Added (P7)

- **自主迭代闭环**：错误分类工具、样本回归脚本与日志、显式回滚脚本、训练 CI 工作流。

### Added (P6)

- **编辑器**：ODM 重做栈与批量确认（核心 + C ABI + JNI + .NET）；Android/Windows 撤销、重做、全部确认、30 秒自动保存。

### Added (P5 部分)

- **Android**：JNI provider 感知引擎创建、模型分级（Lite/Standard）、模型页分级展示与 v6 small 下载项。
- **量化评估**：PP-OCRv6 tiny 动态 INT8 精度验证（结论：不可用）。

### Added (P4)

- **神经版面分析**：`OnnxLayoutDetector`（PP-DocLayoutV3 ONNX）+ `apply_neural_layout`；管线 `--layout`/`--layout-threshold`；`OnnxSession::run_multi` 多输入推理；注册表新增 `pp-doclayoutv3-onnx`。
- **预热修正**：预热改为显式形状（检测 640x640、识别 48x320），多输入模型不预热。

### Added (P3 部分)

- **批量识别**：`recognize_batch` 接口与 ONNX 实现，管线两阶段（先批量识别再级联/语言路由），CLI `--batch-size`（默认 1）。
- **模型预热**：session 创建后一次哑推理。
- **文档/脚本**：`docs/platforms/WINDOWS_GPU_BACKENDS.md`、`scripts/run_windows_benchmark.ps1`。

### Added (P2)

- **训练工程**：`training/`（合成数据集构建与按书写者隔离、CTC-CRNN 模型、训练/微调/评估/导出/量化脚本、预标注与人工复核工具、9 项单测）。
- **真实微调实验**：印刷域预训练 → 手写风格域微调 → 冻结对照；导出 ONNX 并通过 Python/ORT/C++ 一致性验证；动态 INT8 量化评估（不采用）。
- **模型注册表**：新增 `ocrpro-ctc-crnn-synthetic`（`status=experimental`、`local_only`）。
- **文档**：`docs/architecture/DEEP_LEARNING_TRAINING.md`、`docs/models/MODEL_EXPERIMENT_LOG.md`、`docs/architecture/NEURAL_NETWORK_STRATEGY.md`。

### Added (P1)

- **语言路由**：`engine/language/language_router`（脚本统计与 zh/en/mixed 判定，提示不能推翻文本）；管线支持按语言绑定专用识别模型，模型分歧时降低置信度并保留原图区域。
- **CLI**：`recognize --rec-zh/--rec-en/--rec-mixed`；新命令 `rec-lines`（整行识别，用于训练/评测）。
- **分语言评估**：`tools/evaluate_language.py`、`tools/build_language_eval.py`、`tools/evaluate_language_sets.py`。

### Added

- **GPU Backend Manager**：`ExecutionProvider`（cpu/cuda/tensorrt/openvino/dml/xnnpack/nnapi）探测、追加、显式 CPU 回退与真实后端记录；`OnnxSession::active_provider()` / `provider_fallback_reason()`；CLI `ocrpro_cli backends`、`recognize --provider <p> [--no-cpu-fallback]`；C ABI `ocrpro_engine_create_onnx_ex`。
- **ODM 1.1.0**：新增 `engine_info`（detector_id / recognizer_id / backend / provider / fallback_reason），1.0.x 文档读入自动迁移；识别节点 `backend` 记录 `onnxruntime:<provider>`。
- **审计**：`docs/stages/STAGE2_AUDIT.md`（第二阶段 P0 真实调用路径与现状清单）。

### Changed

- **主线路径**：`OcrPipeline` 未获得神经网络检测器时抛异常，不再静默回退 `ClassicalTextDetector`；传统检测器仅在 `PipelineConfig::allow_classical_detector = true` 时可用。

## [0.2.0-dev] - 2026-12-19

### Added

- **模型注册表**：登记 PP-OCRv5 mobile/server 与 PP-OCRv6 tiny/small/medium ONNX 模型包（真实大小、SHA-256、ModelScope 直链、Apache-2.0 依据），`ModelFile` 新增 `url`；`tools/fetch_models.py` 支持直链断点续传下载、SHA-256 校验、失败清理与 `--model list`。
- **验证**：C++ 原生 ONNX 引擎无需改动即可运行 PP-OCRv5/v6 模型（内嵌 character 词表）。
- **校准一致性**：调优后输出复核 profile（24/271，查准 0.917/查全 0.168），保留原参数并同步文档。
- **检测调优**：`box_expand` 默认 0.08→0.28（真实样本 CER 0.2222→0.2038、WER 0.3457→0.2707）；CLI 检测阈值参数可调。
- **公式 OMML**：支持 aligned/array/cases/matrix 环境、重音、样式命令与更多符号；真实样本 3 个公式 3/3 得 LaTeX、1/3 平衡可转 OMML、2/3 按设计回退文本。
- **校准配置**：校准 JSON 可携带决策阈值；CLI `--model-id`；修复校准结果被默认阈值覆盖的问题；真实样本候选 profile（38/271 复核，查准 0.921/查全 0.252）。
- **Windows PDF 文字层**：数字版 PDF 经共享 C++ 解析器快速导入（扫描版回退渲染+OCR），与 Android 对齐。
- **真实样本评估**：用户提供参考导入（`user_provided` 显式标记）、6 模型真实 8 页 CER/WER 基线（v6 small 0.222 最佳）、v6 small 校准拟合候选与阈值权衡分析；Windows 默认模型改为 v6 small 优先。
- **基准**：`tools/benchmark_native.py` 原生端到端基准（注册表定位模型、耗时/RSS/节点数）。
- **Windows**：共享模型注册表加载与逐文件 URL 下载、运行时 DLL/注册表自动复制到输出、多窗口与快捷键。
- **Android/PDF**：C++ 原生 PDF 文字层提取（数字版 PDF 快速路径，扫描版回退渲染）；Android Room 文档库/全文搜索、WorkManager 后台识别与重试、Room 索引同步。
- **检测**：分块接缝处同行/同列文本片段拼接（跨块边界）；ONNX 检测低内存会话与长边限幅（RSS −42%~−54%）。
- **置信度校准**：`tools/fit_calibration.py` 拟合 Platt 参数（仅 verified* 参考）并产出 Calibrator JSON；CLI `--calibration` 应用；合成集 ECE 0.258→0.122。
- **PDF 字体**：TrueType（.ttf/.ttc）CJK 字形子集嵌入（CIDFontType2/Identity-H/FontFile2 + ToUnicode），文字版与保真版 PDF 可用；`tools/fetch_fonts.py` 下载文泉驿微米黑。
- **公式**：LaTeX 子集→OMML 转换并接入 DOCX；`tools/formula_ocr.py` RapidLaTeXOCR 后端填充 ODM `formula_latex`；公式模型注册表条目。
- **DOCX 导出**：Image 块内嵌裁剪后的原图（DrawingML/PNG/关系/内容类型，缺图降级占位）；`preserve_layout` 按页面真实尺寸校准到可打印区域。
- **平台流程**：Android 图片/PDF 后台识别保存与原图叠加预览、多模型直链下载；Windows 批量图片/PDF 渲染识别、原图预览与节点框联动、模型自动发现。
- **评估**：`tools/provisional_eval.py` 多模型共识临时标注、CSV 人工核对工作流与页级 CER/WER 评估（强制区分 `provisional_*` 与 `verified_human`）；6 模型 8 页真实样本耗时/内存/临时 CER 实测记录。

## [0.1.0] - 2026-12-18

### Added

- **共享核心**：C++20 引擎、ODM v1.0.0 文档模型、JSON 往返、版本门禁、编辑历史/精确撤销。
- **置信度**：按模型/语种 Platt 校准、ECE 指标、四级分级、黄色提醒与真实荧光笔字段分离。
- **图像**：stb 解码、灰度/缩放/旋转/裁剪/亮度对比度、去阴影、中值去噪、锐化、Otsu/自适应阈值、倾斜估计、方向检测、透视矫正、分块与框合并、坐标仿射跟踪。
- **校准一致性**：调优后输出复核 profile（24/271，查准 0.917/查全 0.168），保留原参数并同步文档。
- **检测调优**：`box_expand` 默认 0.08→0.28（真实样本 CER 0.2222→0.2038、WER 0.3457→0.2707）；CLI 检测阈值参数可调。
- **公式 OMML**：支持 aligned/array/cases/matrix 环境、重音、样式命令与更多符号；真实样本 3 个公式 3/3 得 LaTeX、1/3 平衡可转 OMML、2/3 按设计回退文本。
- **校准配置**：校准 JSON 可携带决策阈值；CLI `--model-id`；修复校准结果被默认阈值覆盖的问题；真实样本候选 profile（38/271 复核，查准 0.921/查全 0.252）。
- **Windows PDF 文字层**：数字版 PDF 经共享 C++ 解析器快速导入（扫描版回退渲染+OCR），与 Android 对齐。
- **真实样本评估**：用户提供参考导入（`user_provided` 显式标记）、6 模型真实 8 页 CER/WER 基线（v6 small 0.222 最佳）、v6 small 校准拟合候选与阈值权衡分析；Windows 默认模型改为 v6 small 优先。
- **基准**：`tools/benchmark_native.py` 原生端到端基准（注册表定位模型、耗时/RSS/节点数）。
- **Windows**：共享模型注册表加载与逐文件 URL 下载、运行时 DLL/注册表自动复制到输出、多窗口与快捷键。
- **Android/PDF**：C++ 原生 PDF 文字层提取（数字版 PDF 快速路径，扫描版回退渲染）；Android Room 文档库/全文搜索、WorkManager 后台识别与重试、Room 索引同步。
- **检测**：`ITextDetector` 接口、经典连通域+行合并基线（含同行碎片/细小符号合并）。
- **版面**：XY-cut 阅读顺序、标题/列表/公式/段落分类与分块、缩进嵌套层级。
- **管线**：预处理→分块检测→识别（级联/失败回退）→版面→置信度→ODM，坐标逆映射。
- **模型管理**：`ModelDescriptor`/`ModelRegistry`（许可证门禁）、`ModelStore`（SHA-256 校验、版本激活/回滚、磁盘余量）、运行时动态库探测、`ReplayBackend` 测试夹具。
- **导出**：ZIP 写入器、真实可编辑 DOCX（样式/编号/表格/布局帧）、文字版 PDF、原稿保真 PDF（可搜索不可见文字层）。
- **C ABI**：`libocrpro` 共享库，覆盖文档 CRUD、编辑/确认/撤销、DOCX/PDF 导出。
- **Android**：Kotlin + Compose 骨架、JNI 桥接、文档存储、编辑器与导出。
- **校准一致性**：调优后输出复核 profile（24/271，查准 0.917/查全 0.168），保留原参数并同步文档。
- **检测调优**：`box_expand` 默认 0.08→0.28（真实样本 CER 0.2222→0.2038、WER 0.3457→0.2707）；CLI 检测阈值参数可调。
- **公式 OMML**：支持 aligned/array/cases/matrix 环境、重音、样式命令与更多符号；真实样本 3 个公式 3/3 得 LaTeX、1/3 平衡可转 OMML、2/3 按设计回退文本。
- **校准配置**：校准 JSON 可携带决策阈值；CLI `--model-id`；修复校准结果被默认阈值覆盖的问题；真实样本候选 profile（38/271 复核，查准 0.921/查全 0.252）。
- **Windows PDF 文字层**：数字版 PDF 经共享 C++ 解析器快速导入（扫描版回退渲染+OCR），与 Android 对齐。
- **真实样本评估**：用户提供参考导入（`user_provided` 显式标记）、6 模型真实 8 页 CER/WER 基线（v6 small 0.222 最佳）、v6 small 校准拟合候选与阈值权衡分析；Windows 默认模型改为 v6 small 优先。
- **基准**：`tools/benchmark_native.py` 原生端到端基准（注册表定位模型、耗时/RSS/节点数）。
- **Windows**：.NET 6 核心库（P/Invoke、ODM 模型、模型下载续传、文档仓库）与 WinUI 3 应用骨架。
- **工具**：CER/WER/行匹配/检测召回指标、合成样本生成、导出校验、回归比较。
- **工程**：CMake/Ninja 构建、CTest、Python/.NET 测试、基准工具、Shell/PowerShell 脚本、4 条 GitHub Actions。
- **文档**：README、AGENTS、ARCHITECTURE、PROJECT_STATUS、TODO、TEST_REPORT、OCR_EVALUATION、WINDOWS/ANDROID_BENCHMARK、KNOWN_ISSUES、AI_ITERATION_LOG、MODEL_REGISTRY、隐私与使用说明。
- **许可**：AGPL-3.0-only（完整 LICENSE 文本）；第三方组件清单。

### Fixed

- 检测后处理合并同一行被拆分的词块与细小符号（"=" 等），合成基线召回 0.33→1.00。

### Not yet

- 真实 OCR 模型推理、真实手写准确率、APK/Windows 安装包构建验证（见 KNOWN_ISSUES）。
