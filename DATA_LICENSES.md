# 数据与模型许可（DATA_LICENSES）

更新时间：2026-12-20 · 对应第四阶段规划 §2.1/§2.2

## 1. 项目许可证

- 项目源码以 **AGPL-3.0-only** 发布；根目录 `LICENSE` 为 gnu.org 官方 AGPL-3.0 原文（661 行 / 34,523 字节，未修改正文）。
- AGPL-3.0 允许商业使用但附带源码提供等义务；“纯学术定位”不构成额外非商业限制，不得在保持 AGPL-3.0 名称的同时附加冲突条款。
- 版权与许可声明：根目录 `NOTICE`；第三方组件见 `third_party/README.md`、`LICENSES.md`。

## 2. 公开数据集许可登记（机器可读：`datasets/registry/licenses.yaml`）

| 许可 ID | 数据集 | 版权方 | 学术研究 | 商业 | 申请/注册 | 原始样本再分发 | 转换样本再分发 | 训练权重公开发布 | 依据 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `CASIA-HWDB-ACADEMIC` | CASIA-HWDB1.0–1.2 / 2.0–2.2 | 中科院自动化所（CASIA） | ✅ 免费（仅研究组研究用途） | ❌ 需付费商业许可 | ❌ 2020 起官方说明学术下载无需申请表 | ❌ 未授予 | ❌ 未授予（按默认禁止处理） | ⚠️ **未明确授予 → 暂按不可公开发布处理** | [Application_form](https://nlpr.ia.ac.cn/databases/handwriting/Application_form.html)、[Download](https://nlpr.ia.ac.cn/databases/handwriting/Download.html) |
| `SCUT-EPT-ACADEMIC` | SCUT-EPT | 华南理工大学 DLVC Lab | ✅ 仅非商业研究 | ❌ 需商业许可 | ✅ 需签章申请表 + 1–2 篇近 6 年论文 + 人工审批 | ❌ | ❌ | ⚠️ 未明确 → 暂按不可公开 | [官方发布页](https://github.com/HCIILAB/SCUT-EPT_Dataset_Release) |
| `IAM-ACADEMIC` | IAM Handwriting Database 3.0 | FKI / University of Bern | ✅ 非商业研究 | ❌ | ✅ 官方注册 | ❌ | ❌ | ⚠️ 未明确 → 暂按不可公开 | [官方页](https://fki.tic.heia-fr.ch/databases/iam-handwriting-database) |
| `CASIA-ONDO-ACADEMIC` | CASIA-onDo | 中科院自动化所（CASIA） | ✅（需课题组负责人签章申请） | ❌ | ✅ | ❌（明确禁止任何形式分发） | ❌ | ⚠️ 未明确 → 暂按不可公开 | [官方页](https://nlpr.ia.ac.cn/databases/CASIA-onDo/index.html) |
| `DCOH-120K-CC-BY-NC-ND-4.0` | DCOH-120K | SCUT-DLVCLab | ✅ 仅非商业 | ❌ | ✅ 申请表 + 论文 | ❌（CC BY-NC-ND 4.0） | ❌（NoDerivatives） | ❌ 未获明确授权前不得发布衍生权重 | [官方页](https://github.com/SCUT-DLVCLab/DCOH-120K) |

### 2.1 关键规则

1. **无明确授权即禁止**：凡许可未明确说明模型权重发布权限的数据集，默认按“不可公开发布”处理；需书面确认后才能改为允许。
2. **CASIA-HWDB**：官方条款说明数据经学术协议免费用于研究、商业使用需付费；样本版权归 CASIA；发表需致谢（引用：C.-L. Liu 等，ICDAR 2011）。官方页面（2020 起）说明学术下载无需申请表，但**条款未提及模型权重公开许可** → 任何使用 CASIA 训练的权重标记为 `license_review: weights_not_cleared`，**不放入公开发布版本**，仅本地研究评估。
3. **DCOH-120K / CASIA-onDo**：均为联机轨迹数据（非离线页面图片），且存在 NC/ND 或禁止分发限制；不用于离线 OCR 主训练；其衍生权重不得发布。
4. **数据集原始/转换样本一律不入 Git**：`datasets/download/`、`datasets/raw/`、`datasets/staging/`、`datasets/converted/`、`datasets/verified/`、`datasets/manifests/` 均在 `.gitignore` 中。
5. **用户私人笔记**：仅本地 `testdata/real/`（gitignored）；未经明确训练授权不得自动进入训练集。

## 3. 模型权重许可（与 `LICENSES.md` 互补）

| 模型/来源 | 权重许可 | 是否随仓库分发 | 发布状态 |
| --- | --- | --- | --- |
| `ocrpro-ctc-crnn-synthetic`（自研，合成字体训练） | AGPL-3.0-only（项目自有） | 本地 `OCRProData/`，不入库 | `experimental`，未通过 `benchmark_verified` |
| RapidOCR PP-OCRv4/v5/v6 ONNX | Apache-2.0 | 否（SHA-256 校验下载） | `validated`（`deployment_ready=0`） |
| RapidLaTeXOCR ONNX | MIT | 否 | `validated` |
| PP-DocLayoutV3 ONNX | Apache-2.0 | 否 | `validated` |
| 基于 CASIA-HWDB 训练的模型（本阶段计划） | **未获权重发布许可（待 CASIA 书面确认）** | 否 | 仅本地研究：`local_only` / `license_review: weights_not_cleared` |

## 4. 核查记录

- 2026-12-20：核对 gnu.org AGPL-3.0 原文与 `LICENSE` 完全一致；`datasets/registry/licenses.yaml` 已登记 5 个许可并接入 `tools/dataset_manager.py` 许可门禁（需申请的自动下载一律拒绝）。
- 核查来源为各数据集官方页面（检索/抓取时间 2026-12-20）；官方条款更新时须同步本文件与 YAML。
