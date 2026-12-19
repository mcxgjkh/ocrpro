# Windows GPU 推理后端（WINDOWS_GPU_BACKENDS）

对应规划第六部分。本文件区分**已实现**、**已在本机验证**与**必须有硬件才能验证**。

## 1. 后端矩阵

| 后端 | 目标硬件 | 代码路径 | 本仓库验证状态 |
| --- | --- | --- | --- |
| ONNX Runtime CPU | 任意 | `OnnxSessionConfig::provider = Cpu` | ✅ 已实测（Linux x64 CPU，真实 8 页样本） |
| ONNX Runtime CUDA | NVIDIA GPU | `SessionOptionsAppendExecutionProvider_CUDA` | ❌ 无硬件；本机探测为 unavailable |
| ONNX Runtime TensorRT | NVIDIA GPU | `SessionOptionsAppendExecutionProvider_TensorRT`（FP16 默认关闭） | ❌ 无硬件 |
| ONNX Runtime OpenVINO | Intel CPU/GPU/NPU | `SessionOptionsAppendExecutionProvider_OpenVINO`（`GPU_FP32`） | ❌ 无硬件 |
| ONNX Runtime DirectML | Windows GPU（NVIDIA/AMD/Intel） | 动态解析 `OrtSessionOptionsAppendExecutionProvider_DML` 符号 | ❌ 无硬件；本机运行时未导出该符号 |
| XNNPACK | CPU 优化 | 通用 `SessionOptionsAppendExecutionProvider("XNNPACK")` | ❌ 本机构建不支持 |
| NNAPI | Android NPU/GPU | 通用追加（vendored C API 头无专用入口） | ❌ 未验证 |

## 2. Backend Manager 行为（`engine/recognition/gpu_backend.*`）

1. `GpuBackendManager::probe_all()` 逐个尝试把 provider 追加到新的 session options，成功才标记 available，并保留运行时原始错误信息。
2. `OnnxSession::create()` 追加请求的 provider；**追加失败或 session 创建失败时显式回退 CPU**，并把原因写入 `provider_fallback_reason()`。
3. `allow_cpu_fallback = false`（CLI `--no-cpu-fallback`）时直接失败，绝不静默降级。
4. 实际使用的 provider 写入 ODM `engine_info.provider` 与节点 `backend`（如 `onnxruntime:cpu`），UI 与日志据此显示真实运行模式。

## 3. 本机探测输出（2026-12-19，Linux x64，ORT 1.18.1 CPU 构建）

```
cpu        available    always available
cuda       unavailable  Failed to load library libonnxruntime_providers_shared.so
tensorrt   unavailable  Failed to load library libonnxruntime_providers_shared.so
openvino   unavailable  Failed to load library libonnxruntime_providers_shared.so
dml        unavailable  DirectML provider factory symbol not exported by this runtime
xnnpack    unavailable  XNNPACK execution provider is not supported in this build
nnapi      unavailable  Unknown provider name ...
```

## 4. 性能工程（已实现）

- Session 复用：引擎创建一次，多页复用（CLI/C ABI/双端均如此）。
- 模型预热：`OnnxSessionConfig::warmup`（默认开）创建后跑一次哑推理；实测不改变识别结果。
- 批量识别：`IRecognitionEngine::recognize_batch` + `PipelineConfig::recognition_batch_size`（默认 1）。
  - 实测（真实 8 页，v6 small，CPU）：batch=1 10.68 s / 563 MB / CER 0.2038；batch=8 11.91 s / 895 MB / CER 0.2018 → **CPU 上批量不划算，默认关闭**；GPU 上应重新评测后再开。
- 分块检测与接缝拼接、低内存会话（禁用 arena/mem pattern）、长边限幅 2048。
- 多页并行、有界任务队列、显存动态管理：**未实现**（需要 GPU 硬件与 Windows 运行时验证）。

## 5. 在真实 Windows GPU 上验证的步骤

1. 安装带 CUDA/TensorRT 的 ONNX Runtime（或 DirectML 版），放到 `OCRProData/Runtime/onnxruntime.dll`。
2. `ocrpro_cli backends` 确认目标 provider 显示 available。
3. `ocrpro_cli recognize out.json --det ... --rec ... --provider cuda --no-cpu-fallback <pages>`；若失败必须报错而不是回退。
4. 运行 `scripts/run_windows_benchmark.ps1`，把硬件、驱动、CUDA 版本、耗时、内存/显存写入 `benchmarks/results/windows_gpu.json`，并同步到 `WINDOWS_BENCHMARK.md`。
5. 精度必须与 CPU 结果对比（同一 `--det/--rec`、同一批页面），差异超阈值时不得默认启用。

## 6. VLM（PaddleOCR-VL 等）

按规划 4.3 / 6.4：只能作为疑难区域复核候选，必须先验证操作系统、CUDA、驱动、模型文件与服务方式，并分别评估原生 Windows、WSL2、Docker 三条链路；**服务端部署成功不等于原生 Windows GPU 集成成功**。当前未实现。
