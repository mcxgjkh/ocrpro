# 模型许可审计（MODEL_LICENSE_AUDIT）

更新时间：2026-12-21 · 第五阶段 §10 + 第七阶段补充 · 与 `../datasets/DATA_LICENSES.md`、`datasets/registry/licenses.yaml` 配套

## 1. 代码与权重的许可边界（核心原则）

- **代码 = AGPL-3.0-only**（仓库 `LICENSE` 为 gnu.org 官方原文）；代码开源义务不延伸到训练数据与模型权重。
- 模型权重的许可由**训练数据许可**决定：凡数据许可未明确授予权重发布权的，一律 `weights_not_cleared`，不公开发布、不放入公开下载地址、不声称 AGPL-3.0。

## 2. 现有模型逐项审计

| 模型 | 训练数据 | 数据许可 | 权重发布 | 状态 |
| --- | --- | --- | --- | --- |
| `stage4-hwdb2all-svtrlite` v0.2.1 | CASIA-HWDB1.1/2.0–2.2 | CASIA-HWDB-ACADEMIC（学术研究；未授权重发布） | ❌ `weights_not_cleared` | `benchmark_verified`，仅本地研究；权重文件不入库 |
| `stage5_zh_en_mixed_v1`（训练中） | CASIA-HWDB + IAM（Teklia 渠道） | 两者均非商业研究 | ❌ `weights_not_cleared` | 实验中；同上约束 |
| `ocrpro-ctc-crnn-synthetic` | 合成字体（OFL-1.1） | OFL 允许衍生 | ✅ 理论可发布（AGPL-3.0 随仓库） | `experimental`（合成域，性能不满足部署） |
| RapidOCR PP-OCRv4/v5/v6、PP-DocLayoutV3 | Apache-2.0 权重 | ✅ 可分发 | 第三方权重，SHA-256 校验下载 |
| RapidLaTeXOCR | MIT | ✅ | 同上 |
| `handwriting-zh-specialized` | 无文件/无许可证 | ❌ | `experimental` 占位，不得使用 |

## 3. 使用渠道审计（第五阶段新增）

- **IAM via Teklia/IAM-line**：官方 FKI 站在本网络不可达；使用用户明确提供的 hf-mirror 渠道取得 HF 公开数据集。该渠道是"可追溯到原始发布者的平台"（规划 §2.1 允许层级）；HF 打包声明 MIT 仅覆盖打包行为，**底层 IAM 数据非商业研究条款继续适用**——已记录于许可登记（`IAM-ACADEMIC-VIA-TEKLIA`），按最严格约束执行（学术研究可用、权重不公开、样本不分发）。
- 未使用任何来源不明网盘/论坛/爬虫数据。

## 4. 模型卡与溯源

`MODEL_PROVENANCE.json`/`MODEL_CARD.md` 包含 license_review 字段（数据许可矩阵 + release_allowed=false + weights_not_cleared）；每次重训自动生成，人工核对后提交。

## 5. 第七阶段补充：自研手写模型个人研究下载渠道（2026-12-21）

- 项目作者（即用户）明确要求把自研中文/英文手写模型放入 Android 模型页供其**个人研究使用**，并确认不按公开发布许可条框限制处理。
- 落地方式：GitHub Release `personal-models-stage7`（prerelease）由作者账号上传 4 个权重文件；注册表登记 `license_checked=true` 并在 `license_notes`/`notes` 中注明「仅限作者个人研究使用，底层 CASIA-HWDB 学术协议 / IAM 非商业许可仍适用，不得再分发或商用」。
- 许可状态不变：两者仍是 `weights_not_cleared`（未获数据方公开发布授权）、`deployment_ready=false`、`experimental`；此 Release 不改变代码 AGPL-3.0 与权重的许可边界，也不构成向第三方的再分发许可。
- 权重文件仍不提交到 git 仓库、不打包进 APK；应用内下载逐文件 SHA-256 校验，支持本地导入。
