# 交接文档（HANDOFF）

写于 2026-12-20 22:50 · 交接给下一任执行 AI（DeepSeek V4.1 flash）

## 0. 30 秒了解现状

- 仓库：`https://github.com/mcxgjkh/ocrpro`（main 分支，最新 `fbcecd7`，工作区干净，五条 CI 全绿）
- 本地工作副本：`/workspace/OCRPro`（沙箱内，会话休眠会保留）
- **阶段进度**：一~四阶段完成；五阶段（Linux 侧）完成；**剩余 = Android/Windows 真机验收 + 公式/版面人工标注 + 英文模型继续提精度**
- 当前最好模型：
  - 中文手写 `stage4-hwdb2all-svtrlite@0.2.1`：HWDB2.x 官方 test CER **0.2928**（zh 0.2913 / mixed 0.3697）
  - 英文行识别 `stage5-iam-en-svtrlite@0.1.0`：IAM 锁定 test CER **0.374**
  - 两者均 `benchmark_verified`；权重均 `weights_not_cleared`（**CASIA/IAM 数据许可不允许公开发布权重，永远别把权重文件提交入仓或上传发布**）
- 双模型语言路由已定案：zh/en 分开训练，`engine/language/language_router.hpp` 已有路由/级联框架；**中英统一混合训练已实测失败，别再走那条路**（详见 `../stages/STAGE5_TRAINING_REPORT.md`）

## 1. 先读这些文档（按顺序）

| 文档 | 内容 |
| --- | --- |
| `../stages/STAGE5_REPORT.md` | 第五阶段总结（刚完成的一轮） |
| `../stages/STAGE4_AUDIT_REPORT.md` + `../stages/STAGE5_BASELINE.md` + `../models/BASELINE_MODEL_MANIFEST.json` | 冻结基线数值与对比规则（**所有新实验必须与基线同条件对比**） |
| `PROJECT_STATUS.md` / `README.md` | 项目全景与当前计数 |
| `AI_ITERATION_LOG.md` | 迭代 1–93 逐轮记录（看尾部即可） |
| `../models/MODEL_EVALUATION.md` / `../models/TRAINING_EXPERIMENTS.md` | 指标口径（WER 分词规则 `wer-convention-v1`）与全部实验记录 |
| `../models/MODEL_RELEASE_GATE.md` / `../models/MODEL_LICENSE_AUDIT.md` / `../datasets/DATA_LICENSES.md` / `../datasets/DATASET_LICENSE_REGISTRY.json` | 许可与发布门禁（改任何模型状态前必读） |
| `../datasets/DATASET_SURVEY_STAGE5.md` | 数据集来源/许可/阻塞清单 |
| `docs/LOCAL_ANNOTATION.md` | 人工标注工作流（verified_human 才算真值） |
| 第五阶段规划书（用户上传附件） | §9 真机验收清单、§11 四维验收标准 |

## 2. 环境速查（Linux 沙箱，5 vCPU / 8.2 GiB / 无 GPU）

```bash
cd /workspace/OCRPro

# C++ 测试（97 项）
cmake --build build -j4
LD_LIBRARY_PATH=/tmp/ort/lib OCRPRO_REPO_ROOT=$PWD \
OCRPRO_ONNXRUNTIME_LIB=/tmp/ort/lib/libonnxruntime.so \
OCRPRO_TEST_FORMULA_DIR=$PWD/OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 \
OCRPRO_TEST_REC_MODEL=$PWD/OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4/ch_PP-OCRv4_rec_infer.onnx \
./build/ocrpro_core_tests

# Python 工具（107 项）——注意：不要 import numpy/torch 顶层依赖！
python3 -m unittest discover -s tools/tests

# 训练工程（17 项）
python3 -m unittest discover -s training/tests

# .NET（12 组）
LD_LIBRARY_PATH=$PWD/build:/tmp/ort/lib dotnet run --project apps/windows/tests/OCRPro.Core.Tests

# 训练 / 评估 / 门禁 / 基准
python3 -m training.train.train_recognition --config training/configs/recognition/<cfg>.json
python3 -m training.evaluate.evaluate_recognition --checkpoint <best.pt> --splits test \
  --unified-dir <dir> --charset training/datasets/char_sets/classroom_notes_v1.json \
  --out <eval.json> [--predictions-out <preds>]   # 行级预测导出
python3 tools/model_gate.py                        # 刷新 ../models/MODEL_GATE_REPORT.md
python3 tools/benchmark_linux_cpu.py --det <det.onnx> --rec <rec.onnx> --images <pages...>
python3 tools/check_private_data.py                # 私有数据守卫（CI 必须保持通过）

# 推送（token 在 /tmp/.gh_token）
git -c credential.helper='!f() { echo username=x-access-token; printf "password="; cat /tmp/.gh_token; echo; }; f' push -q origin HEAD
```

