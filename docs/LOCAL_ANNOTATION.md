# 本地标注工作流（真实手写基准）

第三阶段验收的第一前提是**人工核实**的真实手写基准。所有真实笔记与标注只保留在本机
（`testdata/` 下对应目录已加入 `.gitignore`），本工具不会上传、不会外发、也不会打印文本内容。

## 目录与可信级别

```
testdata/
├── original/                   合成样本（verified_synthetic，已入仓）
├── references/                 合成/参考标注（已入仓）
├── verified_human/             人工核实的逐行转写（本地，gitignored）
├── pseudo_labels/              AI 预标注（本地，gitignored；不是真值）
├── detection_annotations/      文本框标注（本地，gitignored）
├── layout_annotations/         版面类别标注（本地，gitignored）
├── formula_annotations/        公式区域与 LaTeX 标注（本地，gitignored）
├── model_outputs/              模型输出（本地，gitignored）
└── reports/                    评估报告（本地，gitignored）
```

状态取值：`verified_human` | `verified_synthetic` | `pseudo_label` | `user_provided_unverified`。
只有 `verified_human` 可以计入正式 CER/WER、检测召回与版面/公式准确率。

## 步骤

1. 对一页 ODM 自动预标注（全部为 `pseudo_label`，每条 `verified=false`）：

   ```bash
   python3 tools/annotation_kit.py suggest --odm <odm.json> --sample <sample_id> --root testdata
   ```

   生成 `detection_annotations/<sample_id>/page-N.json`、`layout_annotations/...`、
   `formula_annotations/...`（仅含该页存在公式块时）。

2. 逐条人工核对。可逐项 `verify`（框/版面/公式），或直接本地编辑 JSON 把已核对的
   条目 `verified` 设为 `true` 并修正 `type`/`latex`/坐标。逐行文字转写使用
   `tools/provisional_eval.py export-review`（CSV）→ 人工校对 → `apply-review`
   （写入 `reference_status=verified_human`）。

   ```bash
   python3 tools/annotation_kit.py verify --kind detection --file testdata/detection_annotations/<sample>/page-1.json --item <id>
   ```

3. 当文件内**所有条目**都已核实，执行 `finalize`（必须提供 `--verified-by`）：

   ```bash
   python3 tools/annotation_kit.py finalize --kind detection --file ... --verified-by <你的名字>
   ```

   `finalize` 会把文件标为 `verified_human`；有未核实条目或空 `--verified-by` 时拒绝。

4. 校验与版本清单（内容哈希，不泄漏内容）：

   ```bash
   python3 tools/annotation_kit.py validate --root testdata
   python3 tools/annotation_kit.py manifest --root testdata --dataset <name> --version v1 \
     --images testdata/real/<sample>/pages --out testdata/reports/<name>_manifest.json
   ```

   `manifest` 记录每个标注/图片文件的 blob SHA-256、字节数、状态与归属，用于版本追溯。

## 约束

- 伪标注（`pseudo_label`）、合成参考（`verified_synthetic`）、用户提供但未核实的参考
  （`user_provided_unverified`）**绝不能**当作人工真值；`validate` 与评估工具都会区分。
- 原始笔记图片只读：工具只读取图片路径，不修改、不覆盖。
- 公开数据集（如 CASIA）必须另行核查许可与商用限制，不得直接并入。
