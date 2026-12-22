# Windows GPU 推理后端（WINDOWS_GPU_BACKENDS）

对应规划第六部分。本文件区分**已实现**、**已在本机验证**与**必须有硬件才能验证**。

## 1. 后端矩阵

| 后端 | 目标硬件 | 代码路径 | 本仓库验证状态 |
| --- | --- | --- | --- |
| ONNX Runtime CPU | 任意 | `OnnxSessionConfig::provider = Cpu` | ✅ 已实测（Linux x64 CPU，真实 8 页样本） |
| ONNX Runtime CUDA | NVIDIA GPU | `SessionOptionsAppendExecutionProvider_CUDA` | 🟡 外部 Windows 实测可运行（结果与 CPU 一致，但性能异常慢，见 §7）；本机无硬件 |
| ONNX Runtime TensorRT | NVIDIA GPU | `SessionOptionsAppendExecutionProvider_TensorRT`（FP16 默认关闭） | 🟡 外部实测 provider 探测 unavailable（缺 TensorRT 10 运行时 DLL）；回退验证通过 |
| ONNX Runtime OpenVINO | Intel CPU/GPU/NPU | `SessionOptionsAppendExecutionProvider_OpenVINO`（`GPU_FP32`） | 🟡 外部实测 unavailable（ORT 发行包不含 provider DLL）；回退验证通过 |
| ONNX Runtime DirectML | Windows GPU（NVIDIA/AMD/Intel） | 动态解析 `OrtSessionOptionsAppendExecutionProvider_DML` 符号；启动前校验 `DirectML.dll` 版本（需 ≥1.13） | 🟡 外部 Windows 实测可运行（需 DirectML ≥1.15.4；系统自带 1.8 会失败，已由版本门禁拦截）；本机运行时未导出该符号 |
| Windows ML（WinML） | Windows GPU/NPU | 通用追加 `SessionOptionsAppendExecutionProvider("WinML")` | 🟡 枚举与探测路径已加入代码；**未在 Windows 实测**（ORT 1.18 构建未注册该 provider） |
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

## 3b. DirectML 版本门禁（迭代 61）

- ORT 1.18.1 DirectML EP 在 Windows 自带 `DirectML.dll` 1.8.0 上**会话创建成功、Run 时节点失败**（Gelu/Resize/LayerNormalization），旧实现会产出 0 区域且退出码 0 的静默错误。
- `append_directml()` 在追加 provider 前读取 `DirectML.dll` 的文件版本（`GetFileVersionInfo`；未加载时先 `LoadLibraryA` 以遵循“exe 同目录优先”搜索顺序）；`<1.13` 直接拒绝并给出明确错误（提示把较新 `DirectML.dll` 放到可执行文件旁）。
- 外部实测：1.15.4 可正常运行；1.8.0 被门禁拦截（配合迭代 61 的检测/识别错误传播，运行期失败也不会再伪装成空结果）。
- 回归：`OnnxTextDetector` 不再保存共享 `last_error`，检测错误通过调用级 `DetectResult.error` 返回，整页检测/识别失败一律抛错。

## 4. 性能工程（已实现）

- Session 复用：引擎创建一次，多页复用（CLI/C ABI/双端均如此）。
- 模型预热：`OnnxSessionConfig::warmup`（默认开）创建后跑一次哑推理；实测不改变识别结果。
- 批量识别：`IRecognitionEngine::recognize_batch` + `PipelineConfig::recognition_batch_size`（默认 1）。
  - 实测（真实 8 页，v6 small，CPU）：batch=1 10.68 s / 563 MB / CER 0.2038；batch=8 11.91 s / 895 MB / CER 0.2018 → **CPU 上批量不划算，默认关闭**；GPU 上应重新评测后再开。
- 分块检测与接缝拼接、低内存会话（禁用 arena/mem pattern）、长边限幅 2048。
- 多页并行（迭代 61）：`pipeline::process_pages` 有界工作线程池 + CLI `--page-threads N`（默认 1），输出顺序与输入一致，首异常向上传播。Linux x64 CPU 实测（真实 8 页，v6 small）：1 线程 10.54 s / 583 MB；2 线程 11.81 s / 972 MB；4 线程 8.96 s / 1755 MB（文本与串行逐节点一致）。CPU 上 ORT 已内部多线程，页面并发收益有限且内存近似线性增长；GPU 场景应结合内存/显存预算再开。
- OOM 处理（迭代 63）：`core::is_out_of_memory_error` 识别 ONNX Runtime/CUDA/DirectML/`bad_alloc` 类错误。
  - 文本检测：`OnnxTextDetector::detect_checked` 遇 OOM 且当前长边上限 >1024 时，将输入长边上限减半重试一次（不低于 1024），仍失败则按错误上抛，不会伪装成空页。
  - 识别：`OnnxRecognitionEngine::recognize_batch` 批量 Run 失败（含 OOM）时已回退为逐条 `recognize()`；逐条仍失败则记录到 `primary_failures`，整页全失败抛错。
  - 仍缺少：进程级显存/内存预算监控、运行时主动释放缓存（`OrtMemoryInfo`/allocator）与自动降 batch 策略。
- 异步推理流水线（后台线程预取/通知）与显存峰值监控：**未实现**，待后续迭代。

## 5. 在真实 Windows GPU 上验证的步骤

