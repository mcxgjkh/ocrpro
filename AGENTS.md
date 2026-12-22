# AGENTS.md — AI 开发代理工作约定

本文件面向在 OCR Pro 仓库中持续迭代的 AI 开发代理（以及人类协作者）。

## 每次迭代前必须读取

1. `docs/status/PROJECT_STATUS.md`：当前阶段、已验证/未验证边界。
2. `docs/status/TODO.md`：按 P0 → P1 → P2 选最高优先级且可执行的任务。
3. `docs/status/KNOWN_ISSUES.md`：避免把已知限制误报为已完成。
4. `docs/status/AI_ITERATION_LOG.md` 最后几条：避免重复劳动。

## 迭代流程（对应规划 14.3）

1. 选择任务 → 检查相关代码 → 修改/新增代码。
2. 构建并运行测试：`scripts/build_engine.sh && scripts/run_unit_tests.sh`。
3. 修改导出/图像/版面时，额外运行基准与导出校验：
   `scripts/run_ocr_benchmark.sh`、`tools/validate_exports.py`。
4. 通过后提交一个独立 commit（message 说明改了什么、验证结果）。
5. 更新 `docs/status/AI_ITERATION_LOG.md`、`CHANGELOG.md`、`docs/status/PROJECT_STATUS.md`、`docs/status/TODO.md`。
6. 若环境缺少工具（Android SDK、Windows、模型文件等），**如实记录为未验证**，不得声称构建/测试通过。

## 硬性红线

- 不得编造测试通过、识别准确率或性能数据；所有数字必须来自实际运行的命令。
- 不得把 `ReplayBackend`（测试夹具）或合成样本结果当成真实模型/真实手写识别成绩。
- 没有核实的标准答案（`reference_status` 不是 `verified*`）不得进入准确率统计。
- 不得上传用户笔记样本；不得在日志中写入正文。
- 默认导出必须清除置信度黄色标记，但保留 `original_highlighter` 真实荧光笔字段。
- 未经许可证核查的模型不得设为可部署（`license_checked` 必须为 true）。

## 构建与测试速查

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ocrpro_core_tests
python3 -m unittest discover -s tools/tests
OCRPRO_LIBRARY_PATH=$PWD/build/libocrpro.so dotnet run --project apps/windows/tests/OCRPro.Core.Tests
./build/ocrpro_bench --testdata testdata --out benchmarks/results/bench_latest.json
```

平台构建（需对应环境）：`scripts/build_android.sh`、`scripts/build_windows.ps1`。

## 代码边界

- `engine/`：纯 C++20，无平台 UI/网络依赖；公开接口稳定，修改需同步测试。
- `ml/`：模型注册表、存储校验、运行时探测；不内嵌未经许可的模型。
- `exporter/`：DOCX/PDF 必须真正可编辑/可搜索；未识别公式只能标记，不得编造。
- `apps/android`、`apps/windows`：平台适配与 UI；通过 C ABI（JNI / P/Invoke）调用核心。
- `testdata/`：原始样本只读；不要覆盖 `references/` 中已核实的标注。
