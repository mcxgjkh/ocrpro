package com.ocrpro.app.ui.screens

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ocrpro.app.data.AppPreferences
import com.ocrpro.app.data.ModelInstaller
import com.ocrpro.app.data.RecognitionService
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6SecondaryButton
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6IconButton
import com.ocrpro.app.ui.theme.Stage6SectionHeader
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag
import org.json.JSONObject

private data class ModelCardState(
    val installed: Boolean = false,
    val version: String? = null,
    val downloading: Boolean = false,
    val installing: Boolean = false,
    val progressPercent: Int = 0,
    val error: String? = null,
)

/**
 * Model center (plan §11 + stage 7): distributable general models and the self-trained
 * Chinese/English handwriting models. Every package is SHA-256 verified; weights are
 * not committed to the repository (general weights download from vendor CDN, the
 * self-trained ones are either bundled into the CI-built APK for offline install,
 * imported from local files, or downloaded from GitHub Release). Handwriting models
 * are recognition-only and reuse the detector of an installed general model.
 */
@Composable
fun ModelsScreen() {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val preferences = remember { AppPreferences(context) }
    val registry = remember { loadModelRegistryVersions(context) }
    val states = remember { mutableStateMapOf<String, ModelCardState>() }
    var busyId by remember { mutableStateOf<String?>(null) }
    var refreshTick by remember { mutableIntStateOf(0) }
    var preferredId by remember { mutableStateOf(preferences.recognitionModelId) }
    var pendingImportId by remember { mutableStateOf<String?>(null) }
    var licenseDialog by remember { mutableStateOf(false) }

    fun refresh(modelId: String) {
        val installed = runCatching { ModelInstaller.isInstalled(context, modelId) }.getOrDefault(false)
        val current = states[modelId] ?: ModelCardState()
        states[modelId] = current.copy(
            installed = installed,
            version = registry[modelId]?.first ?: current.version,
        )
    }

    androidx.compose.runtime.LaunchedEffect(refreshTick) {
        ModelInstaller.options.forEach { refresh(it.id) }
    }

    val generalOptions = ModelInstaller.options.filter { it.category == "General" }
    val handwritingOptions = ModelInstaller.options.filter { it.category != "General" }
    val activeId = remember(refreshTick, preferredId) {
        runCatching { RecognitionService.activeModel(context)?.id }.getOrNull()
    }
    val bundledIds = remember(refreshTick) {
        ModelInstaller.options.associate {
            it.id to runCatching { ModelInstaller.bundledAvailable(context, it.id) }.getOrDefault(false)
        }
    }
    val anyGeneralInstalled = generalOptions.any { states[it.id]?.installed == true }

    val pickLocalFiles = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenMultipleDocuments()
    ) { uris ->
        val pending = pendingImportId
        if (pending == null || uris.isEmpty()) return@rememberLauncherForActivityResult
        startLocalImport(context, pending, uris, registry, states) { busyId = it }
    }

    fun chooseCurrent(modelId: String) {
        preferredId = modelId
        preferences.updateRecognitionModelId(modelId)
        refreshTick++
    }

    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = androidx.compose.foundation.layout.PaddingValues(
            start = Stage6Space.pageHorizontal,
            end = Stage6Space.pageHorizontal,
            bottom = Stage6Space.x8,
        ),
    ) {
        item {
            Row(
                modifier = Modifier.fillMaxWidth().padding(top = Stage6Space.x4, bottom = Stage6Space.x1),
                verticalAlignment = Alignment.Bottom,
            ) {
                Column(Modifier.weight(1f)) {
                    Text(
                        "本地模型",
                        style = MaterialTheme.typography.labelSmall.copy(letterSpacing = 1.1.sp),
                        color = palette.textMuted,
                    )
                    Spacer(Modifier.height(Stage6Space.x1))
                    Text(
                        "模型中心",
                        style = MaterialTheme.typography.headlineLarge,
                        color = palette.textPrimary,
                    )
                    Text(
                        "管理离线识别能力",
                        style = MaterialTheme.typography.bodySmall,
                        color = palette.textSecondary,
                        modifier = Modifier.padding(top = 2.dp),
                    )
                }
                Stage6IconButton(
                    icon = Icons.Outlined.Info,
                    contentDescription = "模型许可说明",
                    onClick = { licenseDialog = true },
                )
            }
        }
        item {
            val activeOption = ModelInstaller.options.firstOrNull { it.id == activeId }
            Stage6Card(Modifier.fillMaxWidth().padding(top = Stage6Space.x3), contentPadding = 13) {
                Column {
                    Text(
                        "当前使用",
                        style = MaterialTheme.typography.labelSmall.copy(letterSpacing = 1.0.sp),
                        color = palette.textMuted,
                    )
                    Spacer(Modifier.height(Stage6Space.x2))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Box(
                            modifier = Modifier
                                .size(36.dp)
                                .background(palette.accentBg, Stage6Corners.field()),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                "AI",
                                style = MaterialTheme.typography.labelMedium,
                                color = palette.accent,
                            )
                        }
                        Spacer(Modifier.width(Stage6Space.x3))
                        Column(Modifier.weight(1f)) {
                            Text(
                                activeOption?.title ?: "未安装可用模型",
                                style = MaterialTheme.typography.titleMedium,
                                color = palette.textPrimary,
                                maxLines = 1,
                            )
                            Text(
                                if (activeOption != null) {
                                    "${activeId ?: ""} · v${registry[activeId]?.first ?: "?"}"
                                } else {
                                    "请先安装一个通用模型"
                                },
                                style = MaterialTheme.typography.bodySmall,
                                color = palette.textSecondary,
                                maxLines = 1,
                            )
                        }
                        if (activeOption != null) {
                            Stage6Tag("已启用", tint = palette.success, background = palette.surface2)
                        }
                    }
                }
            }
        }
        item {
            Stage6SectionHeader("印刷文字（通用，含检测）", trailing = {
                TextButton(onClick = { licenseDialog = true }) {
                    Text("许可说明", color = palette.accent, style = MaterialTheme.typography.labelMedium)
                }
            })
        }
        generalOptions.forEach { option ->
            item(key = option.id) {
                ModelOptionCard(
                    option = option,
                    state = states[option.id] ?: ModelCardState(),
                    sizeBytes = registry[option.id]?.second ?: 0L,
                    active = activeId == option.id,
                    busy = busyId,
                    onDownload = {
                        startInstall(context, option.id, registry, states) { busyId = it }
                    },
                    bundled = bundledIds[option.id] == true,
                    onBundledInstall = {
                        startBundledInstall(context, option.id, registry, states) { busyId = it }
                    },
                    onChoose = { chooseCurrent(option.id) },
                    onImport = null,
                )
            }
        }
        item {
            Stage6SectionHeader("手写识别模型", trailing = {
                TextButton(onClick = { licenseDialog = true }) {
                    Text("许可说明", color = palette.accent, style = MaterialTheme.typography.labelMedium)
                }
            })
            Text(
                if (anyGeneralInstalled) {
                    "自研模型复用已安装通用模型的检测结果。安装后在卡片上点「设为当前识别模型」即可使用；也可以把权重文件复制到手机后从本机导入。"
                } else {
                    "自研手写模型只有识别部分，请先在上面安装任意一个通用模型提供文字检测。"
                },
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
                modifier = Modifier.padding(bottom = Stage6Space.x2),
            )
        }
        handwritingOptions.forEach { option ->
            item(key = option.id) {
                ModelOptionCard(
                    option = option,
                    state = states[option.id] ?: ModelCardState(),
                    sizeBytes = registry[option.id]?.second ?: 0L,
                    active = activeId == option.id,
                    busy = busyId,
                    onDownload = {
                        startInstall(context, option.id, registry, states) { busyId = it }
                    },
                    bundled = bundledIds[option.id] == true,
                    onBundledInstall = {
                        startBundledInstall(context, option.id, registry, states) { busyId = it }
                    },
                    onChoose = { chooseCurrent(option.id) },
                    onImport = {
                        pendingImportId = option.id
                        pickLocalFiles.launch(arrayOf("*/*"))
                    },
                )
            }
        }
        item {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(top = Stage6Space.x4)
                    .background(palette.surface2, Stage6Corners.field())
                    .padding(12.dp),
                verticalAlignment = Alignment.Top,
            ) {
                Text(
                    "模型许可因训练数据而异。安装前请查看模型卡与许可范围；权重文件不会自动上传。自研手写模型仅限个人研究使用，不得再分发或商用。",
                    style = MaterialTheme.typography.labelSmall,
                    color = palette.textSecondary,
                )
            }
        }
    }
    if (licenseDialog) {
        AlertDialog(
            onDismissRequest = { licenseDialog = false },
            containerColor = palette.overlay,
            shape = Stage6Corners.dialog(),
            title = { Text("模型许可说明", color = palette.textPrimary) },
            text = {
                Column(
                    modifier = Modifier
                        .heightIn(max = 360.dp)
                        .verticalScroll(rememberScrollState())
                ) {
                    Text(
                        "印刷文字模型（PP-OCRv4/v5/v6）：Apache-2.0。\n\n" +
                            "自研中文手写：HWDB2.x 官方 test CER 0.2928；自研英文手写：IAM 锁定 test CER 0.374（均为实验状态）。" +
                            "两者为仅识别模型，复用通用模型的检测器；训练数据许可仅允许学术/非商业研究，权重由项目作者在个人研究用途下提供，不得再分发或商用。\n\n" +
                            "公式 / 版面模型暂未公开分发。完整说明见仓库 docs/models/MODEL_LICENSE_AUDIT.md 与 LICENSES.md。",
                        style = MaterialTheme.typography.bodySmall,
                        color = palette.textSecondary,
                    )
                }
            },
            confirmButton = {
                TextButton(onClick = { licenseDialog = false }) { Text("关闭", color = palette.accent) }
            },
        )
    }
}

