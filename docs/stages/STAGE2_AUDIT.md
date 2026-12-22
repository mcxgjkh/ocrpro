# 第二阶段 P0 审计报告（STAGE2_AUDIT）

审计时间：2026-12-19 · 审计对象：`main` 分支（第二阶段规划下达时的最新提交 `bff20b6`）
审计方式：实际读取源码、构建、运行测试与 CLI，**不依赖 README 声明**。

## 1. 真实调用路径核实

| 问题 | 结论 | 证据 |
| --- | --- | --- |
| 文字检测是否用神经网络 | 是 | `apps/cli/ocrpro_cli.cpp` 与 `engine/capi/ocrpro_c_api.cpp` 均构造 `OnnxTextDetector`（DBNet，PP-OCRv4/v5/v6 ONNX）并显式传给 `OcrPipeline` |
| 文字识别是否用神经网络 | 是 | 同上路径构造 `OnnxRecognitionEngine`（CTC 贪心解码 + 模型内嵌 `character` 词表） |
| 是否默认使用传统算法 | **审计前存在隐患，已修复** | 修复前 `OcrPipeline` 在未传检测器时静默 `make_shared<ClassicalTextDetector>()`；现改为未显式提供神经网络检测器即抛异常，传统检测器仅在 `PipelineConfig::allow_classical_detector = true` 时可用（单测/基线用） |
| `ReplayBackend` 是否在生产路径 | 否 | 仅 `engine/tests/test_ml.cpp` 使用；`grep` 确认 CLI / C ABI / Android / Windows 均未引用 |
| ONNX Session 是否真实创建 | 是 | `OnnxSession::create` 通过动态加载的 ORT C API `CreateSession`/`CreateSessionW` 真实创建；本机实测 v6 small 8 页识别 271 节点 |
| GPU 是否实现 | **审计前完全没有，已补齐管理器** | 新增 `engine/recognition/gpu_backend.{hpp,cpp}`：EP 探测/追加/回退/记录；`OnnxSession` 支持 provider 请求与 CPU 回退；CLI `backends` 与 `--provider`；C ABI `ocrpro_engine_create_onnx_ex` |
| 模型注册/实验记录 | 部分 | 已有 `ml/models/model_registry.json`（9 条目、7 个许可证已核查）；缺 `../models/MODEL_EXPERIMENT_LOG.md`（第二阶段 P2 补） |

## 2. 现状清单（规划第十八部分第二阶段要求）

### 已完成并测试
- C++ 核心：ODM、版面 XY-cut、置信度校准、预处理/分块/接缝拼接、DOCX/PDF 导出（含 TrueType 子集与 OMML）、PDF 原生文字层解析。
- 原生 ONNX 检测 + 识别（PP-OCRv4/v5/v6），C ABI / JNI / P/Invoke 桥接，Android Room + WorkManager，Windows 模型注册表与文字层导入。
- 测试：C++ 77 项、Python 45 项、.NET 9 组，本机全部通过（见 `../status/TEST_REPORT.md`）。

### 已实现但未在目标平台运行验证
- Android APK、WinUI 3 应用：仅 CI 构建通过，**无真机 / Windows 桌面运行验证**。
- GPU 执行提供程序：本沙箱无 GPU 且 ORT 为 CPU 构建，CUDA/TensorRT/OpenVINO/DirectML 全部探测为 unavailable；**无任何真实 GPU 推理数据**。

### 已有接口但未接通
- 版面理解：目前为几何规则 XY-cut，**未接入布局神经网络**（规划 4.1 要求）。
- 公式：`tools/formula_ocr.py` 为 Python 工具链，未接入 App 运行时。
- VLM 复核：未实现。

### 只有设计没有代码
- 中文/英文手写专用模型微调、训练工程（`training/` 仅有合成数据脚本）。
- 批量推理、异步流水线、显存管理、模型预热（规划 6.3）。
- 自动保存、重做、批量确认等编辑器能力。

### 尚未开始
- 模型状态机（Experimental→Production）、模型实验日志、回归日志。
- 量化（INT8/FP16）评估、Android 分级模型策略、发布打包。

### 被外部依赖阻塞
- 真实 GPU 实测：无 GPU 硬件、无 CUDA/驱动；ORT CPU 构建缺 `libonnxruntime_providers_shared.so`。
- Android 真机、Windows 桌面：沙箱无设备。
- `verified_human` 标注与框级标注：需人工提供。

## 3. 本轮（P0）已执行的修复

1. **禁止静默降级**：`OcrPipeline` 未获神经网络检测器时抛 `std::invalid_argument`；新增 `detector_id()` 与 `fill_engine_info()`。
2. **GPU Backend Manager**：`ExecutionProvider` 枚举（cpu/cuda/tensorrt/openvino/dml/xnnpack/nnapi）、`GpuBackendManager::probe_all()`、`append()`；`OnnxSession` 记录 `active_provider()` 与 `provider_fallback_reason()`，请求的 provider 不可用时显式回退 CPU 并保留原因，`allow_cpu_fallback=false` 时直接失败。
3. **真实后端可追溯**：ODM 升级到 **1.1.0**，新增 `engine_info{detector_id,recognizer_id,backend,provider,fallback_reason}`；识别节点 `backend` 变为 `onnxruntime:<provider>`；1.0.x 文档读入时自动迁移。
4. **CLI / C ABI**：`ocrpro_cli backends`、`recognize --provider <p> [--no-cpu-fallback]`；`ocrpro_engine_create_onnx_ex(det, rec, threads, provider, allow_cpu_fallback)`。
5. **测试**：新增 2 项（管线拒绝静默回退、C ABI 真实后端记录与未知 provider 拒绝），C++ 共 77 项通过。

## 4. 本机后端探测实测输出

```
cpu        available    always available
cuda       unavailable  Failed to load library libonnxruntime_providers_shared.so
tensorrt   unavailable  Failed to load library libonnxruntime_providers_shared.so
openvino   unavailable  Failed to load library libonnxruntime_providers_shared.so
dml        unavailable  DirectML provider factory symbol not exported by this runtime
xnnpack    unavailable  XNNPACK execution provider is not supported in this build
nnapi      unavailable  Unknown provider name ...
```

结论：本沙箱**只能验证 CPU 路径与回退逻辑**；GPU 性能数据必须在有 NVIDIA/Intel/AMD 硬件的 Windows 机器上实测后写入 `../platforms/WINDOWS_BENCHMARK.md`，不得用 CPU 数据代替。

## 5. 后续阶段入口

- P1：语言路由与中英文独立评估集（见 `../architecture/NEURAL_NETWORK_STRATEGY.md`）。
- P2：训练与微调工程（`training/`、`../architecture/DEEP_LEARNING_TRAINING.md`、`../models/MODEL_EXPERIMENT_LOG.md`）。
- P3：Windows GPU 实测与性能优化（`../platforms/WINDOWS_GPU_BACKENDS.md`、`../platforms/WINDOWS_BENCHMARK.md`）。
