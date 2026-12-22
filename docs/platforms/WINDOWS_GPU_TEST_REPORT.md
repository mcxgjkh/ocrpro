# OCR Pro Windows GPU 实测报告

- 测试时间：2026-12-19 21:00–21:42（GMT+8）
- 依据：`第三阶段规划.md` 任务 5（Windows GPU 实测）；项目内 `WINDOWS_GPU_BACKENDS.md`、`scripts/run_windows_benchmark.ps1`
- 约束执行：仅完成实测所必需的操作；未修改任何仓库源码、脚本或文档；其余事项只给分析结论（见第六节）
- 机器可读结果：`OCRPro/benchmarks/results/windows_gpu.json`（完整数据）
- 原始逐次输出与日志：`_gpu_bench/out/runs/*.json`、`_gpu_bench/out/logs/*.log`

---

## 0. 结论摘要（先看这里）

| 项目 | 实测结论 |
| --- | --- |
| 硬件 | NVIDIA GeForce RTX 2060 with Max-Q Design（6144 MiB，计算能力 7.5，WDDM），驱动 591.86（支持 CUDA 13.1），Windows 11 专业版 22631，i7-10870H 8C/16T，15.74 GB RAM |
| CPU 基线 | 8 页 7.414 s（0.927 s/页），单页 2.013 s，28 节点，峰值工作集 238.8–350.0 MB |
| **CUDA** | **可运行**（ORT 1.18.1 GPU 包 + CUDA 11.8 / cuDNN 8.9.5 运行时 DLL）。8 页 batch=1 **138.123 s**（17.265 s/页），batch=8 **73.677 s**（9.210 s/页），单页 **35.229 s**；显存峰值增量 **2.89–3.14 GB**，GPU 利用率峰值 82–84%。**识别结果与 CPU 一致**（文本 0 差异，置信度最大绝对差 5.05e-6，bbox 差 0）。**但比 CPU 慢 10–18 倍，属明显性能异常，原因待诊断** |
| **DirectML** | **可运行，但必须先解决 DirectML 版本问题**：系统自带 `DirectML.dll` 仅 1.8.0，ORT 1.18 DirectML EP 在 Gelu/Resize/LayerNormalization 节点运行失败、**返回 0 个区域且进程退出码仍为 0**（静默错误结果）；在 exe 同目录放置 `DirectML.dll` 1.15.4 后正常。8 页 batch=1 **9.978 s**，batch=8 **10.399 s**，单页 **2.393 s**；**仍慢于 CPU**；结果与 CPU 一致（文本 0 差异，置信度最大差 7.15e-6，bbox 差 0）。`nvidia-smi` 显存增量 0 MB（WDDM 不统计 D3D12/DirectML 分配，显存峰值不可得），GPU 利用率采样 69–79% |
| **TensorRT** | **不可用（未实测 GPU 执行）**：ORT GPU 包自带 `onnxruntime_providers_tensorrt.dll`，但它依赖 TensorRT 10 的 `nvinfer_10.dll` / `nvinfer_plugin_10.dll` / `nvonnxparser_10.dll`，本机及下载的运行时均不含这些库，探测返回 unavailable。安全回退到 CPU 正常（显式警告 + `engine_info.provider=cpu` + `fallback_reason`）；`--no-cpu-fallback` 时退出码 1、不产生结果 |
| **OpenVINO / WinML / XNNPACK / NNAPI** | OpenVINO：测试的 ORT 1.18.1 各发行包均不含 `onnxruntime_providers_openvino.dll`，unavailable；WinML：代码中**未实现**任何 WinML 路径；XNNPACK：本构建不支持；NNAPI：非 Windows 目标，unavailable。回退语义均验证通过 |
| 安全回退 / 禁止回退 | 4 组不可用 provider×runtime 组合：默认模式全部 `rc=0` 且实际 `provider=cpu`、`fallback_reason` 非空、stderr 有 warning；`--no-cpu-fallback` 全部 `rc=1` 且 stderr 明确报错，无静默降级 |
| 规划任务 5 缺口（仅分析） | 异步推理流水线、显存峰值监控、OOM 处理/注入测试、WinML 后端、大型 PDF 端到端耗时均**未实现或未执行**；现有脚本不采集内存/显存/CPU 时间，硬件 VRAM 字段存在 32 位溢出（6 GB 显示为 4.0 GB） |

---

## 1. 项目梳理

### 1.1 项目目标

OCR Pro 是多平台（Android + Windows）本地离线手写笔记识别软件，核心识别引擎与文档模型用 C++20 实现，双平台共享 ODM 文档结构与导出规则：

- 输入：中文/英文/中英混合/公式手写笔记图片与 PDF 扫描件；
- 管线：预处理 → DBNet 文本检测（PP-OCRv4/v5/v6 ONNX）→ CTC 识别（可级联/语言路由/批量）→ 版面分析（XY-cut 或 PP-DocLayoutV3 ONNX）→ 置信度校准与人工复核标记 → ODM 文档；
- 输出/导出：可编辑 DOCX（布局帧/OMML）、文字版 PDF、原稿保真可搜索 PDF；
- 核心原则：本地离线、`original_text` 不可覆盖、未识别公式不编造、未核实标注不计入准确率；
- 当前阶段（v0.3.0-dev，第二阶段末）：C++ 原生 ONNX 识别已接入 CLI/C ABI/JNI/PInvoke；**真实手写 CER/WER 未测**；**Windows GPU 无实测数据（本次补齐）**；Android 仅 CI 构建、无真机验证。