@Composable
private fun ModelOptionCard(
    option: ModelInstaller.ModelOption,
    state: ModelCardState,
    sizeBytes: Long,
    active: Boolean,
    busy: String?,
    bundled: Boolean,
    onDownload: () -> Unit,
    onBundledInstall: () -> Unit,
    onChoose: () -> Unit,
    onImport: (() -> Unit)?,
) {
    val palette = LocalStage6Palette.current
    Stage6Card(Modifier.fillMaxWidth().padding(vertical = 4.dp), contentPadding = 16) {
        Column {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    option.title,
                    style = MaterialTheme.typography.titleMedium,
                    color = palette.textPrimary,
                    modifier = Modifier.weight(1f),
                )
                if (active) {
                    Stage6Tag("当前使用", tint = palette.accent, background = palette.accentBg)
                } else if (option.recommended) {
                    Stage6Tag("推荐", tint = palette.accent, background = palette.accentBg)
                }
            }
            Spacer(Modifier.height(2.dp))
            Text(
                option.subtitle,
                style = MaterialTheme.typography.bodySmall,
                color = palette.textSecondary,
            )
            Spacer(Modifier.height(6.dp))
            val statusText = when {
                state.installing -> "正在安装离线模型…"
                state.downloading -> "下载中 ${state.progressPercent}%"
                state.error != null -> "失败：${state.error}"
                state.installed -> "已安装" + (state.version?.let { " · v$it" } ?: "")
                else -> "未安装"
            }
            val statusColor = when {
                state.error != null -> palette.error
                state.installed -> palette.success
                state.downloading -> palette.accent
                else -> palette.textMuted
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Stage6Tag(statusText, tint = statusColor, background = palette.surface2)
                if (sizeBytes > 0) {
                    Spacer(Modifier.padding(horizontal = 4.dp))
                    Text(
                        formatBytes(sizeBytes),
                        style = MaterialTheme.typography.labelSmall,
                        color = palette.textMuted,
                    )
                }
            }
            if (state.downloading) {
                Spacer(Modifier.height(Stage6Space.x2))
                androidx.compose.material3.LinearProgressIndicator(
                    progress = { state.progressPercent / 100f },
                    modifier = Modifier.fillMaxWidth().height(3.dp),
                    color = palette.accent,
                    trackColor = palette.surface2,
                )
            }
            Spacer(Modifier.height(Stage6Space.x3))
            if (state.installed) {
                if (active) {
                    Stage6SecondaryButton(
                        text = "当前识别模型",
                        enabled = false,
                        modifier = Modifier.fillMaxWidth(),
                        onClick = {},
                    )
                } else {
                    Stage6PrimaryButton(
                        text = "设为当前识别模型",
                        enabled = busy == null,
                        modifier = Modifier.fillMaxWidth(),
                        onClick = onChoose,
                    )
                    Spacer(Modifier.height(Stage6Space.x2))
                }
                Stage6SecondaryButton(
                    text = "重新下载并校验",
                    enabled = busy == null,
                    modifier = Modifier.fillMaxWidth(),
                    onClick = onDownload,
                )
            } else if (bundled) {
                Stage6PrimaryButton(
                    text = if (state.installing) "安装中…" else "离线安装（APK 内置）",
                    enabled = busy == null,
                    modifier = Modifier.fillMaxWidth(),
                    onClick = onBundledInstall,
                )
                Spacer(Modifier.height(Stage6Space.x1))
                TextButton(enabled = busy == null, onClick = onDownload, modifier = Modifier.fillMaxWidth()) {
                    Text(if (state.downloading) "在线下载中 ${state.progressPercent}%…" else "改为在线下载并校验")
                }
            } else {
                Stage6PrimaryButton(
                    text = if (state.downloading) "下载中…" else "下载并校验模型",
                    enabled = busy == null,
                    modifier = Modifier.fillMaxWidth(),
                    onClick = onDownload,
                )
            }
            if (onImport != null) {
                TextButton(
                    enabled = busy == null,
                    onClick = onImport,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text("从本机导入模型文件（选择 rec.onnx 与 rec.onnx.data）")
                }
            }
        }
    }
}

