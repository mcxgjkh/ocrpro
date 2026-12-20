package com.ocrpro.app.ui.screens

import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.transformable
import androidx.compose.foundation.gestures.rememberTransformableState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.automirrored.outlined.Redo
import androidx.compose.material.icons.automirrored.outlined.Undo
import androidx.compose.material.icons.outlined.ChevronLeft
import androidx.compose.material.icons.outlined.ChevronRight
import androidx.compose.material.icons.outlined.Fullscreen
import androidx.compose.material.icons.outlined.GridView
import androidx.compose.material.icons.outlined.MoreHoriz
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.RadioButton
import androidx.compose.material3.RadioButtonDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.TransformOrigin
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.data.OcrNode
import com.ocrpro.app.data.OcrPage
import com.ocrpro.app.data.OdmParser
import com.ocrpro.app.data.ParsedDocument
import com.ocrpro.app.native.NativeBridge
import com.ocrpro.app.ui.PageThumb
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6IconButton
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6Segmented
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag
import com.ocrpro.app.ui.theme.Stage6TextField
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

private enum class EditorMode { Text, Original }

private enum class SaveState { Saved, Dirty, Saving, Failed }

private enum class ExportFormat(val label: String, val extension: String, val mime: String) {
    Docx("Word（DOCX）", "docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document"),
    PdfText("PDF（文字排版）", "pdf", "application/pdf"),
    PdfFidelity("PDF（原稿保真，可搜索）", "pdf", "application/pdf"),
}

private sealed interface ExportPhase {
    data object Config : ExportPhase
    data class Exporting(val fileName: String) : ExportPhase
    data class Success(val fileName: String, val uri: Uri) : ExportPhase
    data class Failed(val fileName: String, val message: String) : ExportPhase
}

