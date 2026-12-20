# 第五阶段数据集调研（DATASET_SURVEY_STAGE5）

更新时间：2026-12-20 · 依据第五阶段规划 §4 · 完整许可矩阵见 `DATASET_LICENSE_REGISTRY.json`（导出自 `datasets/registry/licenses.yaml`）与 `DATASET_PROVENANCE.json`

## 1. 已接入并使用

| 数据集 | 来源/渠道 | 规模 | 用途 | 许可要点 |
| --- | --- | --- | --- | --- |
| CASIA-HWDB1.1 | NLPR 官方直连（免申请表，2020 起） | 1,172,907 孤立字符 | 字符级预训练 | 学术研究；权重不公开 |
| CASIA-HWDB2.0–2.2 | NLPR 官方直连 | 48,910 文本行 | 中文主训练 | 学术研究；权重不公开 |
| **Teklia/IAM-line** | HF（hf-mirror 镜像，用户指定渠道；官方 FKI 站不可达） | 10,373 行（6,482/976/2,915） | 英文微调 + **英文锁定测试集** | 打包声明 MIT，**底层 IAM 非商业研究许可继续适用**；权重不公开；样本不分发 |

IAM 接入记录：parquet SHA-256 三份均已登记（`DATASET_PROVENANCE.json`）；转换器 `tools/convert_iam.py`；字符表 100% 覆盖（相对 classroom_notes@1.1 零未知字符）；**writer_id 不在 parquet 中**——书写者隔离依赖发布方保留的官方 writer-independent 划分（已明确记录为限制，IAM 侧无法输出按书写者分项指标）。

## 2. 已调研、阻塞于授权（不绕过、不影响其他任务）

| 数据集 | 状态 | 阻塞点 |
| --- | --- | --- |
| SCUT-EPT | 待申请 | 签章申请表 + 1–2 篇论文 + 人工审批 |
| IAM 官方注册 | 不再需要 | 已通过 Teklia 渠道取得行级数据（许可义务不变） |
| DCOH-120K | 待申请 | 申请表 + 论文；在线轨迹数据（非离线图片），CC BY-NC-ND 限制权重发布 |
| CASIA-onDo | 待申请 | 负责人签章；在线轨迹数据 |
| NIST SD19 / EMNIST | 备选 | 单字符数据，仅作字符分类补充实验，不能替代整句数据（规划 §4.2 提示已记录） |
| MathWriting | 待评估 | 在线笔迹为主；CC BY-NC-SA 4.0 与发布方案相容性需书面确认 |
| CROHME | 待评估 | TC11 注册；各年份版本许可需单独核查 |
| DocLayNet | 备选 | 印刷文档为主，与手写课堂笔记分布不同；许可审查后决定 |

## 3. 重复与污染审计

- HWDB 数字书写者命名空间与 IAM（split 型 id）不相交，跨库无同页可能。
- 合并工具 `tools/merge_manifests.py` 拒绝重复 sample_id；HWDB2.0–2.2 合并时书写者重叠审计通过。
- 合成数据（synthetic_handwriting_v1）从未混入真实清单；所有报告分别标注。
- IAM test 划分为**锁定评估集**：训练、模型选择、增强调参全程不接触（首次接触即基线评估 0.9802，见 §STAGE5_TRAINING_REPORT）。

## 4. 用户私有数据接口（§2.3）

- 目录 `private_data/{user_notes,private_eval,private_annotations}/`（gitignored，仅 `.gitkeep` 入库）。
- `tools/check_private_data.py`：扫描 index/pack 工作区文件，任何路径命中 `private_data/` 即报错退出（已接入 CI 前置检查与单测）。
- 流程：收到笔记 → 放入 `private_data/user_notes/` → 仅本地评估（`private_eval/` 出报告，只含统计数据）→ 训练需书面授权。
