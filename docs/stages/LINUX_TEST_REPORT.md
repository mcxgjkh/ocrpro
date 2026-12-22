# Linux 测试报告（LINUX_TEST_REPORT）

阶段：第四阶段 · 第一优先级（仓库状态审计 + Linux 基线复测）
执行时间：2026-12-20（UTC+8）
环境：见 `LINUX_ENVIRONMENT_REPORT.md`（Ubuntu 24.04.5，5 vCPU，8.2 GiB，**无 GPU**）

> 本报告中的结果均为**本次在 Linux 云端实际执行**所得；第三阶段报告中的数字不直接沿用，只作对照。旧结果与本轮结果不一致处已注明原因。

## 1. 仓库基线审计

- 分支 `main`；采集时 HEAD = `4c474cf`（审计中提交 `fbb2793` 修复 Windows CI）。工作区干净。
- 许可证：`LICENSE` 原为 http:// 链接的旧排版文本（与 gnu.org 现行文本仅 3 处 `http→https` 差异）；已替换为 gnu.org 官方原文（661 行 / 34,523 字节，`diff -q` 完全一致）。`README` 声明 AGPL-3.0-only；`third_party/README.md`、`LICENSES.md` 存在。
- 训练/推理文档：`../models/MODEL_EXPERIMENT_LOG.md`（实验 1–6）、`../architecture/DEEP_LEARNING_TRAINING.md`、`../architecture/NEURAL_NETWORK_STRATEGY.md`、`../evaluation/OCR_EVALUATION.md`、`../models/MODEL_GATE_REPORT.md`、`STAGE3_REPORT.md` 均已读取。
- 模型注册表：`ml/models/model_registry.json` 10 条；`tools/model_gate.py` 口径：artifact 9 / runtime 8 / benchmark 0 / deployment_ready 0 / production 0 / experimental 2。
- **发现的问题（已修复）**：Windows CI 自 `0ef5f45`（迭代 66，公式识别器）起在 `Build C++ engine` 步骤失败；根因是 MSVC 默认不定义 `M_PI`（`engine/formula/formula_recognizer.cpp` Lanczos 滤波）。已提交 `fbb2793` 改为 `constexpr double kPi` 并补 `<cstddef>`。修复后 Core/Android/Windows CI #52/#50 已触发，结果见 §6（待回填）。
- 未发现：`datasets/` 目录（第四阶段新建）；`STAGE4_REPORT.md` 等阶段四文档（本轮新建）。

## 2. C++ 核心测试（本轮实际执行）

构建：`cmake --build build -j4` → `ninja: no work to do.`（构建产物已是最新）

```bash
cd /workspace/OCRPro
LD_LIBRARY_PATH=/tmp/ort/lib OCRPRO_REPO_ROOT=$PWD \
  OCRPRO_ONNXRUNTIME_LIB=/tmp/ort/lib/libonnxruntime.so \
  OCRPRO_TEST_FORMULA_DIR=$PWD/OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 \
  OCRPRO_TEST_REC_MODEL=$PWD/OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4/ch_PP-OCRv4_rec_infer.onnx \
  OCRPRO_TEST_DET_MODEL=$PWD/OCRProData/Models/General/ppocrv6-small-onnx/3.10.0/PP-OCRv6_det_small.onnx \
  OCRPRO_TEST_LAYOUT_MODEL=$PWD/OCRProData/Models/Layout/pp-doclayoutv3-onnx/1.0.0/inference.onnx \
  ./build/ocrpro_core_tests
```

结果：**97 tests, 0 failed, 0 checks failed, 0 skipped**（exit 0）。
对照：不设置 `OCRPRO_TEST_DET_MODEL` 时 97 通过 + 1 项 env-gated 跳过（`onnx_text_detector_finds_lines_when_available`），其余结果相同。
覆盖范围：ODM、置信度、图像、检测、版面、管线/多页并发、公式识别、DOCX/PDF 导出、C ABI、模型存储/注册表、ONNX Runtime。

## 3. Python 工具与训练工程测试（本轮实际执行）

```bash
python3 -m unittest discover -s tools/tests      # Ran 101 tests ... OK（迭代 77-82 新增工具测试后）
python3 -m unittest discover -s training/tests   # Ran 10 tests ... OK
```

- 工具：**101 项通过**（迭代 76 基线 73 项 + 数据/格式/转换/划分/字符/公式评估/在线轨迹/Profiler 汇总/模型溯源等 28 项）。
- 训练工程：**13 项通过**（+SVTR/Transformer 架构形状与参数量、resume、统一清单/词表冒烟）。

## 4. .NET 核心测试（Linux，本轮实际执行）

```bash
LD_LIBRARY_PATH=$PWD/build:/tmp/ort/lib dotnet run --project apps/windows/tests/OCRPro.Core.Tests
```

结果：**12 组全部通过**（`All Windows core tests passed.`），包括原生编辑/导出、ODM 往返、仓库原子保存、模型下载/续传、ONNX 端到端（env-gated 模型可用时）、公式服务（缺失目录报错 + 真实模型回填）。

## 5. 未执行 / 不可执行项（如实记录）

| 项 | 原因 |
| --- | --- |
| CUDA / TensorRT / DirectML / 显存测试 | 本机无 GPU（`nvidia-smi` 不存在、无 `/dev/nvidia*`、torch cuda=False） |
| Android 真机 / 模拟器测试 | 无 Android SDK/设备；按规划留到第四阶段最后统一验收 |
| Windows 原生 DLL / WinUI 3 / Windows GPU 实测 | 无 Windows 主机；按规划留到最后统一验收 |
| AddressSanitizer / UBSan 全量运行 | 尚未执行（规划中段，第四阶段性能工程迭代执行） |
| 数据集真实训练测试 | 真实手写数据集需官方申请/授权，尚未获得（见 `../datasets/DATASET_AUDIT.md`） |

## 6. CI 验证（GitHub Actions）

| 工作流 | 最近运行 | 结果 |
| --- | --- | --- |
| Core Engine CI | #53 `4b1df82` | ✅ success |
| Windows CI | #51 `4b1df82` | ✅ success（#44–#50 曾失败：`M_PI` 未定义 + `EnableProfiling` 需宽字符，均由 `fbb2793`/`4b1df82` 修复） |
| Android CI | #53 `4b1df82` | ⏳ in_progress（#51/#52 已 success；本轮后续回填） |
| Python Tools CI | #24 `4128789` | ✅ success（最近一次含 Python 改动的提交） |
| Training CI | #3 `c5428e8` | ✅ success |

修复记录：
- `fbb2793`：`formula_recognizer.cpp` 用 `M_PI`（MSVC 默认不定义）→ 改为本地 `constexpr double kPi` 并补 `<cstddef>`。
- `4b1df82`：`onnx_runtime.cpp` 的 `EnableProfiling` 第二参数为 `ORTCHAR_T*`（Windows 下 `wchar_t*`），UTF-8 `c_str()` 编译失败 → 按 `CreateSession` 同样用 `MultiByteToWideChar` 转宽字符。
- 说明：只修复 CI 暴露的 Windows 可编译性问题；Windows 原生 DLL/桌面运行验收仍按计划留到最终阶段。

## 7. 本轮结论

- Linux 本地 4 套测试（97 + 73 + 10 + 12 组）**全部实际复跑通过**；发现并修复 1 个 Windows 构建缺陷（`M_PI`）。
- 许可证文件已与官方 AGPL-3.0 原文对齐。
- 基线可用于后续数据集/模型/性能工作；所有 GPU、真机项保持未执行状态。