### 1.2 目录与模块

```
OCRPro/
├── engine/          C++20 核心：core/ document/ confidence/ image/ detection/ layout/
│                    pipeline/ language/ pdf_text/ interfaces/ recognition/ capi/ tests/
├── ml/              模型注册表/存储/运行时探测，model_registry.json（10 条模型）
├── exporter/        ZIP、DOCX、PDF（含 TrueType 子集嵌入）
├── apps/cli/        ocrpro_cli.cpp（本次实测入口：backends / recognize / rec-lines / layout / export / info）
├── apps/windows/    .NET 6 OCRPro.Core + WinUI 3 骨架与测试
├── apps/android/    Kotlin + Compose + JNI
├── benchmarks/      ocrpro_bench.cpp；results/ 为基准输出（含本次 windows_gpu.json）
├── training/        训练工程；tools/ Python 评估/校验/合成数据工具与单测
├── scripts/         构建/测试/基准/打包脚本（.sh + .ps1，含 run_windows_benchmark.ps1）
├── testdata/        合成样本（original/，verified_synthetic）、真实用户样本（real/，本地、gitignored）
├── OCRProData/      本地数据：Models/（ONNX 模型）、EvalData/、Fonts/、TrainingRuns/
├── docs/            使用/隐私/部署说明
├── ../architecture/ARCHITECTURE.md / ../status/PROJECT_STATUS.md / ../status/KNOWN_ISSUES.md / WINDOWS_GPU_BACKENDS.md / WINDOWS_BENCHMARK.md ...
```

### 1.3 运行方式（与 GPU 实测相关）

标准构建（需 CMake ≥ 3.20、C++20 编译器、Ninja、zlib）：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/ocrpro_cli backends
./build/ocrpro_cli recognize out.json --det <det.onnx> --rec <rec.onnx> \
  --provider cuda|dml|tensorrt|cpu --batch-size 1|8 [--no-cpu-fallback] <pages...>
