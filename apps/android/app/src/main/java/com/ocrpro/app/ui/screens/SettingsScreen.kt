package com.ocrpro.app.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.RadioButtonDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ocrpro.app.data.AppPreferences
import com.ocrpro.app.data.CrashLog
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.RecognitionService
import com.ocrpro.app.ui.clearThumbnailCache
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6Divider
import com.ocrpro.app.ui.theme.Stage6SectionHeader
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag

@Composable
fun SettingsScreen(
    store: DocumentStore,
    preferences: AppPreferences,
    onOpenModels: () -> Unit = {},
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    var usageBytes by remember { mutableStateOf(store.storageUsageBytes()) }
    var message by remember { mutableStateOf<String?>(null) }
    var aboutDialog by remember { mutableStateOf<String?>(null) }
    var provider by remember { mutableStateOf(RecognitionService.preferredProvider) }
    var allowFallback by remember { mutableStateOf(RecognitionService.allowCpuFallback) }
    val versionName = remember {
        runCatching {
            context.packageManager.getPackageInfo(context.packageName, 0).versionName
        }.getOrNull() ?: "0.1.0"
    }

    Column(
        Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = Stage6Space.pageHorizontal)
            .padding(bottom = Stage6Space.x8),
    ) {
        Column(Modifier.padding(top = Stage6Space.x4, bottom = Stage6Space.x1)) {
            Text(
                "设置",
                style = MaterialTheme.typography.headlineLarge,
                color = palette.textPrimary,
            )
            Text(
                "调整 OCR Pro 的工作方式",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textSecondary,
                modifier = Modifier.padding(top = 2.dp),
            )
        }

        // ---- 外观 ----
        Stage6SectionHeader("外观")
        Stage6Card(Modifier.fillMaxWidth(), contentPadding = 0) {
            Column {
                SettingSwitchRow(
                    title = "跟随系统主题",
                    subtitle = "随系统的浅色 / 深色自动切换",
                    checked = preferences.themeMode == AppPreferences.THEME_SYSTEM,
                    onCheckedChange = { follow ->
                        preferences.updateThemeMode(if (follow) AppPreferences.THEME_SYSTEM else AppPreferences.THEME_LIGHT)
                    },
                )
                Stage6Divider(Modifier.padding(horizontal = 16.dp))
                SettingSwitchRow(
                    title = "深色模式",
                    subtitle = "使用深色界面",
                    checked = preferences.themeMode == AppPreferences.THEME_DARK,
                    enabled = preferences.themeMode != AppPreferences.THEME_SYSTEM,
                    onCheckedChange = { dark ->
                        preferences.updateThemeMode(if (dark) AppPreferences.THEME_DARK else AppPreferences.THEME_LIGHT)
                    },
                )
            }
        }
        Spacer(Modifier.height(Stage6Space.x3))
        SettingChoiceRow(
            title = "字体大小",
            options = listOf(
                AppPreferences.FONT_SMALL to "小",
                AppPreferences.FONT_DEFAULT to "标准",
                AppPreferences.FONT_LARGE to "大",
            ),
            selected = preferences.fontSize,
            onSelect = { preferences.updateFontSize(it) },
        )

        // ---- 识别 ----
        Stage6SectionHeader("识别与保存")
        Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
            Column {
                SettingInfoRow("自动语言路由", "中英文内容自动按文字脚本分流（本地判定，不上传）")
                SettingInfoRow("默认语言", "简体中文")
                Spacer(Modifier.height(Stage6Space.x2))
                Text("执行后端", style = MaterialTheme.typography.titleMedium, color = palette.textPrimary)
                Spacer(Modifier.height(Stage6Space.x1))
                Text(
                    "CPU 为默认且最稳定；NNAPI / XNNPACK 为实验选项，不同设备表现需自行验证。",
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textMuted,
                )
                Spacer(Modifier.height(Stage6Space.x2))
                Row(horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(8.dp)) {
                    listOf("cpu" to "CPU", "nnapi" to "NNAPI", "xnnpack" to "XNNPACK").forEach { (id, label) ->
                        val selected = provider == id
                        Stage6Tag(
                            text = label,
                            tint = if (selected) palette.accent else palette.textSecondary,
                            background = if (selected) palette.accentBg else palette.surface2,
                            modifier = Modifier.clickable {
                                provider = id
                                RecognitionService.preferredProvider = id
                                message = "执行后端已设为 $label"
                            },
                        )
                    }
                }
                Spacer(Modifier.height(Stage6Space.x2))
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.clickable {
                    allowFallback = !allowFallback
                    RecognitionService.allowCpuFallback = allowFallback
                    message = if (allowFallback) "后端不可用时自动回退 CPU" else "后端不可用时直接报错"
                }) {
                    Stage6Tag(
                        text = if (allowFallback) "不可用时回退 CPU：开" else "不可用时回退 CPU：关",
                        tint = palette.textSecondary,
                    )
                }
            }
        }

        // ---- 文件 ----
        Stage6SectionHeader("存储")
        Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
            Column {
                SettingInfoRow("默认导出位置", "每次导出时通过系统文件选择器选择保存位置")
                SettingInfoRow("文档占用空间", formatBytes(usageBytes))
                Spacer(Modifier.height(Stage6Space.x2))
                Row(horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(8.dp)) {
                    Column(
                        Modifier.clickable {
                            val freed = store.clearCacheOnly()
                            clearThumbnailCache()
                            usageBytes = store.storageUsageBytes()
                            message = "已清理缓存 ${freed / 1024} KB（文档与原图不受影响）"
                        }
                    ) {
                        Stage6Tag("清理缓存", tint = palette.accent, background = palette.accentBg)
                    }
                    Column(Modifier.clickable { usageBytes = store.storageUsageBytes() }) {
                        Stage6Tag("刷新占用空间")
                    }
                }
                message?.let {
                    Spacer(Modifier.height(Stage6Space.x2))
                    Text(it, style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
                }
            }
        }

        // ---- 隐私 ----
        Stage6SectionHeader("隐私与本地")
        Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
            Column {
                SettingInfoRow("本地处理", "识别、编辑、导出全部在本机完成，不调用云端识别")
                SettingInfoRow("数据保留", "文档与原始图片保存在应用私有目录，卸载应用即删除")
                SettingInfoRow("模型下载", "仅点击下载时联网；下载内容做 SHA-256 校验")
                SettingInfoRow("不自动上传私人笔记", "任何笔记图片与文字都不会自动上传")
            }
        }

        // ---- 关于 ----
        Stage6SectionHeader("支持与关于")
        Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
            Column {
                SettingInfoRow("软件版本", versionName)
                Spacer(Modifier.height(Stage6Space.x2))
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .horizontalScroll(rememberScrollState()),
                    horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Column(Modifier.clickable { aboutDialog = "open_source" }) {
                        Stage6Tag("开源许可证")
                    }
                    Column(Modifier.clickable { aboutDialog = "third_party" }) {
                        Stage6Tag("第三方依赖许可证")
                    }
                    Column(Modifier.clickable { aboutDialog = "models" }) {
                        Stage6Tag("模型许可证")
                    }
                    Column(Modifier.clickable { aboutDialog = "diagnostics" }) {
                        Stage6Tag("诊断日志")
                    }
                    Spacer(Modifier.width(8.dp))
                }
                Spacer(Modifier.height(Stage6Space.x4))
                Text(
                    "OCR Pro · 本地优先 · AGPL-3.0-only",
                    style = MaterialTheme.typography.labelSmall,
                    color = palette.textMuted,
                )
            }
        }
    }

    aboutDialog?.let { key ->
        val (title, body) = when (key) {
            "open_source" -> "开源许可证" to
                "OCR Pro 源代码采用 GNU AGPL-3.0-only 许可。\n\n本项目代码开源，不代表训练数据或模型权重自动获得相同许可；模型权重是否可公开发布由训练数据许可单独决定。"
            "third_party" -> "第三方依赖许可证" to
                "AndroidX / Jetpack Compose / Material Components：Apache-2.0\n" +
                "ONNX Runtime（Android）：MIT\n" +
                "Room / WorkManager：Apache-2.0\n" +
                "Source Serif 4 Semibold（品牌字标）：SIL Open Font License 1.1\n" +
                "第三方模型（PP-OCRv4/v5/v6、RapidLaTeXOCR 等）：按各自许可（Apache-2.0 / MIT），下载时校验 SHA-256。\n" +
                "完整清单见仓库 LICENSES.md。"
            "diagnostics" -> "诊断日志" to run {
                val log = CrashLog.read(context)
                "仅保存在本机应用私有目录，不会自动上传。\n" +
                    "（左右滑动查看完整行，上下滑动查看全部记录）\n\n" +
                    if (log.isBlank()) "暂无崩溃记录。" else log
            }
            else -> "模型许可证" to
                "模型权重不随 APK 打包，仅在「模型」页按需下载，逐文件校验 SHA-256。\n\n" +
                "印刷文字模型（PP-OCRv4/v5/v6）：Apache-2.0。\n" +
                "自研中文手写 / 英文手写模型：仅识别模型，复用已装通用模型的检测器；权重由作者在个人研究用途下提供（GitHub Release personal-models-stage7），底层 CASIA-HWDB 学术协议 / IAM 非商业许可仍适用，仅限个人研究，不得再分发或商用。\n" +
                "公式模型：暂未公开分发。"
        }
        val clipboard = LocalClipboardManager.current
        val dialogBody: @Composable () -> Unit = {
            if (key == "diagnostics") {
                SelectionContainer {
                    Text(
                        body,
                        color = palette.textSecondary,
                        style = MaterialTheme.typography.bodySmall,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 11.sp,
                        softWrap = false,
                        modifier = Modifier
                            .heightIn(max = 360.dp)
                            .verticalScroll(rememberScrollState())
                            .horizontalScroll(rememberScrollState()),
                    )
                }
            } else {
                Text(
                    body,
                    color = palette.textSecondary,
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.heightIn(max = 360.dp).verticalScroll(rememberScrollState()),
                )
            }
        }
        AlertDialog(
            onDismissRequest = { aboutDialog = null },
            containerColor = palette.overlay,
            shape = Stage6Corners.dialog(),
            title = { Text(title, color = palette.textPrimary) },
            text = dialogBody,
            confirmButton = {
                Row {
                    if (key == "diagnostics") {
                        TextButton(onClick = { clipboard.setText(AnnotatedString(body)) }) {
                            Text("复制日志", color = palette.accent)
                        }
                    }
                    TextButton(onClick = { aboutDialog = null }) { Text("关闭", color = palette.accent) }
                }
            },
        )
    }
}

