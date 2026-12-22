# 第七阶段报告（STAGE7_REPORT）

> 状态：**第七阶段中所有不需要真机的部分已完成**（迭代 102–104），真机部分操作指南见 `STAGE7_DEVICE_GUIDE.md` · 更新时间：2026-12-21 · 仓库：mcxgjkh/ocrpro
> 依据：第七阶段规划书（真实环境验收、产品稳定性与发布准备）+ 用户追加要求（自研手写模型上架模型页，个人研究用途）
> 诚实边界：本环境无 Android 真机/模拟器、无 Windows 桌面、无人工核实标注条件；依赖这些条件的验收项保持阻塞，未伪造任何设备/截图/准确率数据。

## 1. 执行摘要

| 规划优先级 | 工作 | 状态 | 证据 |
| --- | --- | --- | --- |
| P0-1 | 统一项目文档和状态 | ✅ | README/PROJECT_STATUS/KNOWN_ISSUES/USER_GUIDE/CHANGELOG/AI_ITERATION_LOG 同步；修正 M4/M6 等第六阶段已修复却仍标未解决的条目 |
| 追加 | 自研手写模型上架模型页（用户要求） | ✅ 代码与单测 | 见 §2 |
| P0-2 | Android 修复后真机验收 | 🔴 阻塞（无设备/模拟器） | 清单 `../platforms/ANDROID_DEVICE_ACCEPTANCE.md`；新模型下载/导入/推理实测待用户真机执行 |
| P0-3 | Windows 桌面实际运行验收 | 🔴 阻塞（无 Windows 桌面） | 清单 `../platforms/WINDOWS_DEVICE_ACCEPTANCE.md`；Windows 模型页尚未接自研模型 |
| P0-4 | 双端问题修复和回归 | 🟡 部分（可做部分完成） | Robolectric Compose 集成测试（模型页渲染/自研分组）、JVM 渲染截图（深/浅两套）、本地崩溃日志（Android/Windows）、修复设置页过期许可文案；其余需真机反馈 |
| P1 | 真实笔记数据评估 | 🔴 阻塞（需用户笔记与人工核实标注） | `private_data/` + `check_private_data.py` 守卫保持通过；不混入官方测试集 |
| P1 | 识别质量专项改进 | ⏸ 按规划未启动 | 先验收后训练；本轮未改模型/训练 |
| P2 | 安装包、签名和发布准备 | 🟡 部分 | 签名环境变量与 SHA-256 校验已有；Release 签名/安装包待双端验收通过 |

## 2. 自研手写模型上架模型页（用户追加要求）

用户原话："自研手写模型，你不放到模型下载页里，我怎么用？不需要遵循那些条条框框的规定，我只是个人研究用途"。

**实现**：

1. **权重渠道**：在仓库 GitHub Release 创建 prerelease `personal-models-stage7`，上传 4 个文件：
   - `stage4-hwdb2all-svtrlite-0.2.1-rec.onnx`（7,418,687 B，SHA-256 `d86634cc…`）+ `…rec.onnx.data`（7,020,484 B，SHA-256 `55d35354…`）
   - `stage5-iam-en-svtrlite-0.1.0-rec.onnx`（7,418,685 B，SHA-256 `f813a343…`）+ `…rec.onnx.data`（7,020,484 B，SHA-256 `68edb17c…`）
   - 权重仍不入库、不随 APK 打包；Release 说明与注册表 `license_notes` 明确「仅限作者个人研究使用、不得再分发/商用、底层许可仍适用」。
2. **模型注册表**（`ml/models/model_registry.json`）：两条自研模型补全 `files`（`rec.onnx` 与 `rec.onnx.data` 的 URL / size / sha256）；`license_checked=true`，许可字段与备注如实记录个人研究渠道。
3. **Android 模型页**（`ModelsScreen.kt`）：
   - 分为「印刷文字（通用，含检测）」与「手写识别（自研，仅识别）」两组；
   - 未安装：显示「下载并校验模型」+「从本机导入模型文件（选择 rec.onnx 与 rec.onnx.data）」；
   - 已安装：显示「设为当前识别模型」/「当前使用」标签 +「重新下载并校验」；
   - 无通用检测模型时提示先安装通用模型；说明卡写明指标（0.2928 / 0.374）与实验/个人研究限制。
4. **安装器**（`ModelInstaller.kt`）：`options` 新增两条自研模型（`category=ChineseHandwriting/EnglishHandwriting`）；新增 `importLocal(context, modelId, uris)`——SAF 多选文件，按 `DISPLAY_NAME` 匹配 `rec.onnx`/`rec.onnx.data`，逐文件 SHA-256 校验后原子落盘并写 `CURRENT`。
5. **识别选择**（`ModelSelection.kt` + `RecognitionService.kt` + `AppPreferences.kt`）：
   - 纯逻辑 `ModelSelection.pick(preferredId, installedGeneralIds, installedHandwritingIds)`：优先用户选择（自研模型必须有通用检测器），否则按最轻通用模型回退；
   - 自研模型为仅识别模型（48px 高动态宽输入、ONNX 内嵌 `character` 词表），识别时 `det` 取自已安装通用模型，`rec` 取自研 `rec.onnx`；
   - 用户选择持久化到 SharedPreferences `recognition_model_id`（默认 `auto`）；
   - 无可用模型时错误文案说明「自研手写模型需要搭配至少一个通用模型提供文字检测」。
