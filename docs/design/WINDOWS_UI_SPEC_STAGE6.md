# 第六阶段 Windows UI 规格（WINDOWS_UI_SPEC_STAGE6）

依据规划第十三/十四/十六章 · 文件：`apps/windows/src/OCRPro.App/{App.xaml,MainWindow.xaml,MainWindow.xaml.cs,ViewModels/MainViewModel.cs}`

## 1. 布局（专业桌面文档编辑器，不与 Android 雷同）

- **顶部工具栏**（56px 级，`Stage6Surface1` 底 + 底边 1px 分隔）：
  - 左：OCR Pro 品牌（Source Serif 4 Semibold，`Assets/Fonts/SourceSerif4-Semibold.ttf`，ms-appx 引用）+ 打开（Ctrl+O）/ 导入（图片/PDF）/ 批量图片 / 保存（Ctrl+S）。
  - 中右：撤销（Ctrl+Z）/ 重做（Ctrl+Y）。
  - 右：全部确认 / 导出（MenuFlyout：Word DOCX、PDF 文字排版、PDF 原稿保真可搜索）/ 主题切换（浅色⇄深色）。
- **三栏工作区**：左 260px（文档导航）/ 分隔条 6px / 中 `*` 页面预览 / 分隔条 6px / 右 380px（识别文本编辑）。两条分隔条可拖动（左 200–420px，右 280–680px）。
- **左侧栏**：标题"文档" + 搜索框（Ctrl+F 聚焦、Esc 清空）+ 文档列表（按标题过滤）+ 空提示"暂无文档：点击「导入」开始识别"。
- **中间预览**：顶部提示行（黄色=低置信度等）；`PreviewBorder`（surface2 底 + 1px 边框 + 6px 圆角）内 `ScrollViewer`（ZoomMode 0.5×–4×，Ctrl+滚轮/触摸缩放；`ChangeView` 实现滚轮缩放）；`PageSurface` 按页面真实宽高 + 原图 `PageImage` + `OverlayCanvas` 检测框（待复核=warning 黄框，选中=accent 粗框+淡填充）；底部翻页条（‹ 页码计数器 ›，PageUp/PageDown 快捷键）。
- **右侧编辑区**：标题"识别文本"；当前页节点列表（`CurrentPageNodes`）：置信度标签、TextBox（待复核黄底 `ReviewToBrushConverter`，失焦提交）、待复核徽标 + 确认按钮；底部状态条（左：已保存/未保存；右：撤销/重做/保存次按钮）。
- **状态栏**：底部通栏（surface1 + 顶边线）显示操作结果文本。

## 2. 响应式（§13.3，代码驱动，`RootGrid.SizeChanged`）

| 窗口宽度 | 行为 |
| --- | --- |
| ≥ 1024 | 完整三栏（保留用户拖动宽度） |
| 680–1023 | 中+右双栏（左栏隐藏） |
| < 680 | 单主视图（仅中间预览） |

切回宽窗口时恢复用户上次拖动宽度（`_leftPreferredWidth` / `_rightPreferredWidth`）。

## 3. 主题（§13.4）

- 默认浅色办公文档风格（`RootGrid.RequestedTheme="Light"`）：温暖浅灰背景 #F3F2ED、白色画布、深色文字 #272B26、细边框 #DCDCD3、低饱和强调 #98634B。
- 深色主题（#0B0D0B / #141714 / #F1F1EB / #BD7D5D）完整色板在 `App.xaml` `ThemeDictionaries`，工具栏按钮一键切换（`RequestedTheme` 翻转，全部 `{ThemeResource}` 自动跟随）。

## 4. 交互与快捷键（§13.2）

| 操作 | 绑定 |
| --- | --- |
| 打开文档 | Ctrl+O（按钮 KeyboardAccelerator）|
| 保存 | Ctrl+S |
| 撤销 / 重做 | Ctrl+Z / Ctrl+Y |
| 搜索文档 | Ctrl+F 聚焦搜索框并全选；Esc 清空并退出 |
| 翻页 | PageUp / PageDown 或底栏 ‹ › |
| 预览缩放 | Ctrl+滚轮（0.5–4×）或触控板捏合 |
| 点击节点 | 选中 → 原图高亮框 + 状态栏坐标；跨页节点自动跳到所在页 |
| 点击原图框 | （保持既有）预览绘制所选/待复核框 |
| 自动保存 | 30 秒定时（dirty）。 |
| 导出 | 导出菜单三种格式；保真 PDF 传入每页原图路径 |

## 5. 数据与业务复用

全部业务逻辑沿用 `OCRPro.Core`（OcrDocumentService / OcrEngineService / DocumentRepository / PdfTextLayerService / FormulaRecognizerService），只重做呈现层；`MainViewModel` 新增分页（PageCount/PageCounter/GoToPage/Next/Prev）、当前页节点集合、标题搜索过滤、保存状态标签、保真导出方法。

## 6. 验收

- 编译：仅 Windows CI（windows-latest `dotnet build OCRPro.App.csproj -c Release -p:Platform=x64`）可验证，本轮已推送等待 CI 结果。
- 桌面实际运行（三栏拖拽/缩放/快捷键/主题/导出打开）：按规划 §16.6 需真实 Windows 桌面（阻塞），记录在 `../platforms/WINDOWS_DEVICE_ACCEPTANCE.md`。
