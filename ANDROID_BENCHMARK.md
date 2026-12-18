# Android 性能基准（ANDROID_BENCHMARK）

状态：**尚未在 Android 设备/模拟器上实测**（无 Android SDK/NDK/adb/设备）。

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