@Composable
private fun SettingSwitchRow(
    title: String,
    subtitle: String,
    checked: Boolean,
    onCheckedChange: (Boolean) -> Unit,
    enabled: Boolean = true,
) {
    val palette = LocalStage6Palette.current
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                title,
                style = MaterialTheme.typography.titleMedium,
                color = if (enabled) palette.textPrimary else palette.textMuted,
            )
            Text(
                subtitle,
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
            )
        }
        Spacer(Modifier.width(Stage6Space.x3))
        Switch(
            checked = checked,
            onCheckedChange = onCheckedChange,
            enabled = enabled,
            colors = SwitchDefaults.colors(
                checkedThumbColor = palette.surface1,
                checkedTrackColor = palette.accent,
                uncheckedThumbColor = palette.surface1,
                uncheckedTrackColor = palette.border,
                uncheckedBorderColor = palette.border,
            ),
        )
    }
}

@Composable
private fun SettingInfoRow(label: String, value: String) {
    val palette = LocalStage6Palette.current
    Row(Modifier.fillMaxWidth().padding(vertical = Stage6Space.x2)) {
        Text(
            label,
            style = MaterialTheme.typography.bodyLarge,
            color = palette.textPrimary,
            modifier = Modifier.width(110.dp),
        )
        Spacer(Modifier.width(Stage6Space.x2))
        Text(
            value,
            style = MaterialTheme.typography.bodySmall,
            color = palette.textSecondary,
            modifier = Modifier.weight(1f),
        )
    }
}

@Composable
private fun SettingChoiceRow(
    title: String,
    options: List<Pair<String, String>>,
    selected: String,
    onSelect: (String) -> Unit,
) {
    val palette = LocalStage6Palette.current
    Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
        Column {
            Text(title, style = MaterialTheme.typography.titleMedium, color = palette.textPrimary)
            Spacer(Modifier.height(Stage6Space.x1))
            options.forEach { (id, label) ->
                Row(
                    Modifier.fillMaxWidth().clickable { onSelect(id) }.padding(vertical = 2.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    RadioButton(
                        selected = selected == id,
                        onClick = { onSelect(id) },
                        colors = RadioButtonDefaults.colors(
                            selectedColor = palette.accent,
                            unselectedColor = palette.textMuted,
                        ),
                    )
                    Spacer(Modifier.width(Stage6Space.x1))
                    Text(label, style = MaterialTheme.typography.bodyLarge, color = palette.textPrimary)
                }
            }
        }
    }
}