6. **本地引擎实测**（Linux CLI）：用 PP-OCRv6 tiny det + 自研中/英 rec 跑通 `ocrpro_cli recognize`（单页 31 节点），确认 C++ 引擎可直接加载自研 ONNX 与外部数据文件，无需改引擎。

**限制（如实）**：
- 未在 Android 真机验证下载/导入/切换/推理与耗时；
- 自研模型评测数据来自公开数据集官方标注（HWDB2.x、IAM），非用户真实笔记；
- 权重公开在作者自己的 GitHub Release 属作者决定，许可状态仍为 `weights_not_cleared`、`deployment_ready=false`；
- Windows 端尚无模型页，未接入自研模型。

## 2b. 第七阶段其余不需真机的部分（迭代 104）

1. **测试补强（回应评审"测试覆盖偏向逻辑层"）**：
   - 引入 Robolectric 4.14.1 + Compose UI Test，JVM 内实际组合并渲染 `ModelsScreen`：验证「模型」标题、「手写识别（自研，仅识别）」分组与两个自研模型卡片存在；`ModelsScreenRenderTest` 2 项，随 CI 运行。
   - 生成 JVM 渲染截图 `docs/screenshots/stage7/models_dark.png`（411×1600dp）与 `models_light_360x800.png`（360×800dp），仅作为无设备下的 UI 渲染证据，**不等于真机截图**（Robolectric 字体与真机不同）。
   - 新增 `Stage7DiagnosticsTest` 2 项（崩溃记录格式、日志尾部截断）。
   - Android 单测合计 13 项（4 原有 + 5 模型 + 2 集成渲染 + 2 诊断）。
2. **发布工程**：
   - 版本统一：Android `versionName 0.7.0` / `versionCode 7`；Windows `Version 0.7.0`；设置页关于版本动态读取。
   - 崩溃日志（纯本地、不上传）：Android `CrashLog`（链式 UncaughtExceptionHandler 写 `OCRProData/diagnostics/crash.log`，256 KB 上限），设置→关于→「诊断日志」查看/复制；Windows `App.xaml.cs` 捕获 UI/域/未观察任务异常写 `%LOCALAPPDATA%\OCRPro\logs\crash.log`。
   - Windows CI 增加打包步骤与 `ocrpro-windows-x64` zip 产物（免安装，仍需用户放置 onnxruntime.dll 与模型）。
   - Android CI 增加可选签名发布步骤：配置 secrets `OCRPRO_KEYSTORE_BASE64`/`OCRPRO_KEYSTORE_PASSWORD`/`OCRPRO_KEY_ALIAS`/`OCRPRO_KEY_PASSWORD` 后自动产出 `ocrpro-release-signed`，未配置时跳过（不伪造签名）。
   - `LICENSES.md` 补充测试依赖与自研模型权重说明；修正设置页「模型许可证」过期文案（自研模型已可在模型页获取，仅限个人研究）。
3. **真机验收指导**：新增 `STAGE7_DEVICE_GUIDE.md`（Android A1–A11、Windows W1–W3、真实笔记与签名说明），把操作步骤、测量项和回传格式写成可照做的清单。
4. **未做且不应在无设备情况下伪造的项**：真机截图与多尺寸实测、实际安装/升级/卸载、真实耗电/温度/内存、Windows 桌面交互、人工核实真实笔记、正式签名 APK（无 keystore）。

## 3. 回归测试结果（本轮实跑）

- Android：`compileDebugKotlin` 通过；`testDebugUnitTest` 13 项通过（原 4 + `Stage7ModelTest` 5 + `ModelsScreenRenderTest` 2 + `Stage7DiagnosticsTest` 2）。
- C++ core 97 项通过；Python tools 107 项通过；training 17 项通过；.NET 12 组通过（核心未改）。
- `tools/check_private_data.py`：ok；`tools/model_gate.py`：12 模型，artifact 11 / runtime 10 / benchmark 2 / deployment_ready 0 / experimental 4（未因注册表更新虚增门禁）。
- CI：见 §5（推送后填写实跑结果）。

## 4. 文档漂移修复明细

- `README.md`：状态更新为 v0.7.0-dev，写明自研模型上架模型页与真机阻塞。
- `../status/PROJECT_STATUS.md`：更新时间/版本；模型文件行更新为 10 个可下载清单（含 2 个自研手写模型）。
- `../status/KNOWN_ISSUES.md`：M4（原图文字双向定位）、M6（自动保存/重做）改为已修复；H7 更新模型页下载/导入/切换；新增 S6（自研模型真机推理未验证、Windows 未接入）。
- `docs/USER_GUIDE.md`：第 6b 节 Android 模型页说明修正；新增 6c 节自研手写模型使用方法（前提、下载/本地导入、设为当前模型、许可与实验说明）；修正两条过期 FAQ。
- `../models/MODEL_LICENSE_AUDIT.md`：新增 §5 记录第七阶段个人研究下载渠道与许可边界；`CHANGELOG.md`、`../status/AI_ITERATION_LOG.md`（102–103）同步。

