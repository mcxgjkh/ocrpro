# 第六阶段 Android 交互规范（ANDROID_INTERACTION_SPEC）

## 1. 返回优先级（规划 §9）

统一由 `OcrProApp` 栈 + 各页 `BackHandler` 实现（LIFO：后注册的 Composable 优先）：

1. 对话框 / 下拉菜单关闭（Material3 Dialog/DropdownMenu 自带返回处理）
2. 底部弹出面板关闭（ModalBottomSheet 自带；导出中禁止关闭）
3. 退出原图全屏查看（全屏 Dialog `onDismissRequest`）
4. 结束当前文字编辑状态（编辑器 `BackHandler`：`editingNodeId != null` → 先退出编辑）
5. 关闭页面总览（`overviewVisible` 时注册独立 BackHandler）
6. 返回上一导航页面：编辑器返回先保存（失败留页并提示）；其余直接 pop；栈底（首页）由系统退出应用

不对全局 `BackHandler` 做常驻抢占；每个局部状态只在自身激活时消费一次返回。

## 2. 完整返回路径（规划 §16.3）

首页 → 来源面板（返回关闭面板）→ 图片导入/PDF（返回回首页并保留已导入文件）→ 导入确认（返回回首页）→ 识别任务（返回回首页任务后台继续）→ 编辑器（返回先保存后回首页；编辑态先退编辑；总览先关总览）→ 原图全屏（返回关全屏）→ 导出面板（返回关面板，保留已选格式/文件名）→ 系统文件选择器（返回取消 → 留在导出面板）→ 导出成功（"完成"关闭面板）。

## 3. 多页导航（规划 §8.3/§16.2）

- `LazyRow` + `key = pageIdentityKey(page.index, page.originalImage)`；懒加载缩略图（`PageThumb` 线程池解码 + LRU 缓存，采样解码不 OOM）。
- 选中页自动滚动可见；点击切换立即同步文本/原图/页码；`pages` 变化时 key 稳定、列表自动刷新。
- 数据驱动无上限：1 / 2 / 8 / 20 / 50 / 100 页同一逻辑（无任何硬编码页数限制）。
- 切页保留未保存修改（dirty 状态是文档级）；旋转/重建后当前页保存在 `remember`——注意：Activity 重建会重走 composition（`remember` 不跨配置变更）。`selectedPageIndex` 用 `rememberSaveable`？当前实现为 `remember`——规划 §8.3 第 9 条"页面重建和旋转屏幕后正确保留当前页"。**改进**：用 `rememberSaveable` 保存 selectedPageIndex/mode。需确认实现——见 §5 已知改进。

## 4. 导入流程

| 来源 | 选择器 | 结果 |
| --- | --- | --- |
| 拍照 | `TakePicture` + FileProvider(cache/capture) | 成功 → 复制到 filesDir/images/capture_*.jpg → 进图片确认页；失败/取消 → 清理临时文件并提示 |
| 图片 | 系统 Photo Picker `PickMultipleVisualMedia` | 逐张复制到私有目录；部分失败显示失败数+原因并保留成功项 |
| PDF | `GetContent(application/pdf)` | 先读信息（名称/大小/页数/首页缩略）；文字层→直接生成；扫描版→入队识别 |

错误分因：无法读取 / 格式不支持 / 没有可读页面 / 没有权限 / 文件过大（渲染上限 80 页）均显示具体原因，不清空已选列表。

## 5. 识别任务生命周期

- Worker：`OneTimeWorkRequest` 唯一名 `ocr_recognize`；逐页调用原生识别 → ODM 合并（页序/节点 page_index 重排、失败页计数）。进度写 `progress{donePages,totalPages,currentPage,failedPages,progress%}`，任务页实时展示。
- 离开任务页不取消；后台完成 → App 级 `LaunchedEffect` 观察 StateFlow → 成功自动替换进编辑器（每个 WorkInfo id 只触发一次）。
- 取消：仅"取消任务"按钮（`cancelUniqueWork`）；取消后原图保留。
- 失败：Worker 对"失败"类错误最多自动重试 1 次（Backoff 15s），仍失败输出 `KEY_ERROR` 原因。

## 6. 导出状态机（规划 §10）

```
Config --(选位置→系统选择器)--> [取消] Config（保留格式/文件名）
                               [选 URI] Exporting --成功--> Success(打开/分享/完成)
                                                    --失败--> Failed(重试→选择器 / 修改设置→Config)
```
- 实现：`CreateDocument`（DOCX mime / PDF mime）两个 launcher；导出先写 cacheDir 临时文件（NativeBridge exportDocx/exportPdf），再 `ContentResolver.openOutputStream(uri)` 完整写入并关闭后**才**显示成功；临时文件随后删除。
- 保真 PDF 传入全部页原图路径（`fidelity=true`）；文字 PDF 不带原图；DOCX 默认不带黄色提醒（`includeReview=false`）。
- 文件在系统文件管理器/其他应用可访问（content:// URI + grant read 权限），支持"打开"（ACTION_VIEW）与"分享"（ACTION_SEND + EXTRA_STREAM）。
- 特殊场景：文件名重复由系统选择器自动处理（自动追加序号）；写入失败进入 Failed 可重试。

## 7. 无障碍与动效

- 所有图标按钮有语义 `contentDescription`（返回/搜索/更多/上一页/下一页/撤销/重做/移除/清空/移除等）。
- 触控目标 ≥48dp（`Stage6IconButton` 48dp；底栏 56dp；主按钮 48dp）。
- 不仅靠颜色：待复核=黄色底 + "待复核"标签 + 确认按钮；保存状态=文字+颜色。
- 字体缩放：系统 fontScale × 应用档（LocalDensity 叠加）。
- 动效：使用 Compose/Material 默认短过渡，无弹跳/旋转装饰；圆角平滑曲率统一。
