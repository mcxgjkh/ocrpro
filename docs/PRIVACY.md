# 隐私与数据安全说明

## 原则

- **默认本地处理**：核心引擎不包含网络代码；识别、编辑、导出均在本机完成。
- **不自动上传**：不上传笔记图片、PDF、ODM 文档或识别正文；不调用第三方云端 OCR。
- **不记录正文**：日志目录只允许写入诊断事件（耗时、错误码、模块名），禁止写入笔记文本。
- **不擅自训练**：用户样本（含 `testdata/` 中真实笔记）不得用于未经授权的云端训练。
- **样本分流**：Android 与 Windows 的笔记数据默认相互独立，无自动同步。

## 本地存储

| 平台 | 位置 | 内容 |
| --- | --- | --- |
| Android | 应用私有 `filesDir/documents`、`filesDir/images` | ODM JSON、导入原图 |
| Android | 应用私有 `filesDir/OCRProData/Models` | 下载的模型 |
| Android | `cacheDir` | 可清理缓存，不包含原稿与文档 |
| Windows | `%LOCALAPPDATA%\OCRProData\Documents` | 用户文档（.odm.json） |
| Windows | `OCRProData\Models`、`Cache`、`Logs`、`Backups` | 模型、缓存、日志、覆盖保存备份 |
| Windows | 用户可选模型目录 | 支持多磁盘；安装前检查剩余空间并预留 64MB |

清理缓存（`DocumentRepository.ClearCache` / `DocumentStore.clearCacheOnly`）只删除缓存目录，绝不删除 `Documents` 或原稿图片。

## 完整性保护

- 模型文件安装前后进行 SHA-256 校验；校验失败删除 `.part`，不会留下未验证文件。
- 模型按版本目录保存，`CURRENT` + `HISTORY` 支持回滚到上一版本。
- 文档保存采用原子写（`.tmp` → 重命名），覆盖前在 `Backups/` 留存旧版本。
- 文档编辑保留 `original_text` 与 `edit_history`，原始识别结果不会被破坏性覆盖。

## 导出前检查

- 置信度黄色提醒默认不写入 DOCX/PDF；需要时显式传 `include_review_highlights=true`。
- 真实荧光笔字段独立保存，导出时保留；未识别公式以文字占位并提示核对原图，不编造内容。

## 用户可执行的清理

- Android 设置页「清理缓存」：清理 `cacheDir`，显示释放大小。
- Windows 设置区「清理缓存」：清理 `Cache/`，显示释放大小。
- 删除 `Documents/` 或 `images/` 中的文件即彻底删除对应本地文档/原图（当前无回收站）。

## 未来网络行为的约束

- 只有模型下载需要网络，且必须由用户显式触发、显示来源与校验信息。
- 若未来加入账号同步，必须默认关闭、用户主动开启，并提供端到端加密与本地删除选项。