/** Stable multi-page thumbnail key: original image identity + page index (never index alone). */
private fun pageKey(page: OcrPage): String = com.ocrpro.app.ui.Stage6Logic.pageIdentityKey(page.index, page.originalImage)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun EditorScreen(
    store: DocumentStore,
    filePath: String,
    initialPage: Int = 0,
    openExportOnStart: Boolean = false,
    onBack: () -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val scope = rememberCoroutineScope()
    val repository = remember { LibraryRepository(context) }
    val file = remember(filePath) { File(filePath) }

    var json by remember { mutableStateOf(store.read(file)) }
    val handle = remember { NativeBridge.documentFromJson(json) }
    var parsed by remember { mutableStateOf(runCatching { OdmParser.parse(json) }.getOrNull()) }
    var selectedPageIndex by remember { mutableStateOf(initialPage) }
    var selectedNodeId by remember { mutableStateOf<String?>(null) }
    var editingNodeId by remember { mutableStateOf<String?>(null) }
    var mode by remember { mutableStateOf(EditorMode.Text) }
    var overviewVisible by remember { mutableStateOf(false) }
    var fullscreenImage by remember { mutableStateOf(false) }
    var saveState by remember { mutableStateOf(SaveState.Saved) }
    var editRevision by remember { mutableStateOf(0) }
    var message by remember { mutableStateOf<String?>(null) }
    var menuOpen by remember { mutableStateOf(false) }

    // Export sheet state
    var exportVisible by remember { mutableStateOf(openExportOnStart) }
    var exportFormat by remember { mutableStateOf(ExportFormat.Docx) }
    var exportName by remember { mutableStateOf("") }
    var exportPhase by remember { mutableStateOf<ExportPhase>(ExportPhase.Config) }
    var exportError by remember { mutableStateOf<String?>(null) }

    val pages: List<OcrPage> = parsed?.pages ?: emptyList()
    val safePageIndex = selectedPageIndex.coerceIn(0, (pages.size - 1).coerceAtLeast(0))
    val currentPage: OcrPage? = pages.getOrNull(safePageIndex)

    fun defaultExportName(): String {
        val title = parsed?.title?.trim().orEmpty()
        return title.ifBlank { file.nameWithoutExtension }.ifBlank { "OCR Pro" }
    }

    fun refresh() {
        if (handle != 0L) {
            json = NativeBridge.documentToJson(handle, 2) ?: json
            parsed = runCatching { OdmParser.parse(json) }.getOrNull()
        }
    }

    fun save(showMessage: Boolean = false): Boolean {
        if (handle == 0L) return false
        saveState = SaveState.Saving
        val docJson = NativeBridge.documentToJson(handle, 2)
        if (docJson == null) {
            saveState = SaveState.Failed
            message = "保存失败：无法序列化文档"
            return false
        }
        return runCatching {
            store.write(file, docJson)
            json = docJson
            saveState = SaveState.Saved
            if (showMessage) message = "已保存"
            scope.launch(Dispatchers.IO) {
                runCatching { repository.indexDocument(file, docJson) }
            }
            true
        }.getOrElse {
            saveState = SaveState.Failed
            message = "保存失败：${it.message ?: "写入错误"}（修改仍保留在内存中，可重试）"
            false
        }
    }

    fun markDirty() {
        saveState = SaveState.Dirty
        editRevision += 1
    }

    // Autosave 30 s after the latest edit while dirty.
    LaunchedEffect(editRevision) {
        if (editRevision == 0) return@LaunchedEffect
        delay(30_000)
        if (saveState != SaveState.Saved) save()
    }

    // Leaving the app (process stop) should not lose edits: save when handle goes away.
    DisposableEffect(handle) {
        onDispose {
            if (handle != 0L) {
                runCatching {
                    val latest = NativeBridge.documentToJson(handle, 2)
                    if (latest != null) store.write(file, latest)
                }
                NativeBridge.destroy(handle)
            }
        }
    }

    fun handleBack() {
        // Priority: close edit state first, then overview, then save-and-leave.
        when {
            editingNodeId != null -> { editingNodeId = null }
            overviewVisible -> overviewVisible = false
            else -> {
                if (handle != 0L && saveState != SaveState.Saved) {
                    if (!save(true)) return // failed: keep the user here with an explicit message
                }
                onBack()
            }
        }
    }

    val launcherDocx = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(ExportFormat.Docx.mime)
    ) { uri -> onExportUriChosen(uri, context, scope, handle, pages, exportFormat, exportName, defaultExportName(), file, setExportPhase = { exportPhase = it }) }

    val launcherPdf = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(ExportFormat.PdfText.mime)
    ) { uri -> onExportUriChosen(uri, context, scope, handle, pages, exportFormat, exportName, defaultExportName(), file, setExportPhase = { exportPhase = it }) }

    fun chooseLocation() {
        val base = exportName.trim().ifBlank { defaultExportName() }
        val suggested = com.ocrpro.app.ui.Stage6Logic.suggestedExportFileName(base, exportFormat.extension)
        exportError = null
        runCatching {
            if (exportFormat == ExportFormat.Docx) launcherDocx.launch(suggested) else launcherPdf.launch(suggested)
        }.onFailure { exportError = "无法打开系统文件选择器：${it.message}" }
    }

    if (overviewVisible) {
        BackHandler { overviewVisible = false }
        PageOverview(
            pages = pages,
            onBack = { overviewVisible = false },
            onSelect = { index ->
                selectedPageIndex = index
                selectedNodeId = null
                editingNodeId = null
                overviewVisible = false
            },
        )
    } else {
        BackHandler { handleBack() }
        Column(Modifier.fillMaxSize()) {
            // ---------- Top bar ----------
            Row(
                modifier = Modifier.fillMaxWidth().height(56.dp).padding(horizontal = 2.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Stage6IconButton(
                    icon = Icons.AutoMirrored.Outlined.ArrowBack,
                    contentDescription = "返回",
                    onClick = { handleBack() },
                )
                Column(Modifier.weight(1f).padding(horizontal = 4.dp)) {
                    Text(
                        text = parsed?.title?.ifBlank { file.name } ?: file.name,
                        style = MaterialTheme.typography.titleMedium,
                        color = palette.textPrimary,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = when (saveState) {
                            SaveState.Saved -> "已保存"
                            SaveState.Dirty -> "未保存"
                            SaveState.Saving -> "保存中…"
                            SaveState.Failed -> "保存失败"
                        },
                        style = MaterialTheme.typography.labelSmall,
                        color = when (saveState) {
                            SaveState.Failed -> palette.error
                            SaveState.Dirty -> palette.warning
                            else -> palette.textMuted
                        },
                    )
                }
                Box {
                    Stage6IconButton(
                        icon = Icons.Outlined.MoreHoriz,
                        contentDescription = "更多操作",
                        onClick = { menuOpen = true },
                    )
                    DropdownMenu(
                        expanded = menuOpen,
                        onDismissRequest = { menuOpen = false },
                        containerColor = palette.overlay,
                    ) {
                        DropdownMenuItem(
                            text = { Text("全部确认低置信度", color = palette.textPrimary) },
                            onClick = {
                                menuOpen = false
                                val count = if (handle != 0L) NativeBridge.confirmAllReview(handle) else 0
                                if (count > 0) {
                                    refresh()
                                    markDirty()
                                    message = "已批量确认 $count 处低置信度文字"
                                } else {
                                    message = "没有待复核的低置信度文字"
                                }
                            },
                        )
                        DropdownMenuItem(
                            text = { Text("页面总览", color = palette.textPrimary) },
                            onClick = { menuOpen = false; overviewVisible = true },
                        )
                        DropdownMenuItem(
                            text = { Text("保存", color = palette.textPrimary) },
                            onClick = { menuOpen = false; save(true) },
                        )
                    }
                }
            }

            // ---------- Multi-page thumbnail strip (LazyRow, stable keys) ----------
            if (pages.size > 1) {
                val listState = rememberLazyListState()
                LaunchedEffect(safePageIndex, pages.size) {
                    if (pages.isNotEmpty()) {
                        runCatching { listState.animateScrollToItem(safePageIndex) }
                    }
                }
                LazyRow(
                    state = listState,
                    modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
                    contentPadding = PaddingValues(horizontal = Stage6Space.pageHorizontal),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    items(pages.size, key = { pageKey(pages[it]) }) { index ->
                        val page = pages[index]
                        val selected = index == safePageIndex
                        Column(
                            horizontalAlignment = Alignment.CenterHorizontally,
                            modifier = Modifier.clickable {
                                selectedPageIndex = index
                                selectedNodeId = null
                                editingNodeId = null
                            },
                        ) {
                            Box(
                                Modifier
                                    .size(width = 42.dp, height = 54.dp)
                                    .background(palette.surface2, Stage6Corners.paper())
                                    .border(
                                        width = if (selected) 1.5.dp else 1.dp,
                                        color = if (selected) palette.accent else palette.border,
                                        shape = Stage6Corners.paper(),
                                    ),
                            ) {
                                if (page.originalImage.isNotBlank()) {
                                    PageThumb(
                                        path = page.originalImage,
                                        modifier = Modifier.fillMaxSize(),
                                        reqW = 84,
                                        reqH = 108,
                                    )
                                } else {
                                    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                                        Text("${page.index + 1}", style = MaterialTheme.typography.labelSmall, color = palette.textMuted)
                                    }
                                }
                            }
                            Text(
                                "${page.index + 1}",
                                style = MaterialTheme.typography.labelSmall,
                                color = if (selected) palette.accent else palette.textMuted,
                                modifier = Modifier.padding(top = 2.dp),
                            )
                        }
                    }
                }
            }

            // ---------- Mode segmented control ----------
            Box(Modifier.fillMaxWidth().padding(horizontal = Stage6Space.pageHorizontal, vertical = 8.dp)) {
                Stage6Segmented(
                    options = listOf("文本", "原图"),
                    selectedIndex = if (mode == EditorMode.Text) 0 else 1,
                    onSelect = { index ->
                        mode = if (index == 0) EditorMode.Text else EditorMode.Original
                        if (mode == EditorMode.Text) fullscreenImage = false
                    },
                    modifier = Modifier.fillMaxWidth(),
                )
            }

            message?.let { text ->
                Text(
                    text,
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textSecondary,
                    modifier = Modifier.padding(horizontal = Stage6Space.pageHorizontal, vertical = 2.dp),
                )
            }

            // ---------- Content ----------
            Box(Modifier.weight(1f).fillMaxWidth()) {
                if (pages.isEmpty()) {
                    Text(
                        "这个文档没有可显示的页面。",
                        style = MaterialTheme.typography.bodyMedium,
                        color = palette.textMuted,
                        modifier = Modifier.align(Alignment.Center),
                    )
                } else if (mode == EditorMode.Text) {
                    val page = currentPage
                    if (page != null) {
                        TextPanel(
                            page = page,
                            selectedNodeId = selectedNodeId,
                            editingNodeId = editingNodeId,
                            onSelect = { node -> selectedNodeId = node.id },
                            onStartEdit = { node ->
                                selectedNodeId = node.id
                                editingNodeId = node.id
                            },
                            onFinishEdit = { node, newText ->
                                if (newText != node.text) {
                                    if (handle != 0L) {
                                        NativeBridge.applyEdit(handle, node.pageIndex, node.id, newText)
                                        refresh()
                                        markDirty()
                                    }
                                }
                                editingNodeId = null
                            },
                            onConfirm = { node ->
                                if (handle != 0L) {
                                    NativeBridge.confirmNode(handle, node.pageIndex, node.id)
                                    refresh()
                                    markDirty()
                                    message = "已确认该处文字"
                                }
                            },
                            onLocate = { node ->
                                selectedNodeId = node.id
                                mode = EditorMode.Original
                            },
                        )
                    }
                } else {
                    val page = currentPage
                    if (page != null) {
                        OriginalPanel(
                            page = page,
                            selectedNodeId = selectedNodeId,
                            onNodeTapped = { node ->
                                selectedNodeId = node.id
                                editingNodeId = null
                            },
                            onBackToText = { nodeId ->
                                selectedNodeId = nodeId
                                mode = EditorMode.Text
                            },
                            onFullscreen = { fullscreenImage = true },
                        )
                    }
                }
            }

            // ---------- Bottom action bar ----------
            com.ocrpro.app.ui.theme.Stage6Divider()
            Row(
                modifier = Modifier.fillMaxWidth().height(60.dp).padding(horizontal = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Stage6IconButton(
                    icon = Icons.Outlined.ChevronLeft,
                    contentDescription = "上一页",
                    enabled = safePageIndex > 0,
                    onClick = {
                        selectedPageIndex = (safePageIndex - 1).coerceAtLeast(0)
                        selectedNodeId = null
                        editingNodeId = null
                    },
                )
                Text(
                    text = if (pages.isEmpty()) "0 / 0" else "${safePageIndex + 1} / ${pages.size}",
                    style = MaterialTheme.typography.titleLarge.copy(
                        fontSize = com.ocrpro.app.ui.theme.Stage6FontSizes.pageNumberLarge.sp,
                        fontFeatureSettings = "tnum",
                    ),
                    color = palette.textPrimary,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.width(84.dp),
                )
                Stage6IconButton(
                    icon = Icons.Outlined.ChevronRight,
                    contentDescription = "下一页",
                    enabled = safePageIndex < pages.size - 1,
                    onClick = {
                        selectedPageIndex = (safePageIndex + 1).coerceAtMost((pages.size - 1).coerceAtLeast(0))
                        selectedNodeId = null
                        editingNodeId = null
                    },
                )
                Spacer(Modifier.weight(1f))
                Stage6IconButton(
                    icon = Icons.AutoMirrored.Outlined.Undo,
                    contentDescription = "撤销",
                    enabled = handle != 0L,
                    onClick = {
                        if (handle != 0L && NativeBridge.undo(handle)) {
                            refresh()
                            markDirty()
                            message = "已撤销"
                        } else {
                            message = "没有可撤销的操作"
                        }
                    },
                )
                Stage6IconButton(
                    icon = Icons.AutoMirrored.Outlined.Redo,
                    contentDescription = "重做",
                    enabled = handle != 0L,
                    onClick = {
                        if (handle != 0L && NativeBridge.redo(handle)) {
                            refresh()
                            markDirty()
                            message = "已重做"
                        } else {
                            message = "没有可重做的操作"
                        }
                    },
                )
                Spacer(Modifier.width(4.dp))
                Surface(
                    onClick = {
                        exportName = defaultExportName()
                        exportPhase = ExportPhase.Config
                        exportError = null
                        exportVisible = true
                    },
                    shape = Stage6Corners.button(),
                    color = palette.accent,
                    contentColor = palette.onAccent,
                    modifier = Modifier.height(44.dp),
                ) {
                    Box(Modifier.padding(horizontal = 14.dp), contentAlignment = Alignment.Center) {
                        Text("导出", style = MaterialTheme.typography.labelLarge)
                    }
                }
                Spacer(Modifier.width(4.dp))
            }
        }
    }

    // ---------- Fullscreen original image dialog (back closes it first) ----------
    if (fullscreenImage && currentPage != null) {
        Dialog(
            onDismissRequest = { fullscreenImage = false },
            properties = DialogProperties(usePlatformDefaultWidth = false),
        ) {
            Box(Modifier.fillMaxSize().background(Color.Black)) {
                ZoomablePage(
                    page = currentPage!!,
                    selectedNodeId = selectedNodeId,
                    onNodeTapped = null,
                    modifier = Modifier.fillMaxSize(),
                )
                Stage6IconButton(
                    icon = Icons.Outlined.Fullscreen,
                    contentDescription = "退出全屏原图",
                    tint = Color.White,
                    onClick = { fullscreenImage = false },
                    modifier = Modifier.align(Alignment.TopEnd).padding(12.dp),
                )
            }
        }
    }

    // ---------- Export bottom sheet ----------
    if (exportVisible) {
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        ModalBottomSheet(
            onDismissRequest = {
                if (exportPhase !is ExportPhase.Exporting) exportVisible = false
            },
            sheetState = sheetState,
            shape = Stage6Corners.sheet(),
            containerColor = palette.overlay,
        ) {
            ExportSheetContent(
                phase = exportPhase,
                format = exportFormat,
                onFormatChange = { exportFormat = it },
                name = exportName,
                onNameChange = { exportName = it },
                error = exportError,
                onExport = { chooseLocation() },
                onOpen = { uri -> openExported(context, uri, exportFormat.mime) },
                onShare = { uri -> shareExported(context, uri, exportFormat.mime) },
                onDone = {
                    exportVisible = false
                    exportPhase = ExportPhase.Config
                },
                onRetry = { exportPhase = ExportPhase.Config },
                hasDoc = handle != 0L,
            )
        }
    }
}