```

本项目 Windows 下原有脚本：`scripts/build_engine.ps1`（CMake）、`scripts/run_windows_benchmark.ps1`（调用 `ocrpro_cli recognize` 并按 provider×batch 写 JSON）、`scripts/fetch_onnxruntime.ps1`（只下载 CPU 版 ONNX Runtime 1.18.1）。

本次实测未使用 CMake（本机无），直接用可移植 MinGW-w64 GCC 16.2.0 手工编译 `ocrpro_cli.exe`，编译参数与 `CMakeLists.txt` 的 `ocrpro_core` + `apps/cli/ocrpro_cli.cpp` 一致（`-std=c++20 -O2 -DNDEBUG`，链接 zlib）。

### 1.4 依赖

| 类别 | 依赖 | 本机状态 |
| --- | --- | --- |
| 编译 | C++20 编译器、CMake ≥3.20、Ninja、zlib | 本机全无（Ninja 仅有 Python 包）；用可移植 MSYS2 GCC 16.2 + 其 zlib 放在 `_gpu_bench/toolchain`，**未安装进系统** |
| 推理运行时 | ONNX Runtime 1.18.1 动态库（`OCRPRO_ONNXRUNTIME_LIB` 或 exe 同目录 `onnxruntime.dll`；vendored 头 `ORT_API_VERSION=18`） | 本次下载 CPU / CUDA(TensorRT) / DirectML 三个发行包到 `_gpu_bench/runtime` |
| CUDA 运行时 | CUDA 11.8（cudart/cublas/cublasLt/cufft/curand/cusolver/cusparse）+ cuDNN 8.9.5 | 从 TUNA PyPI 镜像抽 DLL 到 `_gpu_bench/runtime/cuda-bin`，未系统安装 |
| DirectML 运行时 | DirectML.dll（系统 1.8.0 过旧；实测需 1.15.4，放置于 exe 同目录） | 来自 Microsoft.AI.DirectML 1.15.4 NuGet 包 |
| 模型 | `OCRProData/Models/General/ppocrv6-small-onnx/3.10.0/PP-OCRv6_{det,rec}_small.onnx`（另含 v4/v5/v6 tiny/medium、PP-DocLayoutV3、RapidLaTeXOCR） | 已随 OCRProData 提供 |
| 平台 | .NET 6 SDK、Python 3.11+（torch/onnx/onnxruntime/Pillow/pypdf/python-docx）、Android SDK | 本机仅 Java 20 / Node 22 / Python 3.13（WorkBuddy 自带）；本次未涉及 |

### 1.5 GPU 实测相关配置（代码级）

- **ExecutionProvider**（`engine/recognition/gpu_backend.hpp`）：`Cpu, Cuda, TensorRT, OpenVINO, DirectML, Xnnpack, Nnapi`；CLI 字符串别名 `cuda|gpu`、`tensorrt|trt`、`openvino|vino`、`dml|directml`。
- **Backend Manager**（`gpu_backend.cpp`）：
  - `probe_all()`：逐个构造 `OrtSessionOptions` 并尝试 append；成功即 available 并保留 ORT 原始错误；
  - CUDA：`SessionOptionsAppendExecutionProvider_CUDA({device_id=0})`；
  - TensorRT：`SessionOptionsAppendExecutionProvider_TensorRT({device_id=0, trt_fp16_enable=0})`（FP16 默认关闭）；
  - OpenVINO：`device_type="GPU_FP32"`；
  - DirectML：从已加载 `onnxruntime.dll` 动态取符号 `OrtSessionOptionsAppendExecutionProvider_DML(options, 0)`；
  - XNNPACK / NNAPI：通用 `SessionOptionsAppendExecutionProvider(options, "XNNPACK"/"NNAPI", ...)`。
- **Session 创建与回退**（`onnx_runtime.cpp`）：`OnnxSessionConfig{provider, allow_cpu_fallback, threads, disable_cpu_mem_arena, disable_mem_pattern, warmup, warmup_shape}`。
  - append 失败且允许回退 → 改用 CPU 并记录 `provider_fallback_reason`；
  - append 成功但 `CreateSession` 失败且允许回退 → 用 CPU 重建并记录原因；
  - `allow_cpu_fallback=false`（CLI `--no-cpu-fallback`）→ 直接返回失败；
  - 预热 `warmup=true` 默认开启：det 用 `{1,3,640,640}`、rec 用 `{1,3,48,320}` 跑一次哑推理（仅单输入模型）；本次每个 CLI 进程默认执行。
- **实际 provider 记录**：写入 ODM `engine_info.provider` / `engine_info.backend`（如 `onnxruntime:cuda`）、`engine_info.fallback_reason`，CLI stdout 打印 `provider=` 与 `recognizer_backend=`。
- **批量识别**：`PipelineConfig.recognition_batch_size`（CLI `--batch-size`，默认 1）；`OnnxRecognitionEngine::recognize_batch()` 将同页多个文本行裁剪成 `[N,3,48,W]` 一次推理。
- **检测默认参数**：`max_side_len=2048`、`low_memory=true`（禁用 CPU arena/mem pattern）、`thresh=0.3`、`box_thresh=0.5`、`box_expand=0.28`；本次使用默认值，未加载 `--layout` 模型（`layout=geometric`）。

---

## 2. 测试环境

### 2.1 硬件与系统

| 项 | 值 |
| --- | --- |
| OS | Microsoft Windows 11 专业版 10.0.22631（23H2） |
| CPU | Intel Core i7-10870H @ 2.20 GHz，8 核 16 线程 |
| 内存 | 15.74 GB（16,900,710,400 bytes） |
| 独立 GPU | NVIDIA GeForce RTX 2060 with Max-Q Design，6144 MiB（空载可用约 5867–5899 MiB），计算能力 7.5，Bus 00000000:01:00.0，WDDM |
| 显示适配器 | 另有 GameViewer Virtual Display Adapter（驱动 15.6.5.199）、Intel UHD Graphics（驱动 27.20.100.8476） |
| NVIDIA 驱动 | 591.86（CUDA Driver Version 13.1；驱动文件版本 32.0.15.9186） |
| nvcc / CUDA Toolkit | 未安装（`nvcc` 不存在）；CUDA 运行时仅使用抽取的 11.8 DLL |
| DirectML | 系统 `C:\Windows\System32\DirectML.dll` = **1.8.0+220126**；实测改用随程序放置的 **1.15.4+241025** |

### 2.2 软件与运行时

| 组件 | 版本/来源 |
| --- | --- |
| 编译器 | MSYS2 MinGW-w64 GCC 16.2.0（x86_64-posix-seh，msvcrt 目标，便携解压，未装系统） |
| ONNX Runtime | 1.18.1（与仓库 vendored 头 `ORT_API_VERSION=18`、`fetch_onnxruntime.ps1` 一致） |
| ORT 发行包 | CPU-only：`Microsoft.ML.OnnxRuntime 1.18.1`（10.76 MB dll）；CUDA/TensorRT：`Microsoft.ML.OnnxRuntime.Gpu.Windows 1.18.1`（含 providers_cuda 410 MB、providers_tensorrt 0.75 MB）；DirectML：`Microsoft.ML.OnnxRuntime.DirectML 1.18.1`（13.8 MB） |
| CUDA/cuDNN | CUDA 11.8 运行时（cudart/bLAS/cuFFT/cuRAND/cuSOLVER/cuSPARSE）与 cuDNN 8.9.5.29，来自 `nvidia-*-cu11` wheel，仅解压 DLL 到 `_gpu_bench/runtime/cuda-bin` |
| CLI | `_gpu_bench/build/ocrpro_cli.exe`，2,147,920 bytes，SHA-256 `196bec4aea7d32d1e8537d36122c3d12b882b780f21ff244457109a9348a1569`；同目录需 `libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`libz-1.dll`、`libwinpthread-1.dll`（以及 DirectML 路径用的 `DirectML.dll` 1.15.4） |
| 模型 | PP-OCRv6 small：det `PP-OCRv6_det_small.onnx`（9,929,594 B，SHA-256 `090f04ab…`）、rec `PP-OCRv6_rec_small.onnx`（21,234,383 B，SHA-256 `6f327246…`） |