- 本地大文件（**一律不入库**）：`OCRProData/`（模型/训练产物）、`datasets/{download,raw,staging,converted}`、`testdata/real`、`private_data/`（用户笔记，绝对禁止提交）。
- ORT 1.18.1 动态库在 `/tmp/ort/lib`；公式模型、CASIA 模型已就位。
- 数据清单/哈希：`datasets/registry/*.yaml`；转换器：`tools/convert_casia.py`（GNT/DGRL）、`tools/convert_iam.py`。

## 3. 下一步优先级（照规划顺序做）

1. **英文模型提精度（可立即做）**：错误分析（`../evaluation/ERROR_ANALYSIS_REPORT.md`）表明 o↔a、m↔n 混淆主因是 48px 输入下英文字母太小。方向：多分辨率输入（64/96px 训练）+ 数字类平衡采样（IAM 数字仅 243 字符，错误率 0.92）。改分辨率需同步改 `training/datasets/torch_dataset.py::load_image` 的 target_h 与模型验证（svtr T=3×W/8 公式变化）。
2. **Android 真机验收**（规划 §9.1，阻塞于设备）：清单齐备；APK 用 CI run #55+ 的 `ocrpro-apk` 产物（debug 版）；测试步骤我之前给过用户（安装→下载模型→离线识别→编辑→导出→回传数据）。结果写入 `../platforms/ANDROID_DEVICE_ACCEPTANCE.md`。
3. **Windows 真机验收**（§9.2）：同上，写入 `../platforms/WINDOWS_DEVICE_ACCEPTANCE.md`；CUDA 性能异常（8 页 138s vs CPU 7.4s）用 CLI `--ort-log-level 0 --ort-profile <prefix>` + `tools/ort_profile_summary.py` 在真机上采集分析。
4. **公式/版面人工标注**：工具全就绪（`tools/annotation_kit.py`、`tools/formula_eval.py`、`docs/LOCAL_ANNOTATION.md`），需要用户人工核对一批样本才有 `verified_human` 指标。
5. **中文锁定测试集**：HWDB test 已降级为开发参考集；候选=用户真实笔记（须授权）或未使用的 HWDB2.x 书写者子集。任何 deployment_ready 声明前必须有锁定集结果。

## 4. 踩坑清单（前任的学费，务必读完再动手）

### CI / 构建
- **CI 的 Python 环境只有 pillow/pypdf/python-docx/reportlab/pyyaml，没有 numpy/torch**。`tools/` 与 `tools/tests/` 下新代码**禁止顶层 import numpy**（已踩两次：char_inventory、error_analysis_stage5）。本地模拟验证：`sys.modules['numpy']=types.ModuleType('numpy')` 后跑 discover。已在 `core-ci.yml`/`python-tools.yml` 装 pyyaml。
- MSVC：不定义 `M_PI`（用本地 `constexpr double kPi`）；ORT `EnableProfiling` 第二参数在 Windows 是 `wchar_t*`（`ORTCHAR_T`，需 MultiByteToWideChar，参考 `onnx_runtime.cpp`）。改 C++ 后盯 Windows CI。
- 提交前**不要把 commit 串在测试管道后**：`python3 -m unittest ... | grep -E "OK|FAILED" && git commit` 在 FAILED 时 grep 仍返回 0，会把坏代码提交推送（踩过）。用 `set -e` 或检查 `$?`。

