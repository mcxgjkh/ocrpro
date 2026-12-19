# Windows 性能基准（WINDOWS_BENCHMARK）

状态：**尚未在 Windows 硬件上实测**（当前开发环境为 Ubuntu 沙箱，无 Windows 主机/GPU）。
GPU 后端实现与验证步骤见 `WINDOWS_GPU_BACKENDS.md`；Windows 基准脚本：`scripts/run_windows_benchmark.ps1`（采集 CPU/GPU 型号、驱动、CUDA 版本、每 provider × batch 的耗时与内存，并写入 `benchmarks/results/windows_gpu.json`）。

## 已具备的工具

- `benchmarks/ocrpro_bench.cpp`：逐页测量预处理耗时、检测耗时、检测召回、峰值内存；输出 JSON。
- `scripts/run_ocr_benchmark.ps1`：Windows 构建后运行 `ocrpro_bench.exe`。
- `tools/benchmark_native.py`：Linux 上按注册表定位模型，测原生 CLI 端到端耗时/RSS/节点数。
- 说明：`ocrpro_bench` 只覆盖预处理与经典检测；**模型推理耗时**用 `tools/benchmark_native.py` 或 `scripts/run_windows_benchmark.ps1` 测量。

## 本机（Linux x64 CPU，非 Windows）参考数据

| 项目 | 数值 |
| --- | --- |
| 真实 8 页，PP-OCRv6 small，batch=1 | 10.68 s（1.34 s/页），峰值 RSS 563 MB |
| 真实 8 页，PP-OCRv6 small，batch=8 | 11.91 s，峰值 RSS 895 MB |
| 真实 8 页，PP-OCRv6 tiny | 8.03 s，峰值 RSS 394 MB |
| 预热 | 创建 session 后一次哑推理，不改变识别结果 |

以上为 CPU 数据，**不得代表任何 Windows GPU 设备**。

## 待测矩阵（规划 5.4）

至少三种硬件：

| 类别 | 配置 | 目标 |
| --- | --- | --- |
| CPU-only | 现代 x64，无独立显卡 | 可运行、基线延迟 |
| 集显/一般 GPU | Intel/AMD 核显，Win11 24H2+ | DirectML/OpenVINO/WinML 候选后端 |
| 独立 GPU | NVIDIA（CUDA/TensorRT 候选） | GPU 单页/批量吞吐与显存峰值 |

测试项：CPU 单页、CPU 多页、GPU 单页、GPU 批量、冷启动加载、热启动、高分辨率、大 PDF 总耗时、内存峰值、显存峰值、长稳测试。

## 硬件加速适配计划

- NVIDIA：优先评估 ONNX Runtime CUDA / TensorRT / Paddle GPU；必须检查驱动、CUDA、TensorRT 版本与算子兼容，失败则回退 CPU，不得崩溃。
- Intel：OpenVINO / ONNX Runtime CPU / WinML。
- AMD：Windows ML 及设备实际支持路径；不假设 NVIDIA 后端可用。
- 通用：始终保留 CPU 推理；显存不足自动降 batch 或回退。

## 当前已知的 Windows 侧实测数据（Linux 上间接验证）

- `.NET 6` 核心库通过 P/Invoke 调用共享库完成编辑与导出（Linux 实测，非 Windows 原生 DLL）。
- 经典检测+预处理（Linux x64）：平均 4.83 ms/页，峰值内存 14.0 MB（合成 900×620 样本）。仅作参考，不代替 Windows 实测。

## 执行方式（在 Windows 主机上）

```powershell
scripts\build_engine.ps1
scripts\run_ocr_benchmark.ps1
# 接入模型后：
# dotnet run --project apps\windows\tests\OCRPro.Core.Tests
```
