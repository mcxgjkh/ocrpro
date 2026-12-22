# 第七阶段实施计划（STAGE7_PLAN）

依据第七阶段规划书（真实环境验收、产品稳定性与发布准备）· 执行环境：Linux 沙箱（无 Android 真机/模拟器、无 Windows 桌面、无 GPU、无人工标注条件）

## 0. 执行边界

- 保持第六阶段代码基线可回归；不盲目重训模型、不大改 UI。
- 凡是需要真实设备/人工标注/桌面环境的验收项，只做可复现的代码与清单准备，**不伪造结果**。
- 用户明确追加要求：把自研中文/英文手写模型放到模型页，供个人研究使用（用户已确认不按公开发布许可条框限制，由作者在个人研究用途下提供）。

## 1. 优先级与可执行状态

| 顺序 | 工作 | 优先级 | 本环境可做 | 状态 |
| --- | --- | --- | --- | --- |
| 1 | 统一项目文档和状态 | P0 | ✅ | 完成（README/PROJECT_STATUS/KNOWN_ISSUES/USER_GUIDE/AI_ITERATION_LOG/CHANGELOG 同步） |
| 2 | 自研手写模型接入模型页（用户追加） | P0 | ✅ | 完成（Release 权重 + 注册表 + 模型页下载/本地导入/切换当前模型 + 单测） |
| 3 | Android 修复后真机验收 | P0 | ❌ 阻塞（无设备/模拟器） | 待用户真机执行 `../platforms/ANDROID_DEVICE_ACCEPTANCE.md` |
| 4 | Windows 桌面实际运行验收 | P0 | ❌ 阻塞（无 Windows 桌面） | 待用户在 Windows 执行 `../platforms/WINDOWS_DEVICE_ACCEPTANCE.md` |
| 5 | 双端问题修复和回归 | P0 | 🟡 部分 | 已补 Robolectric Compose 集成测试 + JVM 渲染截图（`docs/screenshots/stage7/`）+ 诊断日志；真机反馈问题待回传 |
| 6 | 真实笔记数据评估 | P1 | ❌ 阻塞（需用户笔记与人工核实标注） | 框架与 `private_data/` 守卫已就绪 |
| 7 | 识别质量专项改进 | P1 | ❌ 按规划推迟（先验收后训练） | 未启动 |
| 8 | 安装包、签名和发布准备 | P2 | 🟡 部分（不需真机部分完成） | 版本号统一 0.7.0；本地崩溃日志（双端）；Windows CI 自动产出 zip 包；Android CI 支持 secrets 自动签名并上传 `ocrpro-release-signed`；`LICENSES.md` 更新；keystore 需用户配置 |

## 2. 本阶段落地的具体设计（Android 模型页 · 自研手写模型）

1. **权重获取**：GitHub Release `personal-models-stage7`（prerelease）提供 4 个文件（中/英各 `rec.onnx` + `rec.onnx.data`），注册表逐文件登记 URL、大小、SHA-256；权重仍不入库、不随 APK 打包。
2. **模型页展示**：分「印刷文字（通用，含检测）」与「手写识别（自研，仅识别）」两组；已安装模型显示「设为当前识别模型」；支持「从本机导入模型文件」（SAF 多选 `rec.onnx` 与 `rec.onnx.data`，逐文件 SHA-256 校验后落盘）。
3. **识别链路**：自研模型只有识别部分（48px 高动态宽、内嵌 `character` 词表），复用已安装通用模型的检测器；`ModelSelection.pick` 决定生效模型（用户选择 → 已安装 → 最轻通用模型），保存在 `AppPreferences.recognitionModelId`。
4. **测试**：新增 `Stage7ModelTest`（模型选择规则 ×3、选项暴露 ×1、注册表可下载性 ×1）。

## 3. 真机部分操作指引

不在本环境执行的部分（Android 真机、Windows 桌面、真实笔记、签名 secrets）已整理为逐步操作清单：`STAGE7_DEVICE_GUIDE.md`。
