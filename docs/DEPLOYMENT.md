# 部署说明（DEPLOYMENT）

## 1. 模型与运行时

模型**不随安装包分发**，按需下载并做 SHA-256 校验：

```bash
python3 tools/fetch_models.py --model list                     # 查看注册表
python3 tools/fetch_models.py --model ppocrv6-small-onnx       # 直链下载 + 校验 + 激活
python3 tools/fetch_models.py --model pp-doclayoutv3-onnx       # 版面模型
python3 tools/fetch_fonts.py --font wqy-microhei                # PDF 嵌字字体
```

- Windows：把 ONNX Runtime 放到 `OCRProData/Runtime/onnxruntime.dll`（`scripts/fetch_onnxruntime.ps1`）。
- Android：模型下载到应用私有目录；`onnxruntime-android` 随 APK。

## 2. Windows

```powershell
scripts\build_engine.ps1            # C++ 核心 + 共享库
scripts\build_windows.ps1           # WinUI 应用
scripts\package_windows.ps1         # 打包为可分发 zip（含运行时与注册表，不含模型）
scripts\run_windows_benchmark.ps1 -Cli build\Release\ocrpro_cli.exe -Det <det> -Rec <rec> -Images <pages...> -Providers cpu,cuda
```

GPU 后端验证步骤见 `platforms/WINDOWS_GPU_BACKENDS.md`。**在真实 GPU 上必须用 `--no-cpu-fallback` 复测并记录 `engine_info.provider`。**

## 3. Android

```bash
gradle -p apps/android assembleDebug      # 调试 APK
gradle -p apps/android assembleRelease    # 未签名发布包
```

签名通过环境变量注入（仓库内不含任何密钥）：

```bash
export OCRPRO_KEYSTORE=/path/to/keystore.jks
export OCRPRO_KEYSTORE_PASSWORD=...
export OCRPRO_KEY_ALIAS=...
export OCRPRO_KEY_PASSWORD=...
gradle -p apps/android assembleRelease
```

## 4. 回归与回滚

```bash
scripts/run_regression.sh          # C++ 测试 + 真实样本回归 + 错误分类 + 基线比较
scripts/rollback.sh                # 查看最近提交/标签
scripts/rollback.sh --apply <ref>  # 显式回滚（工作区脏时拒绝）
```

## 5. 发布前检查

- [ ] `LICENSES.md` 中所有模型 `license_checked=true`。
- [ ] 目标模型状态为 `deployment_ready`（当前**没有模型满足**，缺人工核实标注）。
- [ ] Windows/Android 目标设备实测报告写入 `platforms/WINDOWS_BENCHMARK.md` / `platforms/ANDROID_BENCHMARK.md`。
- [ ] 导出验收：`tools/validate_exports.py`、`tools/validate_odm.py`。
- [ ] 隐私：确认没有样本或笔记正文进入日志与仓库（`docs/PRIVACY.md`）。