### 2.3 测试数据集

`testdata/original` 的 8 张 **verified_synthetic**（字体渲染，非真实手写）页面：`chinese/zh_notes_01|02.png`、`english/en_notes_01|02.png`、`mixed/mixed_notes_01|02.png`、`formula/formula_notes_01.png`、`complex_layout/layout_two_column.png`（900×620 ×7、1000×560 ×1）；单页场景用 `chinese/zh_notes_01.png`。8 页共 28 个识别节点（3,3,3,3,3,3,4,6）。真实 8 页样本页面位于 `testdata/real/user_mixed_01/pages/page-*.png`（1240×1844 级），本次未纳入 GPU 全矩阵（见第六节）。

### 2.4 流量与落盘说明

本次为准备环境共下载约 **2.05 GB**（全部在 `_gpu_bench/`，未装系统）：GCC 工具链包约 67 MB；ORT 三个发行包 251 MB；Microsoft.AI.DirectML 1.15.4 整包 202 MB（NuGet 包含 Xbox/ARM 变体，实际仅用其中 18 MB 的 `DirectML.dll`，属操作失误）；CUDA/cuDNN 七个 wheel 约 1.6 GB（多数为静态库，仅解压 DLL）。`_gpu_bench` 解压后约 **4.0 GB**。实测后未再下载任何内容。

---

## 3. 执行过程

1. **环境探测**：确认无 gcc/clang/MSVC/cmake/nvcc，WSL 被安全策略禁止（`wsl.exe` 黑名单）；GPU 为 RTX 2060 6GB + 驱动 591.86。
2. **便携工具链**：从 TUNA 镜像下载 MSYS2 `gcc 16.2.0-7` 及 binutils/crt/headers/gcc-libs/isl/gmp/mpfr/mpc/libgcc/libstdc++/cc-libs/winpthreads/zlib/zstd 等包，解压到 `_gpu_bench/toolchain/msys`；从 Git 安装目录补一个 `libwinpthread-1.dll` 到 exe 目录（PowerShell 启动时缺此 DLL 会报 0xC0000135/0xC000007B，bash 下因 PATH 含 `/mingw64/bin` 而掩盖）。
3. **编译 CLI**（`_gpu_bench/build_cli.sh`）：按 `CMakeLists.txt` 的 28 个核心源文件 + `apps/cli/ocrpro_cli.cpp` 以 `g++ -std=c++20 -O2 -DNDEBUG -D_WIN32_WINNT=0x0601 -D_stdcall=__stdcall` 编译，8 并发，链接 `-lz -lws2_32`。`-D_stdcall=__stdcall` 是 MinGW 编译 `third_party/onnxruntime/onnxruntime_c_api.h` 必需（MSVC 的 `_stdcall` 关键字 MinGW 不识别）；未改动仓库源码。
4. **获取 GPU 运行时**：下载 ORT 1.18.1 CPU / GPU(CUDA+TRT) / DirectML 三个 NuGet 包与 CUDA 11.8、cuDNN 8.9.5 的 Windows wheel，抽取 DLL 到 `_gpu_bench/runtime/{ort-cpu,ort-gpu,ort-directml,cuda-bin}`。
5. **Provider 探测**：分别以三个 `OCRPRO_ONNXRUNTIME_LIB` 运行 `ocrpro_cli backends`（结果见 4.1）。
6. **首次尝试与问题定位**：
   - 系统 DirectML 1.8.0 下 `--provider dml` 会话创建成功但检测/识别节点执行报错、输出 0 节点、退出码 0；改用 `DirectML.dll` 1.15.4 放置 exe 同目录后正常；并在 DML 探测中先复现系统 DLL 下的 DML 失败路径。
   - TensorRT：探测确认 `onnxruntime_providers_tensorrt.dll` 无法加载（缺 TensorRT 10 DLL），未再下载 TensorRT（避免继续消耗流量）。
7. **基准矩阵**：
   - 用项目自带 `scripts/run_windows_benchmark.ps1` 做一次样例回归（GPU 运行时，cpu+cuda，各单页，输出 `OCRPro/benchmarks/results/windows_gpu_script_sample.json`），确认脚本可运行、`engine_info` 正确（cpu 2.03 s / cuda 36.02 s，3 节点）。
   - 用外部测试驱动 `_gpu_bench/run_bench.py` 执行完整矩阵（不改仓库脚本）：8 页 × batch{1,8} × {cpu, cuda, dml}（全部 `--no-cpu-fallback` 严格模式）、单页 × 3 provider、4 组不可用 provider 的默认回退与禁止回退验证、CPU/GPU 输出一致性比对；每 20 ms 采样进程工作集/私有提交/CPU 时间，每 ~120 ms 采样 `nvidia-smi` 显存/利用率/计算进程。
   - 结果写入 `OCRPro/benchmarks/results/windows_gpu.json`（基于最终热缓存状态）。