### 数据格式
- DGRL（HWDB2.x）真实文件：格式头是 **"DGR"** + NUL 填充（官方文档写 DGRL）；ASCII 字符标签是 `<ascii>\x00`（剥 NUL 再解码）。
- GNT（HWDB1.x）tag 域固定 2 字节，ASCII 标签同样带 NUL。
- IAM：走 **hf-mirror**（`https://hf-mirror.com/datasets/Teklia/IAM-line/resolve/main/data/{train,validation,test}.parquet`，官方 FKI 站不可达）；parquet 无 writer_id，书写者隔离依赖官方划分；HF 打包声明 MIT 但**底层 IAM 非商业许可继续适用**。
- IAM 行图统一 128px 高，缩到 48px 后 59% 超过宽 640——评估/训练 IAM 必须 `line_max_width: 1024`（1024 覆盖 98.5%）。

### 训练
- **collate 填充值必须是白底（+1.0）**，灰色 0 会在混合宽度 batch 制造人工灰条（已修 + 回归测试 `24b79db`）。
- zh+en 等份额混合训练会灾难性干扰中文（val 0.2878→1.54），别再试 50% 份额；如要再试统一模型，用 ≤20% 英文份额 + lr≤1e-4 + 盯中文 val。
- `TrainConfig` 关键开关：`arch`（crnn/svtr/svtr_lite/transformer_ctc）、`resume_checkpoint`（含 optimizer/scheduler）、`mixed_unified_manifests`（跨数据集域平衡）、`samples_per_epoch`、`augment_train`、`unified_manifest+charset_path`。
- checkpoint 校验：`arch` 与 `num_classes` 不匹配会 raise——改词表必须重建 charset 并重训，不能混 checkpoint。
- 训练用后台 Bash 跑（run_in_background），**stdout 有缓冲，进度看 `OCRProData/TrainingRuns/<exp>/train_log.jsonl`**（每 epoch 一行）。
- CPU 训练耗时参考：svtr_lite@48×480 batch32 ≈ 4 min/epoch(12k 样本)；48×1024 batch24 ≈ 8.5 min/epoch。

### Shell / 沙箱
- **`pkill -f` 的模式含自身命令行字符串会把自己杀掉**（踩过两次）。用方括号技巧：`pkill -f "train_[r]ecognition"`。
- zsh 中 `$var` 不做分词：多行文件名变量展开会粘成一个路径——命令里直接列文件，或用数组。
- 后台训练被杀后可用 `--resume-checkpoint <last.pt>` 续训（4 阶段已实现断点恢复）。
- 磁盘余量 ~90G；数据集全量约 30G。

### 流程纪律
- 用户真实笔记（`private_data/`、`testdata/real/`）**永不入库、永不上传**；`tools/check_private_data.py` 必须保持通过。
- 每轮迭代：改代码 → 编译/测试 → 实测数字 → 更新文档 → 独立 commit → push。**禁止**：伪造测试结果、用模型输出当真值、虚报 GPU/真机数据、降低测试标准、删除失败测试。
- `../models/MODEL_GATE_REPORT.md` / `MODEL_PROVENANCE*.json` 由工具生成后人工核对再提交。
- 用户要求：**过程不输出说明，整个阶段跑完才汇报一次**；API 低并发（防 429 限流，曾因限流中断过一轮）。

## 5. 关键文件地图

```
engine/            C++ 核心（formula/ 公式识别、pipeline/、recognition/、language/ 路由）
training/          训练工程（models/ 四架构、datasets/ 统一清单+增强、train/、export/、evaluate/）
tools/             工具（dataset_manager、convert_casia/iam、char_inventory、error_analysis_stage5、
                   model_gate、build_model_provenance、benchmark_linux_cpu、annotation_kit、check_private_data）
datasets/registry/ 数据许可与数据集注册表（YAML 为准）
ml/models/         模型注册表 + gate_evidence/ + model_gate_report.json
apps/android       Kotlin+Compose+JNI（CI 构建通过，无真机）
apps/windows       .NET Core + WinUI（核心测试通过，无桌面验收）
benchmarks/        性能基准结果（linux_cpu_benchmark.json 等）
STAGE*_REPORT.md   各阶段报告；HANDOFF.md 本文件
```
