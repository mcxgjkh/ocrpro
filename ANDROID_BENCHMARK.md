# Android 性能基准（ANDROID_BENCHMARK）

状态：用户已在真实 Android 设备运行过 APK（第五阶段），反馈三个界面/导出问题——第六阶段已全部修复（多页 LazyRow/返回栈/SAF 导出，见 `ANDROID_BUGFIX_REPORT.md`）；**新界面的真机性能/内存/温升数据与多尺寸截图尚未采集**（沙箱无设备/模拟器，见 `ANDROID_DEVICE_ACCEPTANCE.md`）。

## 已实现的移动端能力（迭代 57）

- 模型分级（规划 7.1）：Lite = PP-OCRv6 tiny；Standard = PP-OCRv6 small / PP-OCRv5 mobile / PP-OCRv4；模型与 APK 分离、按需下载并 SHA-256 校验（`ModelInstaller`）。
- 执行提供程序：`NativeBridge.engineCreateOnnxEx(det, rec, threads, provider, allowCpuFallback)`；默认 `cpu`，可选 `nnapi` / `xnnpack`；不可用时按 `allowCpuFallback` 显式回退或失败，真实 provider 写入 ODM `engine_info`。
- CPU 回退、低内存会话（禁用 ORT arena/mem pattern）、长边限幅、分块检测、后台 WorkManager 任务均已实现。

## 量化评估（CPU 实测，结论为负）

| 模型 | 大小 | 语言集 CER（zh/en/mixed/印刷） | 结论 |
| --- | --- | --- | --- |
| PP-OCRv6 tiny rec fp32 | 4.49 MB | 0.2531 / 0.0429 / 0.2676 / 0.0015 | 基线 |
| PP-OCRv6 tiny rec 动态 INT8 | 1.24 MB | 1.000 / 1.000 / 0.996 / 1.013 | **不可用**（CTC 输出被破坏） |

- 动态 INT8 量化后的 PP-OCRv6 识别模型在 Python ORT 1.31 可运行但输出完全错误；C++ 引擎所用 ORT 1.18.1 缺少 `ConvInteger` 实现，无法加载。**移动端不得使用该量化产物**；任何量化必须先做精度验证（规划 6.3）。
- 真机性能、内存峰值、NNAPI/XNNPACK 可用性与长时稳定性：**待真机测试**。

## 设计目标（规划第六章）

- 打开应用不长时间卡顿；识别期间 UI 保持响应；
- 批量任务可暂停、取消、恢复；
- 大 PDF 不 OOM；模型加载失败不导致整体不可用；
- 支持 CPU 回退、按需加载、分块处理、内存复用、低内存保护、温度/电量节流。

## 计划测试项

| 项目 | 指标 | 采集方式 |
| --- | --- | --- |
| 冷启动模型加载 | ms | `System.nanoTime()` 包裹首次会话创建 |
| 单页识别 | ms | 中端机（如骁龙 7 系）/低端机各一台 |
| 批量 20 页 | 总耗时、峰值内存 | `Debug.getMemoryInfo` / `dumpsys meminfo` |
| 大 PDF（100 页） | 是否 OOM、分页耗时 | 逐页渲染 + 识别，记录页间 GC |
| 温度/电量节流 | 触发阈值、降速幅度 | 电池温度广播 + 任务调度日志 |
| 推理后端 | CPU vs XNNPACK vs NNAPI | 同一模型同一页对比，记录设备/系统版本 |

## 执行方式

```bash
scripts/build_android.sh        # 需 Android SDK + NDK
# 安装 APK 后通过 adb / Android Studio Profiler 采集
```

CI：`.github/workflows/android-ci.yml` 配置了 `gradle assembleDebug` 与 APK 产物上传，尚未在 GitHub Runner 实际运行。

## 当前可确认的部分

- APK 体积与模型分离策略：模型放在应用私有目录 `files/OCRProData/Models`，不打包进 APK。
- 缓存清理仅清理 `cacheDir`，不动 `filesDir/documents` 与 `filesDir/images`（代码已实现，待真机验证）。
- 未验证：Compose 界面实际编译（需 Android SDK）、JNI 库加载、SHA-256/JSON 桥接在 Android 运行时行为。
