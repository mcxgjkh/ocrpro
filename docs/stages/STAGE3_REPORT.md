# 第三阶段阶段报告（STAGE3_REPORT）

更新时间：2026-12-19 · 代码版本：v0.3.0-dev · 基线提交 `f242b7b` → 本轮末提交见 `git log`
依据文档：`第三阶段规划.md`（任务 0–11 与 12 条结束条件）

本报告只记录已在本地仓库/测试中验证的事实；无真实 GPU/真机/人工标注支撑的项目明确标为阻塞，不做推断。

## 1. 本轮迭代（61–75）一览

| 迭代 | 主题 | 关键产出 |
| --- | --- | --- |
| 61 | 任务 0 + P0 | 文档一致性核对；错误不得伪装为空结果（调用级 `DetectResult`）；DirectML.dll 版本门禁（≥1.13，实测 1.15.4）/WinML 枚举；多页并发 `process_pages` + `--page-threads`；外部 GPU 实测报告与 JSON 入仓（路径脱敏） |
| 62 | 任务 5 脚本 | `scripts/run_windows_benchmark.ps1` 重写：版本/哈希/峰值内存/CPU 时间/显存采样/`-Strict`；PowerShell 7 + 模拟 CLI 实跑验证；4 项静态测试 |
| 63 | 任务 5 OOM | `core::is_out_of_memory_error`；检测 OOM 时输入长边减半重试一次（≥1024）；识别批次失败回退逐条；文档更新 |
| 64 | 任务 4 门禁 | `tools/model_gate.py`：6 态区分 + 7 项 deployment 条件 + 本地哈希 + 证据模板；`../models/MODEL_GATE_REPORT.md`；10 项单测 |
| 65 | 任务 7 前置 | `OnnxSession::run_typed`（float/int64/bool 输入）；真实公式 encoder/decoder 测试 |
| 66 | 任务 7 核心 | C++ `IFormulaRecognizer`/`OnnxFormulaRecognizer`（Pillow 兼容重采样、tokenizer、后处理）；ODM 回填语义；4 项测试 |
| 67 | 任务 7 接口 | CLI `formula`、C ABI `ocrpro_formula_*`/`ocrpro_document_apply_formulas`；2 项 C ABI 测试 |
| 68 | 任务 7 平台 | Android JNI + Kotlin `FormulaService`；Windows P/Invoke + `FormulaRecognizerService` + `ApplyFormulas`；2 组 .NET 测试 |
| 69 | 任务 1 工具 | `tools/annotation_kit.py`（suggest/verify/finalize/validate/manifest）；gitignored 标注目录与 `docs/LOCAL_ANNOTATION.md`；5 项测试 |
| 70 | 任务 7 校验 | 修复灰度四舍五入/截断与 Python 同类问题；真实样本 13 个公式块 C++ 与 Python（修正通道后）13/13 一致 |
| 71 | 任务 3 实验 | 域平衡混合采样（`mixed_train_splits`/`--mix-splits`）+ 实验 6（印刷遗忘 0.3072→0.0005）；1 项训练单测 |
| 72 | 任务 9 导出 | 文本 PDF Image 块裁剪图 XObject 嵌入、`--image-root`；OTF(CFF) 安全回退验证；1 项测试 |
| 73 | 任务 0 同步 | README / PROJECT_STATUS / USER_GUIDE 全面对齐代码与实测数据 |
| 74 | 任务 5 诊断 | ORT `log_severity_level`/`profile_prefix`（EnableProfiling + SessionEndProfiling）；CLI `--ort-log-level/--ort-profile`；1 项 env-gated 测试 |
| 75 | 本报告 | `STAGE3_REPORT.md` |

## 2. 测试与实测状态

| 套件 | 结果 |
| --- | --- |
| C++ 单测（`./build/ocrpro_core_tests`） | **97 项通过**（含 env-gated 真实模型：OCR 引擎、公式 encoder/decoder、profiling 落盘） |
| Python 工具单测（`tools/tests`） | **73 项通过** |
| 训练工程单测（`training/tests`） | **10 项通过** |
| .NET 核心测试（`OCRPro.Core.Tests`） | **12 组通过**（Linux，`LD_LIBRARY_PATH=build:/tmp/ort/lib`） |
| 真实样本 8 页基线（`user_provided` 参考，未核实） | v6 small CER 0.2038 / 拉丁 WER 0.2707（未变；不是正式准确率） |
| 多页并发（真实 8 页，CPU） | 1/2/4 线程 10.54/11.81/8.96 s、峰值 RSS 583/972/1755 MB，文本逐节点一致 |
| 公式真实样本一致性 | 6 页 13 个 Formula 块：C++ 13/13 输出非空，与修正通道后的 Python 参考 13/13 逐字符一致（无公式准确率声明） |
| 训练实验（仅合成数据） | 域平衡混合：seen 0.0799 / unseen 0.4188 / print 0.0005（对照单域 0.0663/0.4177/0.3072） |
| 模型门禁 | artifact 9 / runtime 8 / benchmark 0 / deployment_ready 0 / production 0 / experimental 2 |
| Windows GPU（外部 RTX 2060 6GB 实测，用户提供） | CPU 8 页 7.414 s；DirectML 9.978 s（需 DirectML.dll 1.15.4）；CUDA 138.123 s（与 CPU 一致但性能异常）；TensorRT/OpenVINO 不可用，回退验证通过 |

