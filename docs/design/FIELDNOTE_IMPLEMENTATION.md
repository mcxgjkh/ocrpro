# Fieldnote UI 落地说明（Android + Windows）

设计输入：`docs/design/mobile.html`、`desktop.html`、`design-tokens.json`、`DESIGN_NOTES.md`（用户提供的 Fieldnote 设计包）。

## 1. 设计系统（两端共享）
- 色板严格取自 `design-tokens.json`：浅色背景 `#F5F5F0` / 表面 `#FFFFFF` / 松绿主色 `#2F6B57` / 暖橙 `#B96E4D` / 低置信度黄 `#F7E6A7`；深色 `#171D19` / `#202923` / `#92C7A9` / `#D69A7C` / `#5A4B24`。
- 圆角：卡片 18、按钮 13、输入 11、对话框 22、底部面板 26、标签胶囊 999；间距 4/8/12/16/24/32/40/48；移动页面水平边距 18dp，最小触控 44dp。
- 字号：页面标题 25 / 分组 17 / 卡片标题 14 / 正文 13 / 紧凑 12 / 标签 11 / 状态 10；品牌字标仍用 Source Serif 4，仅用于 `OCR Pro` 字标。
- 语义：绿色=操作/已确认/已安装；黄色仅用于机器低置信度；红色仅错误；暖橙用于文档/次级强调。

## 2. Android（Compose）
- `ui/theme/Stage6Tokens.kt`：`FieldnoteLight/FieldnoteDark` 调色板（保留旧 `Graphite*` 别名）、新间距与字号；`SmoothCornerShape.kt` 圆角更新为 Fieldnote 半径（保留连续曲率形状）。
- `Theme.kt`：Material 3 `Typography` 按 token 映射（含行高），`ColorScheme` 映射到 Fieldnote。
- `Stage6Components.kt`：主按钮（松绿底 + onAccent 文字 + 轻微投影）、次按钮（白底细边）、卡片（18 圆角、1dp 边框、柔和投影）、胶囊标签、分段控件、底部导航选中胶囊。
- `HomeScreen.kt`：按原型重排——品牌标识 + 「你的纸质工作区」+ 大标题「让纸上内容重新变得可编辑。」+ 单一主行动 Hero「导入文档」+ 两个次级小卡（拍照扫描 / 图片导入）+ 最近文档/空状态 + 本地隐私提示；来源选择面板文案改为「导入来源」。
- `ModelsScreen.kt`：「模型中心」头部 + 当前使用模型卡（模型 glyph、ID/版本、已启用）+ 「印刷文字（通用，含检测）」+「手写识别模型」分组 + 许可说明入口（弹窗，可滚动）+ 底部许可提示；保留离线安装/在线下载/本机导入/设为当前。
- `SettingsScreen.kt`：头部「偏好设置 / 设置」+ 分组重命名（外观 / 识别与保存 / 存储 / 隐私与本地 / 支持与关于）+ 页脚 `OCR Pro · 本地优先 · AGPL-3.0-only`；关于标签行横向滚动；诊断日志完整显示可横纵滚动复制。
- 编辑器/导入/任务/文档列表/搜索页沿用既有交互，通过 token/typography/圆角/组件自动切换到 Fieldnote 视觉；低置信度黄色统一 `reviewBg/reviewText`。
- 版本：`versionName 0.8.0` / `versionCode 8`（沿用固定个人签名）。

## 3. Windows（WinUI 3 / XAML）
- `App.xaml` ThemeDictionaries 全部替换为 Fieldnote 浅/深色（新增 Surface3/AccentStrong/Warm/WarmSoft/ErrorSoft/LowConfidence 资源）；按钮样式圆角/底色同步（FooterButton 白底细边）。
- `MainWindow.xaml`：顶栏 64px 高、品牌标识（松绿方块 + Source Serif 字标）；左栏 252px（文档库 / 全部文档、搜索、友好名称+元信息列表）；中栏欢迎页改为 Fieldnote Hero（「让纸上内容重新变得可编辑。」+ 主按钮「导入文档」+ 批量/打开次按钮 + 模型标签 + 本地隐私说明），预览区仍含缩略图条/缩放/框定位/翻页；右栏 380px 检查器；导出按钮支持 Ctrl+E。
- `MainWindow.xaml.cs`：缩略图/预览框/状态色改为 token 颜色（选中松绿、未选中暖橙、浅/深主题各自值）；模型中心/设置/总览对话框文案沿用并适配新色。
- 版本：`0.8.0`（csproj Version/FileVersion、设置-关于、包内 README）。

## 4. 未在沙箱验证项（需真机/桌面）
- Android 真机实际字号观感、深/浅色截图与操作流程；
- Windows 桌面实际渲染与交互；两端均通过编译/JVM 测试/CI 构建验证。