## 5. CI 结果

最终代码提交 `0ae1ff7` 实跑：Core Engine CI #50729343338 success、Windows CI #50729343345 success、Android CI #50729343403 success（含 assembleDebug 与 testDebugUnitTest）。

## 5b. 真机部分（需要用户执行）

按 `STAGE7_DEVICE_GUIDE.md` 操作即可，执行完把各节「回传内容」发回：
- Android：A1 安装 → A2 模型（通用 + 自研手写）→ A3 识别对比 → A4 多页导航 → A5 返回/自动保存 → A6 三种导出 → A7 编辑 → A8 后台/进程恢复 → A9 性能 → A10 截图与诊断日志 → A11 模板回传。
- Windows：W1 运行包 + onnxruntime.dll + 模型 → W2 清单 → W3 回传。
- 可选：真实笔记评估（放入 `private_data/`）、正式签名 secrets。

## 6. 未完成 / 阻塞（与规划一致，如实）

1. Android 真机完整验收（1/2/8/20/50/100 页导航、返回手势、SAF 导出、后台恢复、自研模型下载/导入/推理、启动与单页耗时、峰值内存、电量温度）——无设备/模拟器。
2. Windows 桌面实际验收（安装启动、模型加载、三栏、导出、快捷键、主题）及 Windows 模型页接入自研模型——无 Windows 环境。
3. 真实笔记质量评估（中文/英文/混合/数字标点/公式/版面/低置信度 P/R）——需用户提供笔记与人工核实标注。
4. 识别质量改进（英文多分辨率、数字平衡采样等）——按规划在验收后分批进行。
5. Release APK 签名、安装包、崩溃与错误报告机制——待验收通过后实施（签名需要用户 keystore 环境变量）。

## 7. 下一步

1. 用户安装最新 CI APK，按 `../platforms/ANDROID_DEVICE_ACCEPTANCE.md` 实测（含模型页下载或本机导入自研模型 → 设为当前 → 识别一张手写图）。
2. Windows 环境执行 `../platforms/WINDOWS_DEVICE_ACCEPTANCE.md`。
3. 用户提供真实笔记并授权后，进入 `private_data/` 评估流程（`docs/LOCAL_ANNOTATION.md`）。

## 8. 迭代 105：修复自研模型下载卡 0%（用户真机反馈）

- 现象：真机模型页自研手写模型在线下载进度停在 0%，PP-OCR 通用模型下载正常。
- 根因：通用模型从 ModelScope 国内 CDN 下载；自研权重此前只托管 GitHub Release（重定向到 GitHub 资产 CDN），国内网络首字节无法到达，连接保持到超时才报错，界面表现为 0%。
- 修复：
  1. Android CI 构建前把自研中/英权重写入 `apps/android/app/src/main/assets/bundled/<modelId>/`（`.gitignore` 排除，不入库），APK 内置；模型页自研卡片新增「离线安装（APK 内置）」，离线解包后逐文件 SHA-256 校验；保留「改为在线下载并校验」与「从本机导入模型文件」。
  2. `ModelInstaller.downloadResumable` 手动跟随 3xx（上限 6 跳）、带 UA/Accept、读超时 60s；HTTP 403/404 提示改用离线安装/本机导入；进度回调按整数百分比去重。
  3. `BundledModelInstallTest`（Robolectric，1 项）验证离线安装两文件并落盘；本地全套 Android 测试 14 项通过。
- 待用户：安装最新 Android CI APK，在模型页点「离线安装（APK 内置）」复测。

## 9. 迭代 106：固定 Android 签名（解决每次安装都要卸载）

- 原因：此前 CI 的 debug APK 使用构建机每次随机生成的 debug keystore，release 未配置 secrets 时无签名/不固定，导致新包签名与旧包不同，`adb install -r` 或点击安装必须卸载旧版。
- 做法：生成个人研究用密钥库 `apps/android/keystore/ocrpro-personal.jks` 并随仓库提供（PKCS12，别名 `ocrpro`，RSA 2048，有效期至 2056-12-14，证书 SHA-256 `9ee27d4f92e71170604ed9be24a37ee0a4aaa9fed010f171d10d1eac7ca07d97`），`build.gradle.kts` 的 debug 与 release 默认均使用它；`OCRPRO_KEYSTORE*` 环境变量仍可覆盖。
- 验证：本地 `assembleDebug` 与 `assembleRelease` 成功，`apksigner verify --print-certs` 两 APK 证书 SHA-256 一致。
- 使用提示：旧安装需最后一次卸载 → 之后所有 CI 构建可覆盖安装；若未来配置私有发布 secrets 会再次切换签名（再卸载一次）；该密钥仅限个人研究构建，不应作为公开商店发布密钥。