8. **两次完整矩阵观察**：第一次运行 DML 出现冷启动高耗时（8 页 b1 10.60 s、b8 93.70 s），第二次运行 DML 回落到 9.98 s / 10.40 s（见第五节异常）。最终 JSON 采用第二次数据。

---

## 4. 结果数据

### 4.1 Provider 探测（`ocrpro_cli backends`）

| Provider | ort-cpu 运行时 | ort-gpu 运行时 | ort-directml 运行时 |
| --- | --- | --- | --- |
| cpu | available | available | available |
| cuda | unavailable（缺 `onnxruntime_providers_cuda.dll`） | **available** | unavailable（该构建无 CUDA provider） |
| tensorrt | unavailable（缺 provider dll） | unavailable（**`onnxruntime_providers_tensorrt.dll` 存在但加载失败**：依赖 `nvinfer_10.dll` 等缺失，错误码 126） | unavailable |
| openvino | unavailable（缺 provider dll） | unavailable（缺 `onnxruntime_providers_openvino.dll`） | unavailable |
| dml | unavailable（`DirectML provider factory symbol not exported`） | unavailable（运行时未导出 DML 符号） | **available** |
| xnnpack | unavailable（build 不支持） | unavailable（build 不支持） | unavailable（build 不支持） |
| nnapi | unavailable（该 build 支持列表为 OPENVINO/SNPE/XNNPACK/QNN/WEBNN/AZURE） | 同左 | 同左 |

### 4.2 主基准矩阵（PP-OCRv6 small det+rec，8 页 28 节点，单次进程端到端墙钟时间，含进程启动/Session 创建/预热/JSON 导出）

| 场景 | Runtime | Provider（请求→实际） | 耗时 (s) | 秒/页 | 节点 | 峰值工作集 (MB) | 峰值私有提交 (MB) | GPU 显存增量 (MB) | GPU 利用率峰值 | 进程 CPU 时间 (s) | 退出码 |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 8页 batch=1 | ort_cpu | cpu→cpu | **7.414** | 0.927 | 28 | 238.8 | 247.9 | — | — | 44.27 | 0 |
| 8页 batch=1 | ort_cuda | cuda→cuda | **138.123** | 17.265 | 28 | 582.3 | 3938.3 | **2909.0** | 83% | 83.03 | 0 |
| 8页 batch=1 | ort_directml | dml→dml | **9.978** | 1.247 | 28 | 756.5 | 745.8 | 0.0（不可见） | 69% | 1.41 | 0 |
| 8页 batch=8 | ort_cpu | cpu→cpu | **7.676** | 0.960 | 28 | 350.0 | 446.9 | — | — | 50.08 | 0 |
| 8页 batch=8 | ort_cuda | cuda→cuda | **73.677** | 9.210 | 28 | 650.0 | 4237.5 | **3137.0** | 84% | 44.33 | 0 |
| 8页 batch=8 | ort_directml | dml→dml | **10.399** | 1.300 | 28 | 1052.9 | 1042.7 | 0.0（不可见） | 79% | 1.55 | 0 |
| 单页 batch=1 | ort_cpu | cpu→cpu | **2.013** | 2.013 | 3 | 187.1 | 187.9 | — | — | 8.81 | 0 |
| 单页 batch=1 | ort_cuda | cuda→cuda | **35.229** | 35.229 | 3 | 566.3 | 3939.6 | **2891.0** | 82% | 19.72 | 0 |
| 单页 batch=1 | ort_directml | dml→dml | **2.393** | 2.393 | 3 | 723.7 | 713.3 | 0.0（不可见） | 75% | 0.98 | 0 |

说明：
- 8 页 batch=1 与 batch=8 的每页节点数完全一致 `[3,3,3,3,3,3,4,6]`，总 28。
- CUDA 8 页 batch=1 中 `nvidia-smi` 同时采样到 678 次，显存基线 57 MB → 峰值 2966 MB；batch=8 基线 57 MB → 峰值 3194 MB；单页 57 → 2948 MB。
- Windows WDDM 下 `nvidia-smi --query-compute-apps` 对本进程显存返回 `[N/A]`（仅能看到 PID 列表），显存只能按整卡 `memory.used` 峰值减基线估算。
- CPU 进程 CPU 时间 > 墙钟时间是 ORT 多线程（默认 16 逻辑核）累加值。
- 未加载 `--layout` 神经网络模型（layout=geometric），CUDA/DML 仅覆盖 det DBNet 与 rec CRNN 两个 Session。

### 4.3 CPU/GPU 识别一致性（8 页 batch=1，`--no-cpu-fallback`，对比 CPU 基线 28 节点）

