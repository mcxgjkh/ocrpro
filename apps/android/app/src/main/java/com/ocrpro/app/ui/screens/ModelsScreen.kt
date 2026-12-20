package com.ocrpro.app.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.ModelInstaller
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6SecondaryButton
import com.ocrpro.app.ui.theme.Stage6SectionHeader
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag
import org.json.JSONObject

private data class ModelCardState(
    val installed: Boolean = false,
    val version: String? = null,
    val downloading: Boolean = false,
    val progressPercent: Int = 0,
    val error: String? = null,
)

/**
 * Model center (plan §11): grouped list of distributable models with real package
 * states + download progress (bytes from ModelInstaller) + SHA-256 verify failures.
 * Models whose license does not allow public weight distribution are NOT listed
 * (project rule: 未通过许可证门禁的模型不得公开分发).
 */
@Composable
fun ModelsScreen() {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val registry = remember { loadModelRegistryVersions(context) }
    val states = remember { mutableStateMapOf<String, ModelCardState>() }
    var busyId by remember { mutableStateOf<String?>(null) }

    fun refresh(modelId: String) {
        val installed = runCatching { ModelInstaller.isInstalled(context, modelId) }.getOrDefault(false)
        val current = states[modelId] ?: ModelCardState()
        states[modelId] = current.copy(
            installed = installed,
            version = registry[modelId]?.first ?: current.version,
        )
    }

    androidx.compose.runtime.LaunchedEffect(Unit) {
        ModelInstaller.options.forEach { refresh(it.id) }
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
            Text(
                "模型",
                style = MaterialTheme.typography.headlineLarge,
                color = palette.textPrimary,
                modifier = Modifier.padding(top = Stage6Space.x4, bottom = Stage6Space.x1),
            )
            Text(
                "模型与 APK 分离，按需下载并用注册表 SHA-256 校验；仅点击下载时联网，笔记不会上传。",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
            )
        }
        item { Stage6SectionHeader("印刷文字") }
        items(ModelInstaller.options.size) { index ->
            val option = ModelInstaller.options[index]
            val state = states[option.id] ?: ModelCardState()
            val sizeMb = registry[option.id]?.second ?: 0L
            Column {
                Stage6Card(Modifier.fillMaxWidth().padding(vertical = 4.dp), contentPadding = 16) {
                    Column {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(
                                option.title,
                                style = MaterialTheme.typography.titleMedium,
                                color = palette.textPrimary,
                                modifier = Modifier.weight(1f),
                            )
                            if (option.recommended) {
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
                            state.downloading -> "下载中 ${state.progressPercent}%"
                            state.error != null -> "校验失败 / 下载失败：${state.error}"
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
                            Stage6Tag(
                                statusText,
                                tint = statusColor,
                                background = palette.surface2,
                            )
                            if (sizeMb > 0) {
                                Spacer(Modifier.padding(horizontal = 4.dp))
                                Text(
                                    formatBytes(sizeMb),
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
                            Stage6SecondaryButton(
                                text = "重新下载并校验",
                                enabled = busyId == null,
                                modifier = Modifier.fillMaxWidth(),
                                onClick = { startInstall(context, option.id, registry, states) { busyId = it } },
                            )
                        } else {
                            Stage6PrimaryButton(
                                text = if (state.downloading) "下载中…" else "下载并校验模型",
                                enabled = busyId == null,
                                modifier = Modifier.fillMaxWidth(),
                                onClick = { startInstall(context, option.id, registry, states) { busyId = it } },
                            )
                        }
                    }
                }
            }
        }
        item {
            Stage6SectionHeader("其他类别")
            Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
                Column {
                    Text("中文手写 / 英文手写", style = MaterialTheme.typography.titleMedium, color = palette.textPrimary)
                    Spacer(Modifier.height(2.dp))
                    Text(
                        "自研中文手写与英文手写模型因训练数据许可不允许公开发布权重，不在本页提供下载。",
                        style = MaterialTheme.typography.bodySmall,
                        color = palette.textSecondary,
                    )
                    Spacer(Modifier.height(6.dp))
                    Text("公式 / 版面模型暂未公开分发。", style = MaterialTheme.typography.bodySmall, color = palette.textMuted)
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
    states[modelId] = previous.copy(downloading = true, progressPercent = 0, error = null)
    Thread {
        val result = runCatching {
            ModelInstaller.install(context, modelId) { done, total ->
                val pct = if (total > 0) ((done * 100) / total).toInt().coerceIn(0, 100) else 0
                ModelInstaller.onMain {
                    val cur = states[modelId] ?: ModelCardState()
                    states[modelId] = cur.copy(downloading = true, progressPercent = pct)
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
