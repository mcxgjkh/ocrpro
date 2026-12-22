# Linux 环境报告（LINUX_ENVIRONMENT_REPORT）

采集时间：2026-12-20（UTC+8） · 采集方式：在 OCR Pro 仓库根目录直接执行命令（未推断）

## 1. 操作系统与硬件

| 项 | 实测值 |
| --- | --- |
| 发行版 | Ubuntu 24.04.5 LTS（`ID=ubuntu`, `VERSION_ID="24.04"`） |
| 内核 | `Linux 6.6.69-cube.guest.3.3.1.2-gb0027f4cd117`（x86_64） |
| CPU | AMD EPYC 9K65 192-Core Processor（虚拟化 5 vCPU，1 线程/核，1 socket） |
| 内存 | 8.2 GiB 总量，约 6.8 GiB 可用，无 swap |
| 磁盘 | 根分区 overlay 125 GB，已用 2.7 GB，可用 116 GB（3%） |
| GPU | **无**：`nvidia-smi` 不存在、无 `/dev/nvidia*`；torch 2.15.0+cu132 但 `cuda.is_available() == False` |
| NVIDIA 驱动 / CUDA / cuDNN | 不适用（无 GPU） |

> 本环境没有 GPU：所有 CUDA/TensorRT/DirectML/显存相关的 Linux 实测均不可执行，只能完成 CPU 路径、模型训练与 ONNX Runtime CPU 推理验证；不得把无 GPU 写成 GPU 测试通过。

## 2. 工具链与依赖（实测版本）

| 组件 | 版本 / 状态 |
| --- | --- |
| Python | 3.11.1 |
| torch | 2.15.0+cu132（CPU 模式，CUDA 不可用） |
| numpy | 2.3.5 |
| onnx | 1.24.0 |
| onnxruntime（Python） | 1.31.1，可用 providers：AzureExecutionProvider、CPUExecutionProvider |
| Pillow | 12.3.0 |
| pypdf | 6.21.4 |
| python-docx | 1.2.0 |
| rapid_latex_ocr | 已安装（公式工具链） |
| PyYAML | 6.0.3 |
| ONNX Runtime 共享库（C++ CLI/测试用） | 1.18.1（`/tmp/ort/lib/libonnxruntime.so.1.18.1`，CPU 构建） |
| g++ | 13.3.0（Ubuntu 24.04） |
| clang++ | 18.1.3 |
| CMake | 3.28.3（`build/` 为 Ninja + Release，编译器 `/usr/bin/c++`） |
| Ninja | 1.11.1 |
| .NET SDK | 6.0.301 |
| OpenJDK | 20.0（`java -version`），Gradle 9.8.2（系统安装版本） |
| git | 2.43.0 |
| Android SDK / adb / sdkmanager | **未安装**（`ANDROID_HOME`/`ANDROID_SDK_ROOT` 未设置） |
| GitHub CLI (`gh`) | 未使用；通过 GitHub REST API 查询 CI 状态 |

说明：
- GitHub Actions 中 Android 构建使用 Gradle 8.9 + JDK 17 + setup-android；本机 Gradle 9.8.2 与 AGP 8.7.3 的兼容性未验证，Android 构建以 GitHub Actions 结果为准。
- 模型文件位于 gitignored 的 `OCRProData/Models/`（PP-OCRv4/v5/v6、PP-DocLayoutV3、RapidLaTeXOCR 等）；真实样本位于 gitignored 的 `testdata/real/`。

## 3. 仓库状态（采集时）

| 项 | 值 |
| --- | --- |
| 分支 | `main` |
| HEAD（采集时） | `fbb2793`（修复 Windows CI `M_PI` 问题后）；此前基线 `4c474cf` |
| 远端同步 | `origin/main` 与本地一致 |
| 工作区 | 干净（无未提交改动） |
| 许可证 | 根 `LICENSE` 为 gnu.org 官方 AGPL-3.0 原文（661 行，34,523 字节，`diff -q` 一致） |
| GitHub Actions 工作流 | `core-ci.yml`、`android-ci.yml`、`windows-ci.yml`、`python-tools.yml`、`training-ci.yml` |

### 3.1 采集时 CI 状态（GitHub REST API 实测）

| 工作流 | 最近完成的运行 | 结果 | 备注 |
| --- | --- | --- | --- |
| Core Engine CI | #51 `bb1c2d7` | ✅ success | 新提交 `fbb2793` 的 #52 已触发（in_progress） |
| Android CI | #51 `bb1c2d7` | ✅ success | 产物 `ocrpro-apk`（约 73 MB，含 debug 与 unsigned release）；#52 in_progress |
| Python Tools CI | #24 `4128789` | ✅ success | 内容为 Python 工具测试 |
| Training CI | #3 `c5428e8` | ✅ success | 训练工程单测/字体校验/冒烟训练/ONNX 元数据 |
| **Windows CI** | #49 `bb1c2d7`（及 #44–#48） | ❌ **failure** | 失败步骤：`Build C++ engine`；首次失败在 `0ef5f45`（迭代 66 引入 `formula_recognizer.cpp`）。**根因**：MSVC 默认不定义 `M_PI`（需 `_USE_MATH_DEFINES`），公式识别器 Lanczos 滤波使用了 `M_PI`。已于 `fbb2793` 改为本地 `constexpr double kPi` 并补 `<cstddef>`；#50 重新触发，最终状态见 `LINUX_TEST_REPORT.md` |

> 此前阶段报告/README 中“Windows CI 验证通过”的描述对应更早提交（#43 及以前）；第三阶段迭代 66 之后的 Windows CI 实际为失败，本轮审计发现并修复，文档已同步。

## 4. 与第四阶段相关的环境约束

1. **无 GPU**：CUDA/TensorRT/DirectML/GPU 性能与显存优化无法在 Linux 云端执行；CPU 训练（5 核/8 GB）可用但 30 epoch 级实验约 20–25 分钟/次（见第三阶段记录）。
2. **无 Android SDK/真机**：Android 构建仅通过 GitHub Actions；真机验收按规划留到本阶段最后（当前无设备条件）。
3. **无 Windows 主机**：Windows C++ 编译与 .NET 测试由 GitHub Actions 验证；Windows 原生 DLL/WinUI 3 运行验收留到最终阶段。
4. **网络**：可访问 GitHub API、PyPI/ModelScope 等 HTTPS 源；数据集官方申请渠道需要人工注册/授权（见 `../datasets/DATASET_AUDIT.md`）。