| Provider | 节点数 | 文本完全一致 | 文本差异数 | 置信度最大绝对差 | bbox 最大绝对差 | 记录逐字段全等 |
| --- | ---: | --- | ---: | ---: | ---: | --- |
| cuda | 28 | 是 | 0 | 5.05e-06 | 0.0 | 否（仅置信度浮点尾差） |
| dml | 28 | 是 | 0 | 7.15e-06 | 0.0 | 否（仅置信度浮点尾差） |

结论：两条 GPU 路径的文本、节点顺序、框坐标与 CPU 完全一致；置信度差异在 1e-5 量级以内，不改变阈值分级结论。

### 4.4 安全回退 / 禁止回退验证（单页，3 节点）

| 请求 provider | Runtime | 默认模式（允许回退） | `--no-cpu-fallback` |
| --- | --- | --- | --- |
| tensorrt | ort_cuda | rc=0，provider=cpu，nodes=3，`fallback_reason` 含 `requested provider tensorrt unavailable: ... LoadLibrary failed with error 126 ... onnxruntime_providers_tensorrt.dll`，stderr 有 `warning:` | rc=1，无输出文件，stderr：`detector init failed: provider tensorrt unavailable: ...` |
| openvino | ort_cuda | rc=0，provider=cpu，nodes=3，`fallback_reason` 含缺 `onnxruntime_providers_openvino.dll`（error 126） | rc=1，`detector init failed: provider openvino unavailable: ...` |
| dml | ort_cpu | rc=0，provider=cpu，nodes=3，`fallback_reason`=`requested provider dml unavailable: DirectML provider factory symbol not exported by this runtime` | rc=1，`detector init failed: provider dml unavailable: DirectML provider factory symbol not exported by this runtime` |
| cuda | ort_cpu | rc=0，provider=cpu，nodes=3，`fallback_reason` 含缺 `onnxruntime_providers_cuda.dll`（error 126） | rc=1，`detector init failed: provider cuda unavailable: ...` |

结论：默认回退行为符合 `WINDOWS_GPU_BACKENDS.md` §2 的设计；`--no-cpu-fallback` 不会静默降级，且不产出伪造结果。

### 4.5 仓库自带 `run_windows_benchmark.ps1` 验证

命令（GPU 运行时，CPU+CUDA，单页，batch=1，输出另存为 `OCRPro/benchmarks/results/windows_gpu_script_sample.json` 以避免覆盖完整结果）：

- `provider_requested=cpu`：rc=0，2.03 s，3 节点，`engine_info.provider=cpu`
- `provider_requested=cuda`：rc=0，36.02 s，3 节点，`engine_info.provider=cuda`
- 脚本输出 `hardware.cuda=null`（本机无 nvcc）、NVIDIA 显卡 `vram_gb=4.0`（Win32_VideoController.AdapterRAM 32 位溢出，实际 6 GB）。
- 首次以 PowerShell 启动失败（`exit_code=-1073741701`，0xC000007B）原因是我们便携 exe 目录缺 `libwinpthread-1.dll`（Git Bash 下被 PATH 中 `/mingw64/bin` 掩盖），补齐 DLL 后正常；非项目脚本缺陷。

---

## 5. 异常信息与原因分析

### A. 系统 DirectML 1.8.0 导致 DML “成功但空结果”的静默错误（严重，需修复）
- 现象：`--provider dml --no-cpu-fallback` 下 Session 创建成功、stdout 报 `provider=dml recognizer_backend=onnxruntime:dml`、退出码 0，但 `page 0: regions=0 nodes=0`；stderr 出现 3 条 ORT 错误（无错误消息文本）：
  - PP-OCRv6 small：`Non-zero status code returned while running Gelu node. Name:'Gelu' Status Message:`（重复 3 次）
  - PP-OCRv6 tiny：同样 Gelu 失败
  - PP-OCRv4：`Resize node ('p2o.Resize.0')` 与 `LayerNormalization node` 失败，同样 0 区域
- 根因：系统 `C:\Windows\System32\DirectML.dll` 为 1.8.0（2022-01），低于 ORT 1.18.1 DirectML EP 所需版本。将 `Microsoft.AI.DirectML 1.15.4` 的 x64 `DirectML.dll` 放到 `ocrpro_cli.exe` 同目录后，64×64 预热/推理全部正常，0 错误日志。
- 风险：引擎在当前代码下把 `Run` 失败转为空检测结果且不向上报错，CLI 退出码仍为 0；这会让调用方误以为 DML 识别成功（空文档）。属于“静默错误结果”。

