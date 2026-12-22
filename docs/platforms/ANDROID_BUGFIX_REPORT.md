# 第六阶段 Android 业务问题修复报告（ANDROID_BUGFIX_REPORT）

对应用户在真机反馈的三个问题 · 修复提交：`3da6a92`（主干）· 验证：本地 `gradle :app:compileDebugKotlin` + `testDebugUnitTest` 通过、Android CI（含新增单测步骤）

## 问题 1：多页识别结果导航不能横向滚动

- **根因（审计）**：旧 `EditorScreen.kt:162-173` 用 `Row + pages.forEach TextButton` 平铺所有页码，超过屏宽直接溢出且不可滚动；无缩略图、无总览。
- **修复**：`LazyRow` 横向缩略图条（`editor` 内），稳定 key=`Stage6Logic.pageIdentityKey(index, originalImage)`（单测覆盖：同页同 key、异页/异图不同 key），选中页 `animateScrollToItem` 自动滚动可见，点击立即切换并同步文本/原图/页码；新增"页面总览"（3 列 `LazyVerticalGrid`）。
- **验证**：`Stage6LogicTest.pageKeyIsStableForSamePageAndDistinctAcrossPages` 通过；`compileDebugKotlin` 通过；逻辑无页数硬编码（1–100 页同路径）。真机滑动复测需设备（见 `ANDROID_DEVICE_ACCEPTANCE.md`）。

## 问题 2：部分页面无法通过系统返回或页面返回退出

- **根因（审计）**：旧 `OcrProApp.kt` 只有一个 `screen` 状态、无导航栈、无任何 `BackHandler`；进入编辑器/模型/设置后系统返回直接退出 Activity；编辑器返回直接 `onBack` 不保存。
- **修复**：`OcrProApp` 导航栈（`Stage6Screen` sealed + `mutableStateListOf` 栈 + `push/pop/switchTab`）；顶层 `BackHandler(enabled = stack.size > 1)`；编辑器内 `BackHandler` 按规划 §9 优先级（退出编辑态 → 关总览 → 保存后返回，保存失败留页提示）；编辑器/导入/任务/总览/全屏/导出面板均不再依赖全局返回。
- **验证**：`compileDebugKotlin` 通过；返回路径逐条对照 `ANDROID_INTERACTION_SPEC.md` §2；真机手势/预测性返回复测需设备。

## 问题 3：Android 导出文件路径无法正常访问

- **根因（审计）**：旧 `EditorScreen.kt:148-157` 导出直接写 `context.cacheDir`（应用私有缓存），文件管理器与其他应用不可访问，提示"已导出"却拿不到文件。
- **修复**：Storage Access Framework：`ActivityResultContracts.CreateDocument`（DOCX / PDF mime 两个 launcher）+ `ContentResolver.openOutputStream(uri)` 写入并关闭后才报成功；临时文件写 cacheDir/exports 后删除；新增导出面板（格式三选 + 文件名）与成功页（打开 ACTION_VIEW / 分享 ACTION_SEND，均 content:// URI + FLAG_GRANT_READ_URI_PERMISSION）；取消选择器回面板保留输入；失败可重试。
- **验证**：`Stage6LogicTest.exportFileNameGetsExtensionOnce` / `exportSheetCannotDismissWhileExporting` 通过；`compileDebugKotlin` 通过；真机导出到 Download 并打开/分享复测需设备。

## 附带修复 / 增强

- 训练/识别任务页：`RecognitionService.recognizeImages` 逐页识别 + ODM 合并 + 失败页计数；Worker 实时写 progress（done/total/current/failed/percent）；任务页真实逐页进度、取消按钮。
- 模型中心：真实下载进度（ModelInstaller `onProgress` 字节回调）、状态区分（未安装/下载中/已安装 vX/校验失败）。
- 主入口 Edge-to-edge：`enableEdgeToEdge()` + Scaffold `WindowInsets.safeDrawing`，满足 Android 15 强制 Edge-to-edge。
- 拍照识别：FileProvider（cache/capture → filesDir/images）新增，此前无拍照入口。

## 未在真机复测项（如实列出，待设备）

- 上述三项修复的真机交互复测（滑动/手势返回/SAF 选择器实机流程）。
- 多尺寸截图（360×800 / 393×873 / 412×915 / 600×960 / 横屏）与本轮 UI 真机渲染检查——沙箱无模拟器/真机，阻塞记录于 `../stages/STAGE6_PLAN.md`。
