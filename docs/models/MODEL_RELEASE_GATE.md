# 模型发布门禁（MODEL_RELEASE_GATE）

更新时间：2026-12-20 · 第五阶段 §10

## 1. 状态定义与相互独立性

| 状态 | 含义 | 与其他状态的关系 |
| --- | --- | --- |
| `artifact_verified` | 权重/配置/词表/来源完整且哈希可复核 | 最低门槛 |
| `runtime_verified` | 在目标推理运行时（ORT/C++ 引擎）正常执行 | 依赖 artifact |
| `benchmark_verified` | 通过独立测试集评估且可复现 | 依赖 runtime；**不授予发布权** |
| `deployment_ready` | 导出/加载/运行 + 性能内存达标 + 锁定测试集结果 | 依赖 benchmark；**仍不含发布权** |
| `weights_cleared` | 训练数据许可明确授权该权重公开发布 | **独立维度**，由许可审计决定 |
| `production` | 全部上述 + 平台真机验收 + 人工批准 | 最高 |

关键规则：`deployment_ready` ≠ 可公开发布。发布 = `weights_cleared` + `deployment_ready` 同时成立。

## 2. 当前门禁状态（tools/model_gate.py 自动报告）

- artifact_verified 10 / runtime_verified 9 / **benchmark_verified 1**（stage4-hwdb2all-svtrlite@0.2.1）/ deployment_ready 0 / production 0 / experimental 3（共 11）。
- 全部 CASIA/IAM 衍生模型：`weights_not_cleared` → 即使指标达标也不进入公开发布。
- `deployment_ready` 前置缺口：锁定测试集（IAM test 已锁定；中文锁定集待建立）、速度/回归证据、跨书写者证据。

## 3. 发布决策流程

1. `tools/model_gate.py` 生成报告 → 人工核对 `MODEL_GATE_REPORT.md`。
2. 权重发布前必须：数据许可书面确认（CASIA/IAM 均需）或改用可发布数据重训。
3. 发布物：模型卡 + 溯源 JSON + ONNX + 词表 + 许可声明（`../datasets/DATA_LICENSES.md`）四件套齐全。
4. 决策记录写入本文件 §4。

## 4. 决策记录

- 2026-12-20：v0.2.1 冻结为第五阶段基线；维持 `weights_not_cleared`，不公开发布；发布条件与缺口如上。