### B. CUDA 路径可用但性能严重异常（比 CPU 慢 10–18 倍）
- 证据：8 页 batch=1 138.1 s vs CPU 7.4 s（18.6×）；batch=8 73.7 s vs CPU 7.7 s（9.6×）；单页 35.2 s vs CPU 2.0 s（17.5×）。同期 `nvidia-smi` 显存占用 ~2.9–3.1 GB、GPU 利用率 82–84%，进程 CPU 时间高达 83 s（8 页 b1），说明 GPU 确实在工作但伴随大量 CPU 阻塞/同步开销。
- 可用证据：CUDA 运行时只打两类 warning：`Some nodes were not assigned to the preferred execution providers ...`（无 E 级错误）；batch 从 1 提到 8 总耗时下降 46.6%，而 CPU 几乎无变化（7.41→7.68 s），说明瓶颈主要在“逐区域/逐次推理调用的固定开销”（按 3 节点单页 35.2 s 与 28 节点 138.1 s 差值估算，每次额外推理调用约 2 s 级）。
- 未验证假设（未改代码、未做额外诊断）：ORT 1.18.1 CUDA EP 与本机 CUDA 11.8/cuDNN 8.9.5、Windows WDDM、驱动 591.86 组合下存在 cuDNN 引擎选择/PTX/同步开销，或部分节点落回 CPU 造成频繁拷贝；需要开启 ORT verbose 节点分配日志和 profiler 定位（属于任务 5 后续工作，本次按约束不实施）。
- 影响：当前 CUDA 后端在真实推理上不具备可用性能，不能据此默认启用。

### C. DirectML 首跑冷启动耗时异常与 GPU 绑定不确定性
- 第一次完整矩阵：DML 8 页 b1 = 10.60 s、b8 = **93.70 s**；此前首次探测 DML（`probe_dml_b1`）耗时 **228.46 s** 且 `nvidia-smi` 采样利用率 0%。第二次完整矩阵：b1 = 9.98 s、b8 = 10.40 s，利用率 69–79%。推测首跑包含 DirectML 着色器/算子编译缓存构建（CPU 侧耗时，GPU 空闲），缓存命中后恢复；需进一步验证缓存路径与稳定性。
- DML 运行期间 `nvidia-smi` 显存 `memory.used` 始终 57 MB 无变化（增量 0），`--query-compute-apps` 返回 `[N/A]`：WDDM 不统计 D3D12/DirectML 显存分配，导致 DML 显存峰值缺失；也无法仅凭现有采样确认 DirectML device 0 绑定的是 NVIDIA 还是 Intel UHD/虚拟显示适配器（利用率采样显示 NVIDIA 活跃，但内存无变化）。

### D. TensorRT / OpenVINO / WinML 功能缺口（阻塞项）
- TensorRT：ORT GPU 包内 `onnxruntime_providers_tensorrt.dll` 仅 0.75 MB，依赖 `nvinfer_10.dll`、`nvinfer_plugin_10.dll`、`nvonnxparser_10.dll`（TensorRT 10），本机未安装、下载的包中也无；未追加下载（避免继续消耗流量）。因此 TensorRT GPU 推理**未实测**，仅验证了“不可用探测 + 安全回退”。
- OpenVINO：ORT 1.18.1 官方 Win-x64 包（CPU/GPU/DML）均不带 OpenVINO EP 动态库，`onnxruntime_providers_openvino.dll` 缺失，探测 unavailable。
- WinML：`gpu_backend.hpp` 中根本没有 WinML 枚举/append 分支；任务 5 要求的 WinML 后端**代码未实现**。
- XNNPACK/NNAPI：本构建不支持/非 Windows 目标，探测 unavailable。

### E. 项目脚本与数据采集缺口（与任务 5 要求对照）
- `scripts/run_windows_benchmark.ps1` 现有输出仅含：OS/CPU/核数/GPU 列表/nvidia-smi 摘要（CUDA 字段仅当安装 nvcc 才有值）+ 每组退出码/耗时/节点数/`engine_info`；**不含**模型文件与哈希、ORT/CUDA/cuDNN/DirectML 版本、峰值内存、CPU 时间、显存/利用率、stderr/回退原因，也未传 `--no-cpu-fallback`、无预热/冷热启动区分。
- 脚本一次运行只能绑定一个 `OCRPRO_ONNXRUNTIME_LIB`，无法在单次调用中同时覆盖需要不同 ORT 发行包的 CPU、CUDA、DirectML（本次需两次环境 + 外部 harness 汇总）。
- `Win32_VideoController.AdapterRAM` 溢出：RTX 2060 6 GB 被记为 4.0 GB（脚本 `vram_gb` 字段）；应以 `nvidia-smi` 的 MiB 为准。

### F. 其他记录
- 项目文档与规划任务 0 提到的不一致仍存在（本次未修改）：`README.md` 仍写 v0.2.0-dev 而 `../status/PROJECT_STATUS.md` 为 0.3.0-dev；README 测试数 62 项与 `../stages/STAGE2_REPORT.md` 84 项 C++ 不一致；`../architecture/ARCHITECTURE.md` 的 ODM/检测/版面描述仍偏旧。
- 本次未运行 C++/Python/.NET 单元测试（不属于“完成 GPU 实测所必需”，按用户要求不额外测试）。

---

## 6. 与第三阶段规划任务 5 的逐项对照（仅分析，未实施）