1. 安装带 CUDA/TensorRT 的 ONNX Runtime（或 DirectML 版），放到 `OCRProData/Runtime/onnxruntime.dll`。
2. `ocrpro_cli backends` 确认目标 provider 显示 available。
3. `ocrpro_cli recognize out.json --det ... --rec ... --provider cuda --no-cpu-fallback <pages>`；若失败必须报错而不是回退。
4. 运行 `scripts/run_windows_benchmark.ps1`（迭代 62 增强），写入 `benchmarks/results/windows_gpu.json`，并同步到 `WINDOWS_BENCHMARK.md`：

   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\run_windows_benchmark.ps1 \
     -Cli build\Release\ocrpro_cli.exe -Det <det.onnx> -Rec <rec.onnx> \
     -Images <page1.png> <page2.png> -Providers cpu,cuda,dml -BatchSizes 1,8 \
     -Strict -Out benchmarks\results\windows_gpu.json
   ```

   输出包含：
   - `hardware`：OS、CPU 物理/逻辑核、内存、显卡列表、`nvidia_smi`（真实显存总量，规避 `AdapterRAM` 32 位溢出）；
   - `software`：`onnxruntime.dll` / `DirectML.dll`（程序目录与系统目录版本、实际生效版本）/ `nvcuda.dll` 版本与 SHA-256、CUDA Toolkit 版本；
   - `model` / `dataset`：检测/识别模型及各页图片的大小与 SHA-256；
   - `probes.backends`：`ocrpro_cli backends` 的原始输出；
   - `runs[]`：每个 provider×batch 的请求/实际 provider、`engine_info`（detector/recognizer/backend）、`fallback_reason`、`strict`、退出码、耗时与秒/页、页数/节点数、峰值工作集/私有字节、进程 CPU 时间、`nvidia-smi` 整卡显存占用与利用率峰值（DirectML 在 WDDM 下显存不可见）、stdout/stderr 尾部。
   - `-Strict` 对应 `--no-cpu-fallback`；`-PageThreads N` 对应 `--page-threads`。
   - 无 GPU 时脚本照常运行并如实记录 `unavailable`/回退/失败，不伪造 GPU 数据。
   - 说明：本脚本在当前 Linux 沙箱中无 PowerShell 可执行环境，**仅做静态审查、未实机运行**；首次在 Windows 运行时以 `pwsh`/Windows PowerShell 5.1 校验输出 JSON 结构。
5. 精度必须与 CPU 结果对比（同一 `--det/--rec`、同一批页面），差异超阈值时不得默认启用。

## 6. VLM（PaddleOCR-VL 等）

按规划 4.3 / 6.4：只能作为疑难区域复核候选，必须先验证操作系统、CUDA、驱动、模型文件与服务方式，并分别评估原生 Windows、WSL2、Docker 三条链路；**服务端部署成功不等于原生 Windows GPU 集成成功**。当前未实现。

## 6b. 诊断开关：ORT 日志与 Profiler（迭代 74）

- CLI `recognize ... --ort-log-level <0-3>`：设置 ORT 会话日志级别（0=verbose，可看到每个节点的 EP 分配/回退提示；1=info、2=warning、3=error），用于确认 CUDA/DirectML 是否真有节点落回 CPU。
- CLI `recognize ... --ort-profile <prefix>`：对检测与识别会话启用 ORT profiling，会话结束/进程退出时写出 `<prefix>_<时间>.json` 剖析文件（算子级耗时），用于定位外部实测中 CUDA 每调用 ~2 s 级开销的来源。
- 两者仅用于诊断，不改变识别结果；默认关闭（`log_severity_level = -1`、`profile_prefix` 空）。`OnnxSession` 析构时调用 `SessionEndProfiling` 并释放返回缓冲；本地 CPU 单测验证 profile 文件生成（97 项 C++ 测试）。
- 尚未完成：在真实 Windows GPU 机器上采集并分析上述日志/剖析数据（CUDA 性能异常根因仍未确认）。

## 7. 外部 Windows GPU 实测（RTX 2060 6GB / Win11，用户提供）

完整报告见 `WINDOWS_GPU_TEST_REPORT.md`，机器可读数据见 `benchmarks/results/windows_gpu.json`。要点：

| 场景 | 耗时（8 页 / 28 节点） | 峰值内存/显存 | 结论 |
| --- | ---: | --- | --- |
| CPU（i7-10870H） | 7.414 s | 238.8 MB 工作集 | 基线 |
| CUDA（ORT 1.18.1 GPU，CUDA 11.8/cuDNN 8.9.5） | 138.123 s（batch=8 为 73.677 s） | 显存增量 2.89–3.14 GB | 结果与 CPU 一致（文本 0 差，置信度差 ≤5.05e-6），但慢 10–18 倍，**性能异常待诊断** |
| DirectML（DirectML.dll 1.15.4） | 9.978 s（batch=8 为 10.399 s） | 工作集 756.5 MB；WDDM 不统计 DML 显存 | 结果与 CPU 一致（置信度差 ≤7.15e-6）；仍慢于 CPU |
| TensorRT / OpenVINO | — | — | provider 不可用（缺运行时/DLL），默认模式安全回退 CPU、`--no-cpu-fallback` 退出码 1 |

- 系统自带 `DirectML.dll` 1.8.0 导致 DML 运行期节点失败并输出 0 节点（静默错误）→ 已由迭代 61 的版本门禁 + 错误传播修复方向覆盖。
- CPU/GPU 一致性：CUDA 与 DirectML 的节点文本、顺序、bbox 与 CPU 完全一致。
- 未完成（如实记录）：CUDA 性能异常根因诊断、TensorRT 10 运行时补齐、WinML 实测、异步流水线、显存监控与 OOM 降级、真实 8 页样本的 GPU 端到端测试。
