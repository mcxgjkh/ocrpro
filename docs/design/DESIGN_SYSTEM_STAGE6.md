# 第六阶段设计系统（DESIGN_SYSTEM_STAGE6）

风格：**Graphite Editorial**（石墨色极简编辑器）· 依据规划第三/十四/十六/十七章 · 代码：`apps/android/app/src/main/java/com/ocrpro/app/ui/theme/`

## 1. 原则

- 成熟、克制、专注文档处理：近黑背景 + 深灰面板 + 1dp 细描边 + 暖铜低饱和强调色。
- 禁止：浮动汉堡全局导航、大圆形 FAB、厚阴影、蓝色渐变、无意义宣传文案、每页重复大标题、装饰性 AI 图标。
- 深色为主主题（首次使用跟随系统），浅色主题同组件同层级；设置可切换 跟随系统/深色/浅色。
- 字体：`Source Serif 4 Semibold`（OFL 1.1，`res/font/source_serif_4_semibold.ttf`，许可 `third_party/fonts/SourceSerif4-OFL.txt`）**仅用于** OCR Pro 品牌字标（约 27sp，少量品牌展示）；正文/页码/按钮/密集内容用系统 Sans（中文回退系统字体）。
- 支持系统字体缩放 × 应用字体档（小 0.9 / 标准 1.0 / 大 1.15），通过 `LocalDensity.fontScale` 叠加实现。

## 2. 实现结构（代码 ↔ 规范）

| 规范 | 代码位置 |
| --- | --- |
| 颜色 tokens（深/浅） | `Stage6Tokens.kt::GraphiteDark / GraphiteLight / LocalStage6Palette` |
| 间距（4dp 基准） | `Stage6Tokens.kt::Stage6Space` |
| 字号规格 | `Stage6Tokens.kt::Stage6FontSizes` + `Theme.kt::stage6Typography` |
| 连续曲率圆角 | `SmoothCornerShape.kt::SmoothCornerShape(radius)` + `Stage6Corners` |
| 主题入口 | `Theme.kt::OcrProTheme(themeMode, fontSizeKey)`（Material3 scheme + LocalStage6Palette + fontScale 叠加） |
| 主题/字号持久化 | `data/AppPreferences.kt`（SharedPreferences `ocrpro_stage6_prefs`） |
| 共享组件 | `Stage6Components.kt`：PrimaryButton / SecondaryButton / IconButton / Card / SectionHeader / Divider / Segmented / TextField / Tag / TopBar / BottomBar |

## 3. SmoothCornerShape（连续曲率）

- 采用超椭圆角：`|x/R|^n + |y/R|^n = 1`（n = 4.2），每角 10 段采样 + 中点二次贝塞尔平滑。
- 超椭圆在切点处曲率趋近 0 → 与直边连续衔接，无折角；不同于普通圆弧（G1 圆角）。
- `Outline.Generic` 单一路径同时用于填充与描边（Surface shape + BorderStroke 共用），保证背景和边框曲率一致。
- 统一尺寸（dp）：标签 9 / 输入框 13 / 按钮 14 / 功能卡片 20 / 对话框 22 / 面板 24 / 底部面板 26 / 文档纸张 6。
- 特殊：`Stage6Corners.paper()` 用于文档原图预览（小圆角，不做大胶囊）。

## 4. 组件规范

| 组件 | 规格 |
| --- | --- |
| 主按钮 | 实心 accent、onAccent 深色文字、`button()` 圆角、最小高 48dp、禁用=surface2+textMuted |
| 次按钮 | 透明底、1dp border 描边、textPrimary 内容 |
| 图标按钮 | 48dp 触控范围，图标 22dp，contentDescription 必填语义 |
| 卡片 | surface1 底 + 1dp border + `card()` 圆角，无投影；选中=accent 描边；可点击用 Surface onClick（有按压态） |
| 分段选择器 | surface2 容器 + 1dp border；选中段 accentBg + accent 描边 + accent 文字 |
| 文本框 | `field()` 圆角、surface2 底、1dp border、accent 光标 |
| 标签 | `tag()` 圆角 + 1dp border + 12sp |
| 顶栏 | 56dp 高；返回 48dp；品牌字标仅首页用 BrandSerif |
| 底部导航 | 仅三个顶级入口（文档/模型/设置），48dp+ 触控，选中 accent；编辑器内隐藏 |
| 底部面板 | `ModalBottomSheet` + `sheet()` 圆角（26dp）+ overlay 色 |
| 对话框 | `dialog()` 圆角（22dp）+ overlay 色，遮罩 scrim |

## 5. 交互状态（规划 §14 十态）

正常 / 按压（Surface onClick 涟漪+表面色）/ 选中（accent 描边或 accentBg）/ 禁用（textMuted 45–100% 透明）/ 加载（细进度条 + 状态文案）/ 空（一句说明+主操作，不写教程）/ 错误（error 色 + 具体原因 + 保留已选内容）/ 离线（模型/识别均在本地，界面无网络依赖；模型下载失败给出原因）/ 保存（保存中/已保存/保存失败三态）/ 权限受限（SAF 取消不报错，回导出面板保留输入）。

## 6. 动效与无障碍（规划 §14.2/14.3）

- 不使用弹跳/旋转装饰；Compose 默认 Material 动效即约 150–250ms 范围，底部面板/对话框用系统默认过渡。
- 对比度：深色主文字 #F1F1EB on #0B0D0B / 浅色 #272B26 on #F3F2ED（均 > 7:1）；次级文字 ≥ 4.5:1。
- 不仅用颜色表达状态：待复核=黄色背景 + "待复核"文字标签 + 确认按钮。
- 所有图标按钮带 contentDescription；触控最小 48dp；字体缩放经 LocalDensity 全局生效。
- Edge-to-edge：`MainActivity.enableEdgeToEdge()` + 各页面 `WindowInsets.safeDrawing` 消费。

## 7. 许可

Source Serif 4 Semibold（Adobe，SIL OFL 1.1）随 APK 打包 → 许可全文 `third_party/fonts/SourceSerif4-OFL.txt`，记录进第三方清单（`LICENSES.md`）。