// ============================================================================
// Export helpers
// ============================================================================

private fun onExportUriChosen(
    uri: Uri?,
    context: Context,
    scope: kotlinx.coroutines.CoroutineScope,
    handle: Long,
    pages: List<OcrPage>,
    format: ExportFormat,
    name: String,
    defaultName: String,
    file: File,
    setExportPhase: (ExportPhase) -> Unit,
) {
    // null = user cancelled the system picker -> stay on the export form (format/name kept).
    if (uri == null) return
    val displayName = name.trim().ifBlank { defaultName }
    setExportPhase(ExportPhase.Exporting(displayName))
    scope.launch {
        val result = withContext(Dispatchers.IO) {
            runCatching {
                if (handle == 0L) error("文档句柄无效")
                val exportDir = File(context.cacheDir, "exports").apply { mkdirs() }
                val temp = File(exportDir, "export_${System.currentTimeMillis()}.${format.extension}")
                try {
                    val ok = when (format) {
                        ExportFormat.Docx -> NativeBridge.exportDocx(handle, temp.absolutePath, false, false)
                        ExportFormat.PdfText -> NativeBridge.exportPdf(handle, temp.absolutePath, false, emptyArray())
                        ExportFormat.PdfFidelity -> NativeBridge.exportPdf(
                            handle, temp.absolutePath, true,
                            pages.map { it.originalImage }.toTypedArray(),
                        )
                    }
                    if (!ok) error(NativeBridge.lastError().ifBlank { "导出失败" })
                    if (!temp.isFile || temp.length() == 0L) error("导出文件为空")
                    // Copy to the user-chosen SAF location; success is only reported after
                    // the output stream is fully written and closed (plan §10.3).
                    context.contentResolver.openOutputStream(uri)?.use { output ->
                        temp.inputStream().use { input -> input.copyTo(output) }
                    } ?: error("无法写入所选位置")
                    true
                } finally {
                    temp.delete()
                }
            }
        }
        result.fold(
            onSuccess = { setExportPhase(ExportPhase.Success(displayName, uri)) },
            onFailure = { setExportPhase(ExportPhase.Failed(displayName, it.message ?: "导出失败")) },
        )
    }
}

