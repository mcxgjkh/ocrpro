# 第六阶段 UI Tokens（UI_TOKENS_STAGE6）

## 深色（主主题）— `GraphiteDark`

| 用途 | Token | 色值 |
| --- | --- | --- |
| 全局背景 | background | `#0B0D0B` |
| 一级内容背景 | surface1 | `#141714` |
| 二级内容背景 | surface2 | `#1C201C` |
| 浮层背景 | overlay | `#252925` |
| 细边框 | border | `#303630` |
| 主文字 | textPrimary | `#F1F1EB` |
| 次级文字 | textSecondary | `#ADB3AA` |
| 弱化文字 | textMuted | `#7D857C` |
| 主强调色 | accent | `#BD7D5D` |
| 强调色背景 | accentBg | `#30231D` |
| 主按钮文字 | onAccent | `#16110E` |
| 成功状态 | success | `#8DB59A` |
| 警告文字 | warning | `#E4C878` |
| 错误文字 | error | `#DB8D83` |
| 待复核背景/文字 | reviewBg / reviewText | `#3A3220` / `#E4C878` |
| 遮罩 | scrim | `#99000000` |

## 浅色 — `GraphiteLight`

| 用途 | 色值 |
| --- | --- |
| 全局背景 | `#F3F2ED` |
| 一级内容背景 | `#FFFEFA` |
| 二级内容背景 | `#EBEAE3` |
| 浮层背景 | `#FFFFFF` |
| 细边框 | `#DCDCD3` |
| 主文字 | `#272B26` |
| 次级文字 | `#646C63` |
| 弱化文字 | `#8A9088` |
| 主强调色 | `#98634B` |
| 强调色背景 | `#F0E3DB` |
| 成功 / 警告 / 错误 | `#3F7A55` / `#8A6D1F` / `#B4534A` |
| 待复核背景/文字 | `#FBF0C4` / `#6B5410` |

## 字体

| 用途 | 字号 (sp, 标准档) | 字重 |
| --- | --- | --- |
| 品牌字标（Source Serif 4 Semibold） | 27 | SemiBold |
| 页面大标题 | 26 | SemiBold |
| 区块标题 | 19 | SemiBold |
| 卡片标题 | 17 | Medium |
| 正文 | 15–16（行高 1.5×） | Normal |
| 辅助说明 | 13 | Normal |
| 状态信息 | 12 | Normal |
| 大型页码 | 22 | Medium（等宽数字特性 `fontFeatureSettings="tnum"`） |

缩放：系统 fontScale × 应用档（小 0.9 / 标准 1.0 / 大 1.15）。

## 圆角（SmoothCornerShape，dp）

标签 9 · 输入框 13 · 按钮 14 · 功能卡片 20 · 对话框 22 · 面板 24 · 底部面板 26 · 文档纸张 6

## 间距（dp）

4 / 8 / 12 / 16 / 20 / 24 / 32；页面左右边距 20；区域间距 24；卡片内边距 16；图标-文字 12；最小触控 48。

## 描边与阴影

普通卡片 1dp border、无投影；选中 1dp accent；浮层/对话框用 overlay 底色区分层级，不使用发光/霓虹/毛玻璃。
