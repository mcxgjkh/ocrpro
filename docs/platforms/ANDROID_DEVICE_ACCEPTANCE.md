# Android 设备验收记录（ANDROID_DEVICE_ACCEPTANCE）

更新时间：2026-12-20 · 第六阶段

## 1. 已有真机使用记录（用户反馈，第五阶段产物）

规划书 §17 说明：用户已在实际 Android 设备上运行 APK，反馈了三个问题（多页导航不能横向滚动、部分页面无法返回、导出文件路径无法访问）。**测试者未提供设备型号 / Android 版本 / 对应 APK 的 Git SHA**——无法确认其对应哪一个 CI 构建，以下如实记录，不扩写为"全部设备通过"。

| 项 | 记录 |
| --- | --- |
| 运行形态 | 实际 Android 设备安装 debug APK（来源：CI `ocrpro-apk` artifact） |
| 已验证功能 | 应用启动、基本识别流程可进入编辑器（反馈聚焦在界面与导出问题） |
| 发现问题 | ① 多页结果导航不能正常横向滚动 ② 部分页面系统返回/页面返回无法退出 ③ 导出文件路径无法正常访问 |
| 根因定位 | 均已在代码审计中定位到旧实现（见 `ANDROID_BUGFIX_REPORT.md`：Row 平铺页码 / 无返回栈 / cacheDir 导出） |
| 修复状态 | 已修复（提交 `3da6a92`，Android CI #59 success 含单测），**真机复测待设备** |

## 2. 本轮（第六阶段）修复与验证证据

| 项 | 证据 |
| --- | --- |
| 多页导航 | `LazyRow` + 稳定 pageId key + 自动滚动 + 页面总览；`Stage6LogicTest`（key 稳定性）+ compileDebugKotlin + Android CI 构建通过（#59） |
| 返回导航 | 统一栈 + 分层 BackHandler + 编辑态/总览/全屏/导出面板/保存后返回；Android 交互规范 §1/§2 |
| 导出 | SAF CreateDocument + ContentResolver + content:// 打开/分享；`Stage6LogicTest`（文件名/面板规则）+ CI 构建通过 |
| 识别任务 | 逐页进度（done/total/current/failed/percent）、取消；Worker 合并 ODM 与失败页统计 |
| 模块 | 模型中心真实进度 + 分类；设置五组（外观/识别/文件/隐私/关于） |

## 3. 待真机复测清单（规划 §16）

- [ ] 安装新 APK（CI 最新 `ocrpro-apk` debug），确认设备型号/Android 版本/ABI
- [ ] 多页导航：1 / 2 / 8 / 20 / 50 / 100 页缩略图滑动、点击中间/末页、快速切换、页面总览、旋转/重建后当前页保持
- [ ] 返回链：首页→导入→任务→编辑器→原图全屏→总览→导出面板→系统选择器→导出完成→首页（系统手势返回 + 顶部返回均验证）
- [ ] 导出：DOCX / 文字 PDF / 保真 PDF → 选 Downloads 与其他文件夹；取消选择器保留输入；重名；导出成功页打开/分享；文件管理器可见可打开
- [ ] UI：深/浅主题、字体大小（小/标准/大）、360×800 / 393×873 / 412×915 / 600×960 / 横屏 截图（规划 §16.5 全部页面深/浅两套）
- [ ] 拍照识别（FileProvider 流程）、图片多选（Photo Picker）、PDF 文字层/扫描版
- [ ] 模型中心下载进度/校验失败态；设置各项
- [ ] 识别时切后台、杀进程重启后任务恢复/完成进入编辑器

## 4. 阻塞说明（如实）

- 当前执行沙箱无 Android 模拟器/真机 → **§16.5 截图验收无法在本环境产出**；界面通过代码审查 + `compileDebugKotlin` + `testDebugUnitTest` + Android CI `assembleDebug`（含 JNI/NDK 三 ABI 构建）+ Windows/Linux 侧规格文档验证。
- 单台设备反馈不构成"所有 Android 设备均已通过"的结论（规划 §17 明确要求）。

> 第七阶段补充（2026-12-21）：逐步操作、测量项与回传格式见 `../stages/STAGE7_DEVICE_GUIDE.md`；无设备可执行的补强（Robolectric 集成测试、JVM 渲染截图、崩溃日志、发布工程）已记录于 `../stages/STAGE7_REPORT.md` §2b。
