# Linux 第五阶段测试报告（LINUX_STAGE5_TEST_REPORT）

更新时间：2026-12-20 · 环境：Ubuntu 24.04 沙箱、5 vCPU、8.2 GiB RAM、无 GPU · 仓库 `e484ddb` 之后迭代

## 1. 自动化测试（本轮实跑，全部有日志）

| 套件 | 结果 |
| --- | --- |
| C++ core tests | 97 tests, 0 failed |
| Python tools tests | 107 tests OK（新增 IAM 转换关联校验、私有数据防护 3 项、错误分析 3 项） |
| Training tests | 17 tests OK（新增 collate 白底填充回归） |
| .NET core tests | All Windows core tests passed（12 组） |
| CI | Core #63 / Python Tools #33 / Training #15 / Android #55 / Windows #53 全绿（e484ddb）；后续提交持续绿 |

## 2. 推理性能（§8.2）

基线（第四阶段 `tools/benchmark_linux_cpu.py`，8 页真实样本、v6 det + v0.2.1 rec，每配置 3 次取中位）：

| ORT 线程 | 中位耗时 | 范围 | 中位峰值 RSS |
| ---: | ---: | --- | ---: |
| 1 | 14.23 s | 14.2–14.2 | 548.4 MB |
| 2 | 9.88 s | 9.56–10.59 | 554.7 MB |
| 4（推荐） | 9.37 s | 9.33–9.45 | 531.9 MB |

- 单页平均（4 线程）：约 1.17 s/页；0.2.1 端到端复跑 9.15 s / 543 MB。
- P95/并发/长时间运行：基准脚本支持 repeats 与矩阵；多任务并发受沙箱 5 vCPU 限制，`--page-threads` 收益有限（CPU 上 ORT 已内部多线程，第四阶段结论一致）。GPU 不存在，未虚构。

## 3. 稳定性测试（§8.3，本轮实跑）

| 场景 | 结果 |
| --- | --- |
| 损坏图片（截断 PNG） | ✅ 明确报错 `failed to load image: …`，进程不崩，退出码 1，不产出结果文件 |
| 不存在的图片路径 | ✅ 同上，退出码 1 |
| 损坏 ONNX 模型 | ✅ ORT Protobuf 解析错误明确上抛（`recognizer init failed: … Protobuf parsing failed`），退出码 1 |
| 4000×3000 大页 | ✅ 6.33 s / 547 MB 正常完成（分块检测生效） |
| 连续 3 次导出 DOCX+PDF | ✅ 全部成功，文件合法 |
| 模型下载中断/推理中断/应用反复开关 | 🔴 属 Android/Windows 端行为，留待真机阶段（§9） |

## 4. 导出回归

见 `../evaluation/EXPORT_REGRESSION_REPORT.md`（DOCX/PDF 校验 ok、黄色标记不泄漏）。

## 5. 模型质量回归（与冻结基线对比）

- HWDB2.x 开发参考集：v0.2.1 = 0.2928（冻结值，本轮未重训中文，无回归问题）。
- IAM 锁定测试集：v0.2.1 基线 0.9802（纯英文域外失败，作为改进起点记录）。
- 中英混合微调实验 `stage5_zh_en_mixed_v1` 运行中（结果出来后回填 `STAGE5_TRAINING_REPORT.md`）。
