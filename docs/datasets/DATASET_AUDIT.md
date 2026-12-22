# 公开手写数据集审计（DATASET_AUDIT）

审计时间：2026-12-20 · 执行环境：Linux 云端（可访问 HTTPS；见 `../stages/LINUX_ENVIRONMENT_REPORT.md`）
审计方法：直接访问各数据集**官方发布页**核对下载方式、条款与文件清单（HEAD 探测大小/可达性），不使用任何非官方镜像、不绕过任何申请/注册流程。

## 1. 结论总表

| 数据集 | 官方来源 | 类型/用途 | 许可与获取方式 | 文件与大小（官方） | 当前决定 |
| --- | --- | --- | --- | --- | --- |
| CASIA-HWDB1.1 | [NLPR 下载页](https://nlpr.ia.ac.cn/databases/handwriting/Download.html) | 离线中文孤立字符（3,755 汉字 + 171 符号；300 书写者） | 学术研究免费；**2020 起官方说明下载无需申请表**；禁止商业使用；样本不得商用；未授权权重发布 | TrainPart1 919,543,940 B；TrainPart2 966,309,492 B；Test 479,659,120 B（zip） | ✅ **已选定接入**：官方直链可达（HEAD 200），正在下载（见 §3） |
| CASIA-HWDB1.2 | 同上 | 离线中文孤立字符（3,319 类，与 1.0 不交；300 书写者） | 同上 | 1.02 GB + 1.01 GB + 523 MB | 备选（解析器兼容 GNT；本轮先接入 1.1） |
| CASIA-HWDB2.0 | 同上 | **离线中文连续手写页面/文本行**（419 书写者，2,092 页，20,495 行，538,868 字） | 同上 | Train 726,855,826 B；Test 179,749,084 B（DGRL） | ✅ **已选定接入**：官方直链可达，正在下载 |
| CASIA-HWDB2.1 | 同上 | 离线连续手写页面（300 书写者，1,500 页，17,292 行，429,553 字） | 同上 | Train 553,925,763 B；Test 139,912,874 B | ✅ 已选定接入（排入下载队列） |
| CASIA-HWDB2.2 | 同上 | 离线连续手写页面（300 书写者，1,499 页，14,443 行，380,993 字） | 同上 | Train 527,868,892 B；Test 131,544,385 B | ✅ 已选定接入（排入下载队列） |
| SCUT-EPT | [HCIILAB 发布页](https://github.com/HCIILAB/SCUT-EPT_Dataset_Release) | 离线教育试卷手写文本行（50,000 行；2,986 考生；40,000 train / 10,000 test） | **仅非商业研究**；须签章申请表 + 1–2 篇近 6 年论文 + 人工审批后邮件发链接/密码 | 申请获批后提供（约 1.08 GB 起） | 🔴 **阻塞**：需人工申请与单位签章，工具不自动申请；无法自行取得 |
| IAM 3.0 | [FKI 官方页](https://fki.tic.heia-fr.ch/databases/iam-handwriting-database) | 离线英文手写句子/表单/文本行 | 官方注册后非商业研究使用；商业需许可 | 官方注册后提供 | 🔴 **阻塞**：需研究者本人在官方注册 |
| CASIA-onDo | [NLPR onDo 页](https://nlpr.ia.ac.cn/databases/CASIA-onDo/index.html) | **联机手写轨迹/文档布局**（非离线图片） | 学术协议；须签章申请表（课题组负责人签名）；禁止以任何形式分发样本 | 获批后给解压密码 | 🔴 **阻塞** + 非离线主训练数据（只作布局/轨迹研究备选） |
| DCOH-120K | [SCUT-DLVCLab 发布页](https://github.com/SCUT-DLVCLab/DCOH-120K) | **联机轨迹**（83,142 中文行 + 39,398 英文行，314 书写者） | 须申请表 + 1–2 篇论文；**CC BY-NC-ND 4.0**（非商业、禁止衍生分发） | 获批后提供 | 🔴 **阻塞** + 权重发布受限（未明确授权前不得发布衍生权重），不作离线主训练集 |

## 2. CASIA-HWDB 官方条款要点（逐条核对）

来源：<https://nlpr.ia.ac.cn/databases/handwriting/Application_form.html>（2026-12-20 获取，UTF-16 页面解码后核对）：

- “released for academic research free of cost under an agreement. From 2020, application form is not required for downloading the datasets for academic research. All data can be downloaded at the page Data Download.”
- “Commercial use of the databases is subject to charge.”
- “All samples in the databases under this agreement can only be used by the group of the named applicant and can only be used for research purpose. No samples can be used for any commercial purpose. The Institute of Automation, CASIA retains the copyright of all sample data in the databases.”
- 发表需致谢并引用：C.-L. Liu, F. Yin, D.-H. Wang, Q.-F. Wang, *CASIA online and offline Chinese handwriting databases*, ICDAR 2011, pp. 37–41.
- **模型权重发布**：条款未授予公开发布训练所得权重的许可 → 按规划 §2.2“未明确按不可公开发布处理”。本阶段基于 CASIA 的模型只作本地研究评估（`model_weights_public_release: not_granted_pending_confirmation`），不放入公开发布版本，除非取得 CASIA 书面确认。

## 3. 官方文件清单与下载探测（2026-12-20 实测）

- 下载基址：`https://nlpr.ia.ac.cn/databases/Download/Offline/{CharData,TextlineData}/<file>`（由官方 Download.html 相对链接解析）。
- HTTPS HEAD 实测：上述 16 个 GNT/DGRL zip 全部 **HTTP 200**；例如 `HWDB2.0Test.zip` 179,749,084 B、`Gnt1.1Test.zip` 479,659,120 B。
- 速度探测：单连接约 0.5 MB/s，3 路分段并发约 1.4 MB/s；`dataset_manager.py fetch --workers 3` 正在后台从官方源下载：
  1. `casia-hwdb2.0`（Train + Test，906,604,910 B）
  2. `casia-hwdb2.1`（Train + Test，693,838,637 B）
  3. `casia-hwdb2.2`（Train + Test，659,413,277 B）
  4. `casia-hwdb1.1`（TrainPart1 + Part2 + Test，2,365,512,552 B）
- 合计约 4.63 GB；`datasets/download/` 与 `datasets/raw/` 均为 gitignored；下载完成后的实测字节数与 SHA-256 写入 `datasets/registry/downloaded.yaml`。

## 4. 数据格式（官方说明摘要，用于解析器实现）

### 4.1 GNT（HWDB1.x 孤立字符）
官方 Offline_database 页面 Table 2：每条样本 = `size`（uint32，4B，到下一记录字节数）、`tag code`（GB 双字节，存储为低字节在前：示例 `0xb0a1` 存为 `0xa1 0xb0`）、`width`（uint16）、`height`（uint16）、`bitmap`（width×height 字节，背景 255，前景灰阶 0–254）。每个 `.gnt` 文件对应一名书写者。

### 4.2 DGRL（HWDB2.x 页面/文本行）
官方 Table 4：
- 文件头：`Size of Header`（int32，36+strlen(illustr)）、`Format code`（8B ASCII `"DGRL"`）、`Illustration`（任意文本，以 NUL 结尾）、`Code type`（20B，如 `"GB"`）、`Code length`（int16，GB=2）、`Bits per pixel`（int16，通常 8）。
- 图像记录：`height`（int32）、`width`（int32）、`Line number`（int32）。
- 每行记录：`Char number`（int32）、`Label codes`（char_number × code_length；0xFF 表示 garbage）、`top-left coordinates`（int32×2，官方写作 (top,left)）、`Height`、`Width`（int32）、`Bitmap`（H×W 字节，灰度 0–254，背景 255）。
- 行之间可能有平面重叠（笔画越界），重建页面时取前景并集/最小灰度。
- 解析器实现后需用真实样本校验字段顺序与总字符数、行数（见 `tools/datasets/dgrl.py` 与测试）。

## 5. 许可门禁与工具约束（`tools/dataset_manager.py`）

- `access_mode=application_required|registration_required` 或 `requires_application=true` 的数据集：`fetch` 直接拒绝并提示走官方渠道（不会自动申请或伪造材料）。
- `academic_direct_download` 数据集：必须显式 `--academic-research` 确认仅非商业学术研究、本地保存。
- 下载自动断点续传、大小校验、SHA-256 计算；解压拒绝路径穿越；原始/转换样本全部 gitignored。
- 权重发布状态独立于代码许可证：`model_weights_public_release` 写入 `licenses.yaml`，模型卡/溯源文件据此标注。

## 6. 后续（需外部条件才能推进的部分）

1. **SCUT-EPT**：需用户/研究组签署官方申请表并提交论文与审批（工具不代办）；获批后可接入 `scut-ept` 解析与教育场景评估（任务 5 第五阶段）。
2. **IAM**：需研究者在官方完成注册后把压缩包放入 `datasets/raw/iam/3.0/`，再运行转换工具；英文真实手写基线目前只能以 CASIA 的 171 符号 + 合成英文验证。
3. **CASIA-onDo / DCOH-120K**：仅联机轨迹，需申请；不进入离线 OCR 主训练；如后续需要笔迹/布局研究再单独申请。
4. **CASIA 权重发布**：若需公开基于 CASIA 训练的模型，需向 NLPR 书面确认权重许可；在此之前相关模型仅本地研究（`local_only`）。

## HWDB1.1 孤立字符接入（迭代 83）

- GNT 官方文件全部解析：train 240 书写者 938,679 记录 + test 60 书写者 234,228 记录 = **1,172,907 样本（与官方统计一致）**，0 解析错误、0 垃圾标签。
- 转换采用**惰性 GNT 引用**（`--lazy`）：manifest 记录 `(文件路径, offset)`，位图按需解码，不复制 ~1M 张 PNG（保留原始格式，磁盘零冗余）。
- 书写者隔离划分：train 844,814 / val 93,865 / test 234,228（216/24/60 writers，泄漏审计通过）。
- ASCII 标签修正：GNT tag 域固定 2 字节，`X\x00` 形式的 ASCII 标签需剥 NUL 后解码。
- 词表重建 `classroom_notes@1.1`：**4,239 字符**（合成基线 + 符号组 + HWDB2.x 行文本 + HWDB1.1 孤立字符标签；观测 4,069 个不同非空白字符）。