## 3. 第三阶段结束条件对照（12 条）

| # | 条件 | 状态 | 证据 / 阻塞 |
| --- | --- | --- | --- |
| 1 | 独立核实的真实手写基准集 | 🔴 阻塞 | 工具链 `annotation_kit.py`+`provisional_eval.py` 就绪；缺人工核实标注（需用户本地完成一小批） |
| 2 | 至少一项真实手写数据微调实验 | 🔴 阻塞 | 训练工程与混合策略就绪；无 `verified_human` 标签可训练 |
| 3 | 跨书写者真实手写评估 | 🔴 阻塞 | 合成数据的跨书写者结果（0.4188）已记录；真实数据缺标注 |
| 4 | 中文/英文/混合分项指标 | 🟡 部分 | `user_provided` 分项：zh 0.2186 / en 0.1517（未核实）；无 verified 版本 |
| 5 | 至少一条 Windows GPU 实际推理记录 | ✅ | 外部实测报告+JSON 已入仓（CUDA/DirectML）；性能异常原因未诊断 |
| 6 | Android 真机完整工作流 | 🔴 阻塞 | 代码/JNI/CI 构建就绪；无真机 |
| 7 | 公式识别可从应用运行时调用 | ✅（UI 按钮待接） | C++ 运行时 + CLI + C ABI + JNI + P/Invoke + 双端服务；真机/桌面未运行验证 |
| 8 | 文档结构和导出实际测试 | 🟡 部分 | C++ 导出测试（DOCX 内嵌图/OMML、PDF 图片块、字体子集、OTF 回退）通过；真机/桌面未验收 |
| 9 | 新模型独立验证与版本回滚 | 🟡 部分 | 门禁工具+报告、ModelStore 回滚与模型下载校验已有；无模型达到 `benchmark_verified`/`deployment_ready` |
| 10 | 严重阻塞项有处理结论 | ✅ | 详见 §4；阻塞原因均记录在 TODO/KNOWN_ISSUES/本报告 |
| 11 | 文档与实际代码一致 | ✅ | 迭代 61/73 核对；测试计数与功能表已对齐 |
| 12 | AI 自主迭代日志完整 | ✅ | `../status/AI_ITERATION_LOG.md` 迭代 1–75 |

**结论**：第三阶段当前无法宣布进入正式发布：1/2/3/6 条受限于人工标注与真实设备；5/7/8 有实测/调用链但缺桌面与真机运行验收。

## 4. 阻塞项与所需条件

| 阻塞 | 所需条件（沙箱外） |
| --- | --- |
| 真实手写人工核实基准 | 用户按 `docs/LOCAL_ANNOTATION.md` 用 `annotation_kit.py` + `provisional_eval.py` 对 8 页样本完成一小批逐行/框/版面/公式核实（本地完成，不上传） |
| 真实手写微调/跨书写者评估 | 上述标注（或新增带许可的真实手写数据集）完成后再跑 `training/` |
| Android 真机验收 | 真机 + 安装 APK（CI 构建产物需签名后安装），执行导入→下载模型→离线识别→编辑→导出流程 |
| Windows 桌面验收 | Windows 机器运行 WinUI 应用与打包脚本 |
| CUDA 性能异常诊断 | Windows GPU 机器运行 `--ort-log-level 0`/`--ort-profile` 并用 `run_windows_benchmark.ps1 -Strict` 收集数据 |
| TensorRT / WinML | 安装 TensorRT 10 运行时；WinML provider 需对应 ORT 构建再实测 |
| 公式准确率 | 需要公式 `verified_human` 标注；当前仅证明与 Python 运行时一致 |

## 5. 复现命令

```bash
# C++（仓库根目录）
cmake --build build -j4
LD_LIBRARY_PATH=/tmp/ort/lib OCRPRO_REPO_ROOT=$PWD \
  OCRPRO_ONNXRUNTIME_LIB=/tmp/ort/lib/libonnxruntime.so \
  OCRPRO_TEST_FORMULA_DIR=$PWD/OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 \
  OCRPRO_TEST_REC_MODEL=$PWD/OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4/ch_PP-OCRv4_rec_infer.onnx \
  ./build/ocrpro_core_tests

# Python 工具 / 训练工程
python3 -m unittest discover -s tools/tests
python3 -m unittest discover -s training/tests

# .NET（Linux）
LD_LIBRARY_PATH=$PWD/build:/tmp/ort/lib dotnet run --project apps/windows/tests/OCRPro.Core.Tests

# 模型门禁 / 公式 / 导出
python3 tools/model_gate.py
./build/ocrpro_cli formula doc.json out.json --model-dir OCRProData/Models/Formula/rapid-latex-ocr/0.0.9
./build/ocrpro_cli export out.json out.pdf --image-root pages_dir
```

## 6. 下轮优先事项

1. 用户侧完成一小批本地人工标注 → 生成首批 `verified_human` CER/WER、检测召回、布局与公式准确率。
2. 真实标注 + 现有训练工程做真实数据微调（任务 2/3），按 `model_gate.py` 补齐 `benchmark_verified` 证据。
3. Windows GPU：采集 ORT log/profiler 定位 CUDA 慢因；补 TensorRT 10/WinML 实测；再评估异步流水线与显存监控。
4. 真机/桌面验收（Android 全流程、Windows 安装包与升级/卸载）。