private fun startInstall(
    context: android.content.Context,
    modelId: String,
    registry: Map<String, Pair<String, Long>>,
    states: androidx.compose.runtime.snapshots.SnapshotStateMap<String, ModelCardState>,
    setBusy: (String?) -> Unit,
) {
    setBusy(modelId)
    val previous = states[modelId] ?: ModelCardState()
    states[modelId] = previous.copy(downloading = true, installing = false, progressPercent = 0, error = null)
    Thread {
        var lastPct = -1
        val result = runCatching {
            ModelInstaller.install(context, modelId) { done, total ->
                val pct = if (total > 0) ((done * 100) / total).toInt().coerceIn(0, 100) else 0
                if (pct != lastPct) {
                    lastPct = pct
                    ModelInstaller.onMain {
                        val cur = states[modelId] ?: ModelCardState()
                        states[modelId] = cur.copy(downloading = true, progressPercent = pct)
                    }
                }
            }
        }
        ModelInstaller.onMain {
            setBusy(null)
            result.fold(
                onSuccess = {
                    states[modelId] = ModelCardState(
                        installed = true,
                        version = it.version,
                        downloading = false,
                        progressPercent = 100,
                    )
                },
                onFailure = { t ->
                    val stillInstalled = runCatching { ModelInstaller.isInstalled(context, modelId) }.getOrDefault(false)
                    states[modelId] = ModelCardState(
                        installed = stillInstalled,
                        version = registry[modelId]?.first,
                        downloading = false,
                        progressPercent = 0,
                        error = t.message ?: "未知错误",
                    )
                },
            )
        }
    }.start()
}