private fun openExported(context: Context, uri: Uri, mime: String) {
    runCatching {
        val intent = Intent(Intent.ACTION_VIEW).apply {
            setDataAndType(uri, mime)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(intent)
    }
}

private fun shareExported(context: Context, uri: Uri, mime: String) {
    runCatching {
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = mime
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(Intent.createChooser(intent, "分享导出文件"))
    }
}

@Composable
private fun ExportSheetContent(
    phase: ExportPhase,
    format: ExportFormat,
    onFormatChange: (ExportFormat) -> Unit,
    name: String,
    onNameChange: (String) -> Unit,
    error: String?,
    onExport: () -> Unit,
    onOpen: (Uri) -> Unit,
    onShare: (Uri) -> Unit,
    onDone: () -> Unit,
    onRetry: () -> Unit,
    hasDoc: Boolean,
) {
    val palette = LocalStage6Palette.current
    Column(
        Modifier
            .fillMaxWidth()
            .padding(horizontal = Stage6Space.pageHorizontal)
            .padding(bottom = Stage6Space.x6),
    ) {
        when (phase) {
            is ExportPhase.Config -> {
                Text("导出", style = MaterialTheme.typography.titleLarge, color = palette.textPrimary)
                Spacer(Modifier.height(Stage6Space.x3))
                Text("格式", style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
                Spacer(Modifier.height(Stage6Space.x1))
                ExportFormat.entries.forEach { option ->
                    Row(
                        Modifier.fillMaxWidth().clickable { onFormatChange(option) }.padding(vertical = 2.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        RadioButton(
                            selected = format == option,
                            onClick = { onFormatChange(option) },
                            colors = RadioButtonDefaults.colors(
                                selectedColor = palette.accent,
                                unselectedColor = palette.textMuted,
                            ),
                        )
                        Text(option.label, style = MaterialTheme.typography.bodyLarge, color = palette.textPrimary)
                    }
                }
                Spacer(Modifier.height(Stage6Space.x2))
                Text("文件名称", style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
                Spacer(Modifier.height(Stage6Space.x1))
                Stage6TextField(
                    value = name,
                    onValueChange = { onNameChange(it) },
                    placeholder = "文件名（不含扩展名）",
                    modifier = Modifier.fillMaxWidth(),
                )
                error?.let {
                    Spacer(Modifier.height(Stage6Space.x2))
                    Text(it, style = MaterialTheme.typography.bodySmall, color = palette.error)
                }
                Spacer(Modifier.height(Stage6Space.x4))
                Text(
                    "下一步在系统文件选择器中选择保存位置（例如「下载」）。",
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textMuted,
                )
                Spacer(Modifier.height(Stage6Space.x2))
                Stage6PrimaryButton(
                    text = "选择保存位置",
                    onClick = onExport,
                    enabled = hasDoc,
                    modifier = Modifier.fillMaxWidth(),
                )
            }

            is ExportPhase.Exporting -> {
                Text("正在导出", style = MaterialTheme.typography.titleLarge, color = palette.textPrimary)
                Spacer(Modifier.height(Stage6Space.x3))
                LinearProgressIndicator(
                    modifier = Modifier.fillMaxWidth().height(4.dp),
                    color = palette.accent,
                    trackColor = palette.surface2,
                )
                Spacer(Modifier.height(Stage6Space.x2))
                Text("${phase.fileName} · 正在写入所选位置…", style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
                Spacer(Modifier.height(Stage6Space.x5))
            }

            is ExportPhase.Success -> {
                Text("导出成功", style = MaterialTheme.typography.titleLarge, color = palette.success)
                Spacer(Modifier.height(Stage6Space.x2))
                Text("${phase.fileName}.${format.extension}", style = MaterialTheme.typography.bodyLarge, color = palette.textPrimary)
                Spacer(Modifier.height(Stage6Space.x4))
                Row(horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3)) {
                    Stage6Tag(
                        "打开",
                        tint = palette.accent,
                        background = palette.accentBg,
                        modifier = Modifier.clickable { onOpen(phase.uri) },
                    )
                    Stage6Tag(
                        "分享",
                        tint = palette.accent,
                        background = palette.accentBg,
                        modifier = Modifier.clickable { onShare(phase.uri) },
                    )
                }
                Spacer(Modifier.height(Stage6Space.x5))
                Stage6PrimaryButton(text = "完成", onClick = onDone, modifier = Modifier.fillMaxWidth())
            }

            is ExportPhase.Failed -> {
                Text("导出失败", style = MaterialTheme.typography.titleLarge, color = palette.error)
                Spacer(Modifier.height(Stage6Space.x2))
                Text(phase.message, style = MaterialTheme.typography.bodyMedium, color = palette.textSecondary)
                Spacer(Modifier.height(Stage6Space.x4))
                Row(horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3)) {
                    Stage6PrimaryButton(
                        text = "重试",
                        onClick = onExport,
                        modifier = Modifier.weight(1f),
                    )
                    androidx.compose.material3.Surface(
                        onClick = onRetry,
                        shape = Stage6Corners.button(),
                        color = Color.Transparent,
                        contentColor = palette.textPrimary,
                        border = BorderStroke(1.dp, palette.border),
                        modifier = Modifier.weight(1f).height(48.dp),
                    ) {
                        Box(contentAlignment = Alignment.Center) {
                            Text("修改设置", style = MaterialTheme.typography.labelLarge)
                        }
                    }
                }
            }
        }
    }
}

// ============================================================================
// Page overview (3-column grid)
// ============================================================================

@Composable
private fun PageOverview(
    pages: List<OcrPage>,
    onBack: () -> Unit,
    onSelect: (Int) -> Unit,
) {
    val palette = LocalStage6Palette.current
    Column(Modifier.fillMaxSize()) {
        com.ocrpro.app.ui.theme.Stage6TopBar(title = "页面总览", onBack = onBack)
        if (pages.isEmpty()) {
            Text("暂无页面", style = MaterialTheme.typography.bodyMedium, color = palette.textMuted, modifier = Modifier.padding(Stage6Space.pageHorizontal))
        } else {
            LazyVerticalGrid(
                columns = GridCells.Fixed(3),
                contentPadding = PaddingValues(Stage6Space.pageHorizontal),
                horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3),
                verticalArrangement = Arrangement.spacedBy(Stage6Space.x3),
            ) {
                items(pages.size, key = { pageKey(pages[it]) }) { index ->
                    val page = pages[index]
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        modifier = Modifier.clickable { onSelect(index) },
                    ) {
                        Box(
                            Modifier
                                .fillMaxWidth()
                                .aspectRatio(0.72f)
                                .background(palette.surface2, Stage6Corners.paper())
                                .border(1.dp, palette.border, Stage6Corners.paper()),
                        ) {
                            if (page.originalImage.isNotBlank()) {
                                PageThumb(page.originalImage, Modifier.fillMaxSize(), reqW = 180, reqH = 250)
                            }
                        }
                        Text(
                            "第 ${page.index + 1} 页",
                            style = MaterialTheme.typography.labelSmall,
                            color = palette.textSecondary,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                    }
                }
            }
        }
    }
}

// ============================================================================
// Text mode panel
// ============================================================================

@Composable
private fun TextPanel(
    page: OcrPage,
    selectedNodeId: String?,
    editingNodeId: String?,
    onSelect: (OcrNode) -> Unit,
    onStartEdit: (OcrNode) -> Unit,
    onFinishEdit: (OcrNode, String) -> Unit,
    onConfirm: (OcrNode) -> Unit,
    onLocate: (OcrNode) -> Unit,
) {
    val palette = LocalStage6Palette.current
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(horizontal = Stage6Space.pageHorizontal, vertical = 4.dp),
    ) {
        item {
            Text(
                "黄色底 = 低置信度待复核（导出时不会带出黄色）。点文字可编辑，修改保留原始识别文本。",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
                modifier = Modifier.padding(bottom = Stage6Space.x2),
            )
        }
        if (page.nodes.isEmpty()) {
            item {
                Text(
                    "本页没有识别到文字区域。",
                    style = MaterialTheme.typography.bodyMedium,
                    color = palette.textMuted,
                    modifier = Modifier.padding(vertical = Stage6Space.x4),
                )
            }
        }
        items(page.nodes, key = { it.id }) { node ->
            NodeEditorItem(
                node = node,
                selected = node.id == selectedNodeId,
                editing = node.id == editingNodeId,
                onSelect = { onSelect(node) },
                onStartEdit = { onStartEdit(node) },
                onFinishEdit = { text -> onFinishEdit(node, text) },
                onConfirm = { onConfirm(node) },
                onLocate = { onLocate(node) },
            )
        }
    }
}

@Composable
private fun NodeEditorItem(
    node: OcrNode,
    selected: Boolean,
    editing: Boolean,
    onSelect: () -> Unit,
    onStartEdit: () -> Unit,
    onFinishEdit: (String) -> Unit,
    onConfirm: () -> Unit,
    onLocate: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    var draft by remember(node.id, editing) { mutableStateOf(node.text) }
    val background = when {
        editing -> palette.accentBg
        selected -> palette.surface2
        node.needsReview -> palette.reviewBg
        else -> Color.Transparent
    }
    Column(
        Modifier
            .fillMaxWidth()
            .padding(vertical = 3.dp)
            .background(background, Stage6Corners.field())
            .border(
                1.dp,
                when {
                    selected || editing -> palette.accent
                    node.needsReview -> palette.warning.copy(alpha = 0.5f)
                    else -> Color.Transparent
                },
                Stage6Corners.field(),
            )
            .padding(horizontal = Stage6Space.x3, vertical = Stage6Space.x2),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = buildString {
                    append("置信度 ")
                    append("%.2f".format(node.confidence))
                    if (node.originalHighlighter) append(" · 原稿荧光笔")
                },
                style = MaterialTheme.typography.labelSmall,
                color = palette.textMuted,
                modifier = Modifier.weight(1f),
            )
            if (node.needsReview) {
                Stage6Tag("待复核", tint = palette.warning, background = palette.surface1)
                Spacer(Modifier.width(4.dp))
                TextButton(onClick = onConfirm) {
                    Text("确认", color = palette.accent, style = MaterialTheme.typography.labelSmall)
                }
            }
            TextButton(onClick = onLocate) {
                Text("原图定位", color = palette.textSecondary, style = MaterialTheme.typography.labelSmall)
            }
        }
        if (editing) {
            Stage6TextField(
                value = draft,
                onValueChange = { draft = it },
                singleLine = false,
                placeholder = "输入文字",
                modifier = Modifier.fillMaxWidth(),
                textStyle = MaterialTheme.typography.bodyLarge,
            )
            Row(
                Modifier.fillMaxWidth().padding(top = 4.dp),
                horizontalArrangement = Arrangement.End,
            ) {
                TextButton(onClick = { draft = node.text; onFinishEdit(node.text) }) {
                    Text("取消", color = palette.textSecondary)
                }
                TextButton(onClick = { onFinishEdit(draft) }) {
                    Text("完成", color = palette.accent)
                }
            }
        } else {
            Text(
                text = node.text.ifBlank { "（空）" },
                style = MaterialTheme.typography.bodyLarge,
                color = if (node.text.isBlank()) palette.textMuted else palette.textPrimary,
                modifier = Modifier.fillMaxWidth().clickable { onSelect(); onStartEdit() }.padding(vertical = 2.dp),
            )
            if (node.needsReview && node.originalText.isNotBlank() && node.originalText != node.text) {
                Text(
                    "原始识别：${node.originalText}",
                    style = MaterialTheme.typography.labelSmall,
                    color = palette.textMuted,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

// ============================================================================
// Original-image mode: pinch zoom / pan / double-tap zoom / box hit testing
// ============================================================================

@Composable
private fun OriginalPanel(
    page: OcrPage,
    selectedNodeId: String?,
    onNodeTapped: (OcrNode) -> Unit,
    onBackToText: (String) -> Unit,
    onFullscreen: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    Column(Modifier.fillMaxSize()) {
        Row(
            Modifier.fillMaxWidth().padding(horizontal = Stage6Space.pageHorizontal),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "双指缩放 · 拖动平移 · 双击放大 · 点击文字框定位到文本",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
                modifier = Modifier.weight(1f),
            )
            TextButton(onClick = onFullscreen) {
                Icon(Icons.Outlined.Fullscreen, contentDescription = null, tint = palette.textSecondary, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(4.dp))
                Text("全屏", color = palette.textSecondary, style = MaterialTheme.typography.labelSmall)
            }
        }
        ZoomablePage(
            page = page,
            selectedNodeId = selectedNodeId,
            onNodeTapped = { node ->
                onNodeTapped(node)
                onBackToText(node.id)
            },
            modifier = Modifier.fillMaxSize().padding(horizontal = 8.dp, vertical = 4.dp),
        )
    }
}

/**
 * Zoomable page preview. Hit testing maps tap coordinates back through the same
 * transform + fit-rect used to draw the image, so boxes follow ODM page coordinates
 * (never screen-coordinate guesses).
 */
@Composable
private fun ZoomablePage(
    page: OcrPage,
    selectedNodeId: String?,
    onNodeTapped: ((OcrNode) -> Unit)?,
    modifier: Modifier = Modifier,
) {
    val palette = LocalStage6Palette.current
    var scale by remember(page.index, page.originalImage) { mutableStateOf(1f) }
    var offset by remember(page.index, page.originalImage) { mutableStateOf(Offset.Zero) }
    var containerSize by remember { mutableStateOf(IntSize.Zero) }

    val bitmapState = androidx.compose.runtime.produceState<Bitmap?>(initialValue = null, page.originalImage) {
        value = withContext(Dispatchers.IO) {
            runCatching {
                if (page.originalImage.isBlank()) return@runCatching null
                val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
                BitmapFactory.decodeFile(page.originalImage, bounds)
                if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return@runCatching null
                var sample = 1
                val maxSide = 1600
                while (bounds.outWidth / (sample * 2) >= maxSide || bounds.outHeight / (sample * 2) >= maxSide) sample *= 2
                BitmapFactory.decodeFile(page.originalImage, BitmapFactory.Options().apply { inSampleSize = sample })
            }.getOrNull()
        }
    }
    val bitmap = bitmapState.value

    val transformState = rememberTransformableState { zoomChange, panChange, _ ->
        val newScale = (scale * zoomChange).coerceIn(1f, 6f)
        scale = newScale
        if (newScale <= 1f) {
            offset = Offset.Zero
        } else {
            offset += panChange
        }
    }

    // Fit rect of the page inside the container (ContentScale.Fit), in content coordinates.
    fun fitRect(): FloatArray {
        val cw = containerSize.width.toFloat()
        val ch = containerSize.height.toFloat()
        val pw = page.width.toFloat().coerceAtLeast(1f)
        val ph = page.height.toFloat().coerceAtLeast(1f)
        val fit = minOf(cw / pw, ch / ph)
        val dw = pw * fit
        val dh = ph * fit
        return floatArrayOf((cw - dw) / 2f, (ch - dh) / 2f, dw, dh)
    }

    Box(
        modifier = modifier
            .clipToBounds()
            .onSizeChanged { containerSize = it }
            .pointerInput(page.index, page.nodes, containerSize) {
                detectTapGestures(
                    onDoubleTap = {
                        if (scale > 1.2f) {
                            scale = 1f
                            offset = Offset.Zero
                        } else {
                            scale = 2.5f
                        }
                    },
                    onTap = { tap ->
                        if (onNodeTapped == null || containerSize == IntSize.Zero) return@detectTapGestures
                        // Inverse of graphicsLayer transform around center.
                        val cx = containerSize.width / 2f
                        val cy = containerSize.height / 2f
                        val contentX = (tap.x - cx - offset.x) / scale + cx
                        val contentY = (tap.y - cy - offset.y) / scale + cy
                        val rect = fitRect()
                        val px = (contentX - rect[0]) / rect[2] * page.width
                        val py = (contentY - rect[1]) / rect[3] * page.height
                        val hit = page.nodes
                            .filter { px >= it.x && px <= it.x + it.w && py >= it.y && py <= it.y + it.h }
                            .minByOrNull { it.w * it.h }
                        if (hit != null) onNodeTapped(hit)
                    },
                )
            }
            .transformable(transformState),
    ) {
        if (bitmap != null) {
            Image(
                bitmap = bitmap.asImageBitmap(),
                contentDescription = "原始页面（可缩放）",
                contentScale = ContentScale.Fit,
                modifier = Modifier
                    .fillMaxSize()
                    .graphicsLayer {
                        scaleX = scale
                        scaleY = scale
                        translationX = offset.x
                        translationY = offset.y
                        transformOrigin = TransformOrigin.Center
                    },
            )
        } else {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text("原图加载失败或无原图", style = MaterialTheme.typography.bodySmall, color = palette.textMuted)
            }
        }
        // Box overlay uses the same fit rect as the image; it transforms together via parent.
        androidx.compose.foundation.Canvas(
            modifier = Modifier
                .fillMaxSize()
                .graphicsLayer {
                    scaleX = scale
                    scaleY = scale
                    translationX = offset.x
                    translationY = offset.y
                    transformOrigin = TransformOrigin.Center
                },
        ) {
            if (containerSize == IntSize.Zero) return@Canvas
            val rect = fitRect()
            val sx = rect[2] / page.width.toFloat()
            val sy = rect[3] / page.height.toFloat()
            val stroke = 1.5.dp.toPx()
            page.nodes.forEach { node ->
                val selected = node.id == selectedNodeId
                if (!selected && !node.needsReview) return@forEach
                val topLeft = Offset(rect[0] + node.x.toFloat() * sx, rect[1] + node.y.toFloat() * sy)
                val size = Size(node.w.toFloat() * sx, node.h.toFloat() * sy)
                if (selected) {
                    drawRect(
                        color = palette.accent,
                        topLeft = topLeft,
                        size = size,
                        style = Stroke(stroke * 2),
                    )
                } else {
                    drawRect(
                        color = palette.warning,
                        topLeft = topLeft,
                        size = size,
                        style = Stroke(stroke),
                    )
                }
            }
        }
    }
}
