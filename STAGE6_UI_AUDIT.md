# 第六阶段 UI 审计（STAGE6_UI_AUDIT）

审计时间：2026-12-20 · 基线提交 `b3d5217` · 对象：`apps/android`（Kotlin/Compose）、`apps/windows`（.NET 6 WinUI 3）

## 1. 当前实际代码盘点（逐文件）

### Android（17 个 Kotlin 文件，1,855 行）

| 文件 | 行数 | 现状 | 主要问题（对照规划） |
| --- | ---: | --- | --- |
| `MainActivity.kt` | 19 | `setContent { OcrProTheme { OcrProApp() } }` | 未调用 `enableEdgeToEdge()`；targetSdk 35 已强制 Edge-to-edge，内容会被系统栏遮挡风险 |
| `ui/theme/Theme.kt` | 31 | 默认 Material3 蓝白配色，仅跟随系统深浅 | 无 Graphite Editorial 设计系统；无主题持久化；无字体缩放设置 |
| `ui/OcrProApp.kt` | 82 | 单 `screen` 状态 + 底部 NavigationBar（文档/模型/设置） | **无导航栈**；无 BackHandler → 系统返回直接退出 App；Editor 以 `Screen.Editor(file)` 平级切换 |
| `ui/screens/HomeScreen.kt` | 225 | 即时导入按钮 + Room 搜索框 + 文档卡片列表 | 视觉为默认 M3 按钮堆叠；无主操作卡片/两列功能入口/最近项目列表；搜索常驻首页；导入来源无底部面板 |
| `ui/screens/EditorScreen.kt` | 283 | TopAppBar + 线性节点列表 + 简易预览 | **多页导航 = `Row` 平铺 `TextButton`（超宽溢出不可滑）**；无 LazyRow/缩略图/页面总览；无文本/原图模式切换；**导出直接写 `cacheDir`（其他应用不可访问，无 SAF）**；无导出面板/成功页；撤销重做在顶栏；保存状态仅顶部文字 |
| `ui/screens/ModelsScreen.kt` | 86 | 4 个模型卡片 + 下载按钮（无分组、无进度） | 无类别分组；下载仅"正在下载…"无真实进度；状态价值未区分（未安装/下载中/校验失败等） |
| `ui/screens/SettingsScreen.kt` | 44 | 仅隐私说明 + 清理缓存 | 无外观/识别/文件/关于分组；无主题选择、无字体大小、无后端信息 |
| `data/ModelInstaller.kt` | 247 | 直链续传下载 + SHA-256 校验（`downloadResumable` 无进度回调） | 需加进度回调以支持真实百分比 |
| `data/RecognitionService.kt` | 117 | 整批 `engineProcessImages` 一次调用 | 无逐页进度；无失败页计数 |
| `data/RecognitionWorker.kt` | 68 | WorkManager 唯一任务，progress 仅 10/80/100 | 任务页需真实逐页进度；页面离开不取消（已满足） |
| `data/DocumentStore.kt` | 64 | 私有目录文档/图片存储 | 需补充：最近文档元数据（页数/类型/时间已有 Room）、文档占用空间统计 |
| `data/LibraryDatabase.kt` | 119 | Room：文档+节点全文搜索 | 可复用：文档列表/搜索/待复核计数 |
| 其余（NativeBridge/FormulaService/TextLayerDocument/PdfImporter/OdmModels/LibraryDatabase） | — | 数据/原生层 | 本阶段只读复用，不改引擎接口 |

### Windows（WinUI 3 App：626 行 + Core 服务）

| 文件 | 现状 | 问题 |
| --- | --- | --- |
| `MainWindow.xaml`（103 行） | 两栏：左文档列表（260px）+ 右（预览 320px + 节点 ListView） | **无左侧导航、无三栏可调分栏、无 GridSplitter、工具栏 CommandBar 全裸露**；非"左导航/中预览/右编辑"三栏；无主题体系（默认 WinUI 主题） |
| `MainViewModel.cs`（323 行） | 文档/节点/导出逻辑 | 缺：分页导航（PageCount/GoToPage/Next/Prev）、搜索公开方法、保存状态枚举、主题切换状态 |
| `MainWindow.xaml.cs`（239 行） | 文件选择、识别、导出、自动保存 | 缺：翻页快捷键、Esc 关弹层、三栏拖拽宽度持久化、字号（已用 TextBox 默认） |
| `App.xaml` | 仅 XamlControlsResources | 无自定义颜色资源/深浅主题字典 |

## 2. 现有功能清单（必须全部保留，不得删除）

导入（图片单张/批量、PDF 文字层/扫描渲染）、识别（整批多页 ODM）、编辑（节点文本编辑、保留 original_text）、确认（单节点/全部确认）、撤销/重做、自动保存（30s）、手动保存、搜索（Room 全文）、模型下载+续传+SHA-256 校验、公式服务入口（JNI 已接）、导出 DOCX/PDF（文字/保真）、缓存清理、多窗口（Windows）。

## 3. 审计结论

- 三个用户反馈问题的代码根因全部定位（见 STAGE6_PLAN §2）。
- 现有 UI 层代码量小（Android 1,855 行），适合按规划整体重写为统一设计系统 + 页面栈，数据层（Room/DocumentStore/WorkManager/NativeBridge）保持稳定复用。
- 审计基线：`b3d5217`（第五阶段收尾，五条 CI 全绿）。