private fun startBundledInstall(
    context: android.content.Context,
    modelId: String,
    registry: Map<String, Pair<String, Long>>,
    states: androidx.compose.runtime.snapshots.SnapshotStateMap<String, ModelCardState>,
    setBusy: (String?) -> Unit,
) {
    setBusy(modelId)
    val previous = states[modelId] ?: ModelCardState()
    states[modelId] = previous.copy(downloading = false, installing = true, error = null)
    Thread {
        val result = runCatching { ModelInstaller.installBundled(context, modelId) }
        ModelInstaller.onMain {
            setBusy(null)
            result.fold(
                onSuccess = {
                    states[modelId] = ModelCardState(
                        installed = true,
                        version = it.version,
                        progressPercent = 100,
                    )
                },
                onFailure = { t ->
                    val stillInstalled = runCatching { ModelInstaller.isInstalled(context, modelId) }.getOrDefault(false)
                    states[modelId] = ModelCardState(
                        installed = stillInstalled,
                        version = registry[modelId]?.first,
                        error = t.message ?: "未知错误",
                    )
                },
            )
        }
    }.start()
}

private fun startLocalImport(
    context: android.content.Context,
    modelId: String,
    uris: List<android.net.Uri>,
    registry: Map<String, Pair<String, Long>>,
    states: androidx.compose.runtime.snapshots.SnapshotStateMap<String, ModelCardState>,
    setBusy: (String?) -> Unit,
) {
    setBusy(modelId)
    val previous = states[modelId] ?: ModelCardState()
    states[modelId] = previous.copy(downloading = true, progressPercent = 0, error = null)
    Thread {
        val result = runCatching { ModelInstaller.importLocal(context, modelId, uris) }
        ModelInstaller.onMain {
            setBusy(null)
            result.fold(
                onSuccess = {
                    states[modelId] = ModelCardState(
                        installed = true,
                        version = it.version,
                        downloading = false,
                        progressPercent = 100,
                    )
                },
                onFailure = { t ->
                    val stillInstalled = runCatching { ModelInstaller.isInstalled(context, modelId) }.getOrDefault(false)
                    states[modelId] = ModelCardState(
                        installed = stillInstalled,
                        version = registry[modelId]?.first,
                        downloading = false,
                        progressPercent = 0,
                        error = t.message ?: "未知错误",
                    )
                },
            )
        }
    }.start()
}

/** Reads version + total size_bytes for each model from the bundled registry asset. */
private fun loadModelRegistryVersions(context: android.content.Context): Map<String, Pair<String, Long>> {
    return runCatching {
        val text = context.assets.open("model_registry.json").bufferedReader().use { it.readText() }
        val root = JSONObject(text)
        val models = root.getJSONArray("models")
        val result = mutableMapOf<String, Pair<String, Long>>()
        for (i in 0 until models.length()) {
            val m = models.getJSONObject(i)
            val id = m.optString("id")
            val version = m.optString("version")
            var size = 0L
            val files = m.optJSONArray("files")
            if (files != null) {
                for (j in 0 until files.length()) {
                    size += files.getJSONObject(j).optLong("size_bytes", 0L)
                }
            }
            result[id] = Pair(version, size)
        }
        result
    }.getOrDefault(emptyMap())
}
