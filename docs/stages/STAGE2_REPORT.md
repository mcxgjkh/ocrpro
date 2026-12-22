# 第二阶段总结报告（STAGE2_REPORT）

时间：2026-12-19 · 仓库：<https://github.com/mcxgjkh/ocrpro> · 分支：`main` · 版本：`0.3.0-dev`
范围：第二阶段规划（神经网络与深度学习主线、Windows GPU、AI 自主迭代）P0 → P8。

## 1. 阶段结论

| 阶段 | 状态 | 说明 |
| --- | --- | --- |
| P0 审计与基础修复 | ✅ 完成 | 真实调用路径核实；禁止静默回退传统检测器；GPU Backend Manager；ODM 1.1.0 `engine_info` |
| P1 深度学习识别核心 | ✅ 完成（评估集为合成/未核实参考） | 语言路由 + 分歧降权；分语言评估工具与合成手写风格独立集；整行识别模式 |
| P2 训练与微调系统 | ✅ 完成（真实实验） | 训练工程 + 3 组实验 + ONNX 导出 + C++ 部署验证 + 量化对比 |
| P3 Windows GPU | 🟡 部分 | 后端管理/批量/预热/文档/基准脚本完成；**无 GPU 硬件，无真实 GPU 数据** |
| P4 布局与公式神经网络 | 🟡 部分 | 布局神经网络已接入并实测；**公式仍只在 Python 工具链，未进运行时** |
| P5 Android 轻量化 | 🟡 部分 | 分级/provider/CPU 回退/量化评估完成；**无真机测试** |
| P6 编辑器与导出 | ✅ 完成（仅 CI 构建验证） | 重做、批量确认、自动保存；导出能力此前已完成 |
| P7 自主优化 | ✅ 完成 | 错误分类、样本回归、回滚脚本、训练 CI |
| P8 发布准备 | 🟡 部分 | 许可证清单、部署文档、签名/打包脚本；**无签名安装包与真机兼容性报告** |

## 2. 神经网络主线现状

- 生产路径：DBNet 检测（PP-OCRv4/v5/v6 ONNX）+ CTC 识别 + **PP-DocLayoutV3 神经版面** + 语言路由 + 置信度校准；`ReplayBackend` 仅测试使用；传统检测器必须显式开启。
- 模型注册表 10 条：8 条 `validated`（许可证核查 + SHA-256 + 引擎实测）、2 条 `experimental`。**没有任何模型进入 `deployment_ready`/`production`**，因为缺少人工核实标注的准确率门槛结论。
- 真实 8 页样本（`user_provided` 参考，未独立核实）：v6 small CER **0.2038**、拉丁 WER **0.2707**；分语言 zh 0.2186 / en 0.1517。
- 合成手写风格集（`verified_synthetic`，不代表真实手写）：zh 0.164–0.249、en 0.025–0.045、mixed 0.217–0.281、印刷对照 ≈ 0。

## 3. 真实微调实验（规划硬性要求）

| 实验 | 数据 | 结果 |
| --- | --- | --- |
| 印刷域预训练 | 3000 行印刷体 | `val_print` CER 0.0000；直接用于手写域 CER 0.9483 / 0.9338 |
| 手写风格全模型微调 | 3000 行（训练书写者） | `val_hand_seen` **0.0663**、`val_hand_unseen` **0.4177**、`val_print` 0.3072 |
| 冻结 backbone 对照 | 同上 | 0.1382 / 0.5323 / 0.3957（劣于全模型微调） |
| 导出与部署 | ONNX 9.8 MB | Python↔ORT 最大差 1.3e-05；C++ 引擎输出完全一致 |
| 动态 INT8 | 7.3 MB | CPU 上更慢（14–17 ms/行 vs 4.5–5.8），不采用 |

留出书写者 CER 0.4177 说明合成字体泛化有限，**不得外推为真实手写能力**；模型状态保持 `experimental`。

## 4. 自主迭代记录

- 迭代 52–59 + 修复提交，共 10 次提交全部推送；每轮均实际构建、测试、更新文档。
- 回归：`scripts/run_regression.sh`（真实样本 CER 基线 0.2038）；错误分类：替换 504 / 插入 488 / 删除 369，碎片率 1.46 节点/参考行，英文插入偏多。
- CI：Core / Python Tools / Android / Windows / **新增 Training CI**。

## 5. 测试

- C++ 84 项、Python 54 项、.NET 10 组全部通过；`tools/validate_odm.py`、`tools/validate_exports.py` 通过。
- 训练 CI（GitHub Actions）：训练单测 + 字体 SHA-256 + 小规模冒烟训练 + ONNX 元数据检查，**已 success**。

## 6. 未完成与阻塞（必须如实记录）

1. **真实 GPU 推理无任何数据**：沙箱无 GPU，ORT 为 CPU 构建，CUDA/TensorRT/OpenVINO/DirectML/XNNPACK/NNAPI 全部 unavailable；需在 Windows GPU 机器按 `../platforms/WINDOWS_GPU_BACKENDS.md` 第 5 节实测。
2. **无人工核实标注**：`verified_human` 与框级标注缺失 → 正式 CER/WER、检测召回、版面分类准确率、置信度阈值标定均未完成。
3. **公式模型未进运行时**：仅 `tools/formula_ocr.py`（Python）；C++ 端未实现编码器/解码器推理。
4. **Android 真机 / Windows 桌面未运行验证**：仅 CI 构建通过。
5. **手写专用模型与英文 Transformer 未接入**；VLM 复核未实现。
6. 布局模型在该手写样本上倾向把公式区域判为 text；PDF 图片块仍为占位；CFF/OTF 字体不支持。

## 7. 下一阶段建议

1. 在 Windows GPU 机器执行 `scripts/run_windows_benchmark.ps1`，补齐 GPU 耗时/显存/精度对比。
2. 人工核实 8 页样本（或提供修订版）→ 正式 CER/WER + 检测召回 + 校准阈值标定 → 模型才可进入 `deployment_ready`。
3. Android 真机跑通「导入→识别→编辑→导出」并记录 `../platforms/ANDROID_BENCHMARK.md`。
4. 把公式识别接入 C++ 运行时或明确降级为外部工具调用。
