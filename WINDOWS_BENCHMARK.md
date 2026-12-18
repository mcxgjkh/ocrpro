# Windows 性能基准（WINDOWS_BENCHMARK）

状态：**尚未在 Windows 硬件上实测**（当前开发环境为 Ubuntu 沙箱，无 Windows 主机/GPU）。

## 已具备的工具

- `benchmarks/ocrpro_bench.cpp`：逐页测量预处理耗时、检测耗时、检测召回、峰值内存；输出 JSON。
- `scripts/run_ocr_benchmark.ps1`：Windows 构建后运行 `ocrpro_bench.exe`。
- 说明：当前基准只覆盖预处理与经典检测（`recognition_backend: null`），**模型推理耗时需接入模型后扩展**。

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
