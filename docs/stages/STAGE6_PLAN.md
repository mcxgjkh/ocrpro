# 第六阶段实施计划（STAGE6_PLAN）

依据第六阶段规划书 · 核心：Android UI 全面重设计（Graphite Editorial）、交互重构、Windows 三栏桌面端
**冻结边界**：中文/英文模型、语言路由、数据集、训练流程、C++ OCR 核心、模型许可状态——本阶段不改动，只做兼容性回归。

## 0. 环境与验证方式

- 本地 Linux 沙箱已具备：JDK 20 + Gradle 8.9 + Android SDK（platform-35 / build-tools 35.0.0 / NDK 27 / platform-tools）
  → `gradle -p apps/android :app:compileDebugKotlin` 本地快速编译验证（迭代中每批改动必跑）；
  完整 `assembleDebug`（含 JNI 原生编译 3 ABI）与签名检查由 Android CI 执行。
- Windows WinUI 3 无法在 Linux 本地编译 → 仅 CI（windows-latest）验证 `dotnet build OCRPro.App.csproj`；桌面实际运行验收需真机（阻塞，如实记录）。
- 无 Android 模拟器/真机 → **截图验收（§16.5）无法在本环境产出**，如实记录为阻塞项；布局正确性通过代码级审查+Compose 预览注解+CI 构建保证，真机复测清单见 `../platforms/ANDROID_DEVICE_ACCEPTANCE.md`。

## 1. 任务分解（按规划第十五章顺序）

| 阶段 | 任务 | 交付物 | 状态 |
| --- | --- | --- | --- |
| 0 | 代码审计与 UI 盘点（P0） | STAGE6_UI_AUDIT.md、STAGE6_SCREEN_INVENTORY.md | ✅ 迭代 94 |
| 1 | 统一设计系统（P0）：tokens / SmoothCornerShape / 组件 / 主题持久化 | ../design/DESIGN_SYSTEM_STAGE6.md、../design/UI_TOKENS_STAGE6.md、`ui/theme/Stage6*.kt` | 迭代 95 |
| 2 | 公共页面重设计（P1）：首页、所有文档、搜索、导入面板、导入确认、识别任务、模型中心、设置 | ../design/UI_SPEC_STAGE6.md、../platforms/ANDROID_INTERACTION_SPEC.md | 迭代 96–97 |
| 3 | 编辑器重设计（P0）：顶栏/横向多页 LazyRow/总览/文本·原图/置信度/撤销重做/翻页/保存状态/导出入口 | 代码 + ../design/UI_SPEC_STAGE6.md | 迭代 98–99 |
| 4 | 三项业务修复（P0）：多页滑动、返回导航统一、SAF 导出与文件访问 | ../platforms/ANDROID_BUGFIX_REPORT.md | 迭代 98–99 |
| 5 | Windows 三栏编辑器（P1）：左导航+中预览+右编辑、GridSplitter、快捷键、浅/深主题 | ../design/WINDOWS_UI_SPEC_STAGE6.md + 代码 | 迭代 100 |
| 6 | 打磨与测试（P1）：主题/字号/无障碍/空错状态/回归 | STAGE6_REPORT.md、ANDROID/WINDOWS_DEVICE_ACCEPTANCE.md | 迭代 101 |

## 2. 用户真机反馈的三个 P0 业务问题（本阶段必须根治）

1. **多页导航不能横向滚动**：现有实现是 `Row + TextButton` 平铺页码（`EditorScreen.kt:162-173`），超过屏宽必然溢出且不可滑 → 重写为 `LazyRow` + 稳定 pageId key + 自动滚动 + 页面总览。
2. **部分页面无法通过系统返回/页面返回退出**：现有导航是 `OcrProApp.kt` 内单个 `screen` 状态，无返回栈、无 `BackHandler`，系统返回直接退出 Activity → 重写为统一 NavStack + 分层 BackHandler + 编辑自动保存。
3. **导出文件路径无法访问**：现有导出直接写 `context.cacheDir`（`EditorScreen.kt:148-157`），是应用私有缓存路径，其他应用/文件管理器无法访问 → 重写为 Storage Access Framework（ACTION_CREATE_DOCUMENT + ContentResolver + content:// URI + 打开/分享）。

## 3. 验收对照（规划 §16）

- 16.1 多尺寸检查：代码级采用 `WindowInsets` + 自适应布局 + `LazyRow/网格列数按宽度适配`；截图验收因无设备阻塞、如实标注。
- 16.2 多页导航：LazyRow + pageId key 单元可测；1–100 页数据驱动无硬编码上限。
- 16.3 返回链：NavStack + BackHandler 分层优先级实现；路径覆盖首页→导入→任务→编辑器→原图→总览→导出。
- 16.4 导出：SAF 全流程（取消保留输入、重名由系统处理、content:// 打开/分享）。
- 16.6 Windows：CI 构建 + 代码审查；桌面运行验收阻塞（如实）。

## 4. 阻塞项（如实记录，不虚报）

| 项 | 阻塞 | 说明 |
| --- | --- | --- |
| Android 截图验收（§16.5） | 无模拟器/真机 | 代码、编译、CI 构建通过；截图与真机复测待用户设备 |
| Windows 桌面运行验收（§16.6） | 无 Windows 环境 | CI 构建通过；实机验收记录待用户设备 |
| 多尺寸真机视觉核对 | 同上 | 布局按 §5/§8 规格与 Insets 规范实现 |