| 任务 5 要求 | 本次状态 | 说明 |
| --- | --- | --- |
| 1 GPU 探测 | ✅ 实测 | 三个运行时下 `backends` 探测结果见 4.1 |
| 2 驱动及运行时检查 | 🟡 部分 | 人工记录了驱动 591.86/CUDA 13.1、DirectML 1.8.0→1.15.4、ORT 1.18.1、CUDA 11.8、cuDNN 8.9.5；**代码无版本检查**，只有符号/append 探测，无法在启动前拦截 DirectML 1.8.0 类不兼容 |
| 3 Execution Provider 注册 | ✅ 实测 | CUDA、DirectML append 成功；TensorRT/OpenVINO append 失败（DLL 缺失）并被正确报告 |
| 4 模型 Session 创建 | ✅ 实测 | det+rec 双 Session 在 cuda/dml 上创建并完成推理；tensorrt 失败 |
| 5 模型预热 | 🟡 间接 | `warmup=true` 默认开启（det 640×640、rec 48×320 哑推理），每次 CLI 都执行；未单独计时/验证对结果无影响（结果与 CPU 一致可佐证不改变输出） |
| 6 批量推理 | ✅ 实测 | batch=1 vs 8：CUDA 138.1→73.7 s（有效）；CPU 7.41→7.68 s、DML 9.98→10.40 s（无收益） |
| 7 异步推理流水线 | ❌ 未实现/未测 | 引擎与 CLI 均为同步逐页/逐块调用，无异步 API |
| 8 显存峰值监控 | 🟡 仅外部 | 项目代码/脚本无显存监控；本次由外部 harness 采样 nvidia-smi：CUDA 增量 2.9–3.1 GB；DML 不可见；WDDM 进程级显存 N/A |
| 9 OOM 处理 | ❌ 未实现/未测 | 无运行中 OOM 重试/降 batch/释放逻辑；仅 Session 创建失败回退；未做 OOM 注入 |
| 10 安全回退 | ✅ 实测 | 4 组不可用 provider：默认回退 CPU 且显式报告；`--no-cpu-fallback` 直接失败（4.4） |
| 11 CPU/GPU 一致性 | ✅ 实测 | CUDA/DML 文本、节点、bbox 与 CPU 一致；置信度差 ≤7.2e-6（4.3） |
| 12 单页和大型 PDF 性能 | 🟡 部分 | 单页（CPU/CUDA/DML）与 8 页合成样本 batch 1/8 已测；**大型 PDF/真实 8 页样本的 GPU 端到端未测**（CLI 不直接读 PDF；真实样本页面在 `testdata/real/user_mixed_01/pages`，单页 CUDA 预计已达 30 s 级、8 页真实样本按当前 CUDA 异常耗时估计将超过 10 分钟，本次未执行） |

后续建议（待你确认后再实施）：修复 DML 静默空结果（Run 失败必须上抛/置错误状态，不输出伪成功）；在 Session 创建前检查 DirectML/驱动/CUDA 版本并给出明确诊断；用 ORT verbose/profiler 定位 CUDA 2 s/次调用级开销；为 `run_windows_benchmark.ps1` 增加模型/版本/内存/CPU/显存/回退字段并将 DML、CUDA 分别绑定运行时的结果合并写入 `benchmarks/results/windows_gpu.json`；实现异步流水线、OOM 降级与显存统计；补齐 TensorRT 10 运行时、WinML 后端与真实 8 页样本 GPU 测试；同步修正任务 0 的文档不一致。

---

## 7. 交付文件与复现入口

| 路径 | 内容 |
| --- | --- |
| `WINDOWS_GPU_TEST_REPORT.md` | 本报告 |
| `OCRPro/benchmarks/results/windows_gpu.json` | 完整机器可读结果（硬件/软件/模型/数据哈希、三次运行时探测、9 组基准、4 组回退验证、CPU/GPU 一致性、限制说明） |
| `OCRPro/benchmarks/results/windows_gpu_script_sample.json` | 项目自带 `scripts/run_windows_benchmark.ps1` 的样例验证输出 |
| `_gpu_bench/build/ocrpro_cli.exe` + 同目录 DLL | 本次编译产物（未进系统 PATH） |
| `_gpu_bench/build_cli.sh`、`_gpu_bench/run_bench.py` | 编译脚本与外部基准驱动（不修改仓库） |
| `_gpu_bench/runtime/`、`_gpu_bench/toolchain/` | 便携运行时与工具链（可整体删除，不影响系统；约占 4 GB） |
| `_gpu_bench/out/runs/*.json`、`_gpu_bench/out/logs/*.log` | 每次运行的 ODM 输出与完整 stdout/stderr 日志 |

复现（bash）：

```bash
# 1) 编译（工具链已在 _gpu_bench/toolchain）
bash _gpu_bench/build_cli.sh
# 2) 探测（示例：CUDA）
PATH="<bench_root>/_gpu_bench/runtime/cuda-bin:$PATH" \
OCRPRO_ONNXRUNTIME_LIB="<bench_root>/_gpu_bench/runtime/ort-gpu/onnxruntime.dll" \
_gpu_bench/build/ocrpro_cli.exe backends
# 3) 完整基准（约 5–8 分钟，结果写 OCRPro/benchmarks/results/windows_gpu.json）
python _gpu_bench/run_bench.py
```
