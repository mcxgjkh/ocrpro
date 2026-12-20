package com.ocrpro.app.ui.screens

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.pdf.PdfRenderer
import android.net.Uri
import android.provider.OpenableColumns
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Close
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.data.PdfImporter
import com.ocrpro.app.data.RecognitionWorker
import com.ocrpro.app.data.TextLayerDocument
import com.ocrpro.app.ui.PageThumb
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6IconButton
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6TopBar
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** Import confirmation for picked images: thumbnails, remove, count, start (plan §6.2). */
@Composable
fun ImportImagesScreen(
    files: List<String>,
    onBack: () -> Unit,
    onStart: (String) -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val items = remember { mutableStateListOf<String>().apply { addAll(files) } }
    var error by remember { mutableStateOf<String?>(null) }

    Column(Modifier.fillMaxSize()) {
        Stage6TopBar(title = "导入确认", onBack = onBack)
        Column(Modifier.padding(horizontal = Stage6Space.pageHorizontal).weight(1f)) {
            Text(
                text = "已选择 ${items.size} 张图片",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textSecondary,
                modifier = Modifier.padding(bottom = Stage6Space.x2),
            )
            error?.let {
                Text(it, style = MaterialTheme.typography.bodySmall, color = palette.error)
                Spacer(Modifier.height(Stage6Space.x2))
            }
            if (items.isEmpty()) {
                Text(
                    "没有待识别的图片。返回后重新选择。",
                    style = MaterialTheme.typography.bodyMedium,
                    color = palette.textMuted,
                    modifier = Modifier.padding(vertical = Stage6Space.x6),
                )
            } else {
                LazyColumn(Modifier.weight(1f)) {
                    items(items, key = { it }) { path ->
                        val file = remember(path) { File(path) }
                        Row(
                            modifier = Modifier.fillMaxWidth().padding(vertical = Stage6Space.x2),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Box(
                                Modifier
                                    .size(width = 52.dp, height = 68.dp)
                                    .background(palette.surface2, Stage6Corners.paper())
                            ) {
                                PageThumb(path, Modifier.fillMaxSize(), reqW = 120, reqH = 160)
                            }
                            Spacer(Modifier.width(Stage6Space.x3))
                            Column(Modifier.weight(1f)) {
                                Text(
                                    file.name,
                                    style = MaterialTheme.typography.bodyLarge,
                                    color = palette.textPrimary,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                                Text(
                                    formatBytes(file.length()),
                                    style = MaterialTheme.typography.bodySmall,
                                    color = palette.textMuted,
                                )
                            }
                            Stage6IconButton(
                                icon = Icons.Outlined.Close,
                                contentDescription = "移除这张图片",
                                onClick = {
                                    val removed = File(items.removeAt(items.indexOf(path)))
                                    if (!removed.absolutePath.contains("/images/")) removed.delete()
                                },
                            )
                        }
                        com.ocrpro.app.ui.theme.Stage6Divider()
                    }
                }
            }
        }
        Box(Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(vertical = Stage6Space.x3)) {
            val title = "OCR Pro"
            Stage6PrimaryButton(
                text = if (items.isEmpty()) "开始识别" else "开始识别 · ${items.size} 张",
                onClick = {
                    if (items.isNotEmpty()) {
                        runCatching {
                            RecognitionWorker.enqueue(context, items.map { File(it) }, title)
                            onStart(title)
                        }.onFailure { error = "无法启动识别：${it.message}" }
                    }
                },
                enabled = items.isNotEmpty(),
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }
}

private data class PdfInfo(
    val name: String,
    val sizeBytes: Long,
    val pageCount: Int,
    val thumbnail: Bitmap?,
)

private fun readPdfInfo(context: Context, uri: Uri): PdfInfo {
    var name = uri.lastPathSegment ?: "document.pdf"
    var size = -1L
    runCatching {
        context.contentResolver.query(uri, null, null, null, null)?.use { cursor ->
            if (cursor.moveToFirst()) {
                val nameIdx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                val sizeIdx = cursor.getColumnIndex(OpenableColumns.SIZE)
                if (nameIdx >= 0) name = cursor.getString(nameIdx) ?: name
                if (sizeIdx >= 0) size = cursor.getLong(sizeIdx)
            }
        }
    }
    val pfd = context.contentResolver.openFileDescriptor(uri, "r")
        ?: error("无法打开该 PDF 文件（可能没有读取权限）")
    try {
        if (size <= 0) size = pfd.statSize
        PdfRenderer(pfd).use { renderer ->
            val count = renderer.pageCount
            if (count <= 0) error("PDF 没有可读取的页面")
            var thumb: Bitmap? = null
            runCatching {
                renderer.openPage(0).use { page ->
                    val targetW = 240
                    val scale = targetW.toFloat() / maxOf(page.width, page.height, 1)
                    val w = maxOf(1, (page.width * scale).toInt())
                    val h = maxOf(1, (page.height * scale).toInt())
                    val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                    bmp.eraseColor(Color.WHITE)
                    page.render(bmp, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
                    thumb = bmp
                }
            }
            // Note: the returned file descriptor is owned by the renderer; pfd is closed by
            // ParcelFileDescriptor.close after renderer is disposed (done in finally).
            // Copy thumbnail reference out before renderer closes.
            val result = PdfInfo(name, size, count, thumb)
            return result
        }
    } catch (t: Throwable) {
        throw t
    } finally {
        runCatching { pfd.close() }
    }
}

/** PDF import page: file info + thumbnail + start; text-layer PDFs open immediately (plan §6.3). */
@Composable
fun ImportPdfScreen(
    uri: Uri,
    onBack: () -> Unit,
    onTextLayerReady: (String) -> Unit,
    onScannedPages: (String, Int) -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val scope = rememberCoroutineScope()
    var info by remember { mutableStateOf<PdfInfo?>(null) }
    var infoError by remember { mutableStateOf<String?>(null) }
    var working by remember { mutableStateOf(false) }
    var workLabel by remember { mutableStateOf("") }
    var error by remember { mutableStateOf<String?>(null) }

    LaunchedEffect(uri) {
        withContext(Dispatchers.IO) {
            runCatching { readPdfInfo(context, uri) }.fold(
                onSuccess = { info = it },
                onFailure = { infoError = it.message ?: "文件读取失败" },
            )
        }
    }

    Column(Modifier.fillMaxSize()) {
        Stage6TopBar(title = "PDF 导入", onBack = onBack)
        Column(Modifier.padding(horizontal = Stage6Space.pageHorizontal).weight(1f)) {
            val current = info
            if (current == null && infoError == null) {
                Spacer(Modifier.height(Stage6Space.x6))
                LinearProgressIndicator(Modifier.fillMaxWidth(), color = palette.accent, trackColor = palette.surface2)
                Spacer(Modifier.height(Stage6Space.x3))
                Text("正在读取 PDF 信息…", style = MaterialTheme.typography.bodyMedium, color = palette.textSecondary)
            } else if (current == null) {
                Stage6Card(Modifier.fillMaxWidth().padding(top = Stage6Space.x4), backgroundColor = palette.surface1) {
                    Text(
                        "PDF 读取失败：${infoError ?: "文件格式不支持或没有读取权限"}",
                        style = MaterialTheme.typography.bodyMedium,
                        color = palette.error,
                    )
                }
            } else {
                Stage6Card(Modifier.fillMaxWidth().padding(top = Stage6Space.x4), contentPadding = 16) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Box(
                            Modifier
                                .size(width = 72.dp, height = 96.dp)
                                .background(palette.surface2, Stage6Corners.paper()),
                            contentAlignment = Alignment.Center,
                        ) {
                            val thumb = current.thumbnail
                            if (thumb != null) {
                                androidx.compose.foundation.Image(
                                    bitmap = remember(thumb) { thumb.asImageBitmap() },
                                    contentDescription = "PDF 首页缩略图",
                                    contentScale = ContentScale.Crop,
                                    modifier = Modifier.fillMaxSize(),
                                )
                            } else {
                                Icon(Icons.Outlined.Description, contentDescription = null, tint = palette.textMuted)
                            }
                        }
                        Spacer(Modifier.width(Stage6Space.x3))
                        Column(Modifier.weight(1f)) {
                            Text(
                                current.name,
                                style = MaterialTheme.typography.titleMedium,
                                color = palette.textPrimary,
                                maxLines = 2,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Spacer(Modifier.height(2.dp))
                            Text(
                                "${formatBytes(current.sizeBytes)} · ${current.pageCount} 页",
                                style = MaterialTheme.typography.bodySmall,
                                color = palette.textSecondary,
                            )
                            Spacer(Modifier.height(2.dp))
                            Text(
                                "文字版 PDF 将直接生成可编辑文本；扫描版 PDF 逐页本地识别。",
                                style = MaterialTheme.typography.bodySmall,
                                color = palette.textMuted,
                            )
                        }
                    }
                }
            }
            error?.let {
                Spacer(Modifier.height(Stage6Space.x3))
                Text(it, style = MaterialTheme.typography.bodySmall, color = palette.error)
            }
            if (working) {
                Spacer(Modifier.height(Stage6Space.x3))
                LinearProgressIndicator(Modifier.fillMaxWidth(), color = palette.accent, trackColor = palette.surface2)
                Spacer(Modifier.height(Stage6Space.x2))
                Text(workLabel, style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
            }
        }
        Box(Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(vertical = Stage6Space.x3)) {
            Stage6PrimaryButton(
                text = if (working) "正在处理…" else "开始识别",
                enabled = info != null && !working,
                modifier = Modifier.fillMaxWidth(),
                onClick = {
                    error = null
                    working = true
                    workLabel = "正在读取 PDF…"
                    scope.launch {
                        val outcome = withContext(Dispatchers.IO) {
                            runCatching {
                                val smart = PdfImporter.importSmart(context, uri)
                                if (smart.hasTextLayer) {
                                    val name = info?.name ?: "document.pdf"
                                    val docTitle = name.removeSuffix(".pdf").ifBlank { "OCR Pro PDF" }
                                    val json = TextLayerDocument.build(docTitle, smart.nativeText ?: "", name)
                                    val store = DocumentStore(context)
                                    val docFile = store.newDocumentFile("pdf_text")
                                    store.write(docFile, json)
                                    runCatching { LibraryRepository(context).indexDocument(docFile, json) }
                                    Triple("text", docFile.absolutePath, 0)
                                } else {
                                    val title = (info?.name ?: "OCR Pro PDF").removeSuffix(".pdf").ifBlank { "OCR Pro PDF" }
                                    RecognitionWorker.enqueue(context, smart.pageImages, title)
                                    Triple("scan", title, smart.pageImages.size)
                                }
                            }
                        }
                        working = false
                        outcome.fold(
                            onSuccess = { (kind, a, b) ->
                                if (kind == "text") onTextLayerReady(a) else onScannedPages(a, b)
                            },
                            onFailure = { error = "导入失败：${it.message ?: "文件无法读取"}" },
                        )
                    }
                },
            )
        }
    }
}

internal fun formatBytes(bytes: Long): String = when {
    bytes < 0 -> "大小未知"
    bytes < 1024 -> "$bytes B"
    bytes < 1024 * 1024 -> String.format(Locale.US, "%.1f KB", bytes / 1024.0)
    else -> String.format(Locale.US, "%.1f MB", bytes / (1024.0 * 1024.0))
}
