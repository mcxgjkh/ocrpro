# Windows 设备验收记录（WINDOWS_DEVICE_ACCEPTANCE）

更新时间：2026-12-20 · 第六阶段

## 1. 现状（如实）

- **无 Windows 桌面实际运行验收记录**：当前执行环境为 Linux 沙箱，WinUI 3 依赖 Windows App SDK，无法本地运行或截图。
- 已具备的验证：GitHub Actions `windows-ci.yml`（windows-latest）构建：C++ 引擎构建 + CTest → .NET Core 测试（12 组）→ WinUI 3 应用 `dotnet build OCRPro.App.csproj -c Release -p:Platform=x64`——第六阶段三栏重设计提交 `3092199` 的 CI run #56 **成功**（XAML 编译 + C# 编译通过）。
- 代码验证：`MainViewModel`（分页/搜索/保真导出）逻辑沿用既有 .NET Core 测试覆盖范围；UI 层由 XAML 编译 + 代码审查保证。

## 2. 本轮（第六阶段）Windows 重设计

- 三栏专业桌面编辑器（左文档导航+搜索 / 中可缩放原图预览+检测框+翻页条 / 右当前页文本编辑+待复核黄底+确认），两条分隔条可拖动（左 200–420、右 280–680）。
- 响应式：≥1024 三栏；680–1023 中+右；<680 单视图。
- 顶栏：品牌（Source Serif 4，OFL 字体随包）+ 打开/导入/批量/保存/撤销/重做/全部确认/导出（DOCX·文字 PDF·保真 PDF）/主题切换。
- 快捷键：Ctrl+O/S/Z/Y/F、Esc、PageUp/PageDown；Ctrl+滚轮缩放（0.5–4×）。
- 主题：默认浅色办公风格 + 深色，`App.xaml` ThemeDictionaries 色板与 Android 同源（Graphite Editorial）。

## 3. 待真机（桌面）验收清单（规划 §13.2/§16.6）

- [ ] 在 Windows 10/11 x64 桌面安装运行（`dotnet build` + 运行 `OCRPro.App.exe`）
- [ ] 三栏显示与两条分隔条拖拽调宽；窄窗口单/双栏自适应无重叠/裁切
- [ ] 原图缩放（Ctrl+滚轮/触控板）、点击节点定位高亮框、翻页（PageUp/Down 与按钮）
- [ ] 文本编辑与待复核黄色提示、确认、撤销/重做/保存、30s 自动保存
- [ ] 导入图片/批量/PDF（文字层与扫描版）、识别、模型加载
- [ ] 导出 DOCX / 文字 PDF / 保真 PDF 并用 Word/Edge 打开校验
- [ ] 快捷键全量（Ctrl+O/S/Z/Y/F、Esc）、浅色/深色主题切换
- [ ] 记录设备型号/OS 版本/CPU/内存/软件版本/模型版本/测试场景/耗时/峰值内存/结论

## 4. 结论

CI 构建通过 ≠ 桌面实际运行验收通过（规划 §16.6）。桌面运行验收阻塞于 Windows 环境，待执行后回填本文件。

> 第七阶段补充（2026-12-21）：逐步操作、测量项与回传格式见 `../stages/STAGE7_DEVICE_GUIDE.md`；无设备可执行的补强（Robolectric 集成测试、JVM 渲染截图、崩溃日志、发布工程）已记录于 `../stages/STAGE7_REPORT.md` §2b。
