package com.ocrpro.app.ui.screens

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.CameraAlt
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material.icons.outlined.FolderOpen
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material.icons.outlined.MoreHoriz
import androidx.compose.material.icons.outlined.PictureAsPdf
import androidx.compose.material.icons.outlined.Search
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.FileProvider
import com.ocrpro.app.data.DocumentEntity
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.ui.PageThumb
import com.ocrpro.app.ui.loadThumbBitmap
import com.ocrpro.app.ui.theme.BrandSerif
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6FontSizes
import com.ocrpro.app.ui.theme.Stage6IconButton
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag
import androidx.compose.ui.text.font.FontWeight
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.File
import java.text.SimpleDateFormat
import java.util.Calendar
import java.util.Date
import java.util.Locale

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HomeScreen(
    store: DocumentStore,
    onOpenDocument: (String, Int) -> Unit,
    onOpenAllDocuments: () -> Unit,
    onOpenSearch: () -> Unit,
    onOpenSettings: () -> Unit,
    onImagesPicked: (List<String>) -> Unit,
    onPdfPicked: (Uri) -> Unit,
    onStartTask: (String, Int) -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val scope = rememberCoroutineScope()
    val repository = remember { LibraryRepository(context) }
    val documents by repository.observeDocuments().collectAsState(initial = emptyList())
    var message by remember { mutableStateOf<String?>(null) }
    var showSourceSheet by remember { mutableStateOf(false) }
    var renameTarget by remember { mutableStateOf<DocumentEntity?>(null) }
    var deleteTarget by remember { mutableStateOf<DocumentEntity?>(null) }

    // --- Image picker (system photo picker, multi-select) ---
    val pickImages = rememberLauncherForActivityResult(
        ActivityResultContracts.PickMultipleVisualMedia()
    ) { uris: List<Uri> ->
        if (uris.isNotEmpty()) {
            scope.launch {
                message = "正在导入 ${uris.size} 张图片…"
                val imported = mutableListOf<String>()
                var failures = 0
                var lastError = ""
                withContext(Dispatchers.IO) {
                    for ((index, uri) in uris.withIndex()) {
                        runCatching {
                            store.importImage(uri, "image_${index + 1}.png")
                        }.onSuccess { imported.add(it.absolutePath) }
                            .onFailure { failures++; lastError = it.message ?: "读取失败" }
                    }
                }
                message = null
                if (imported.isNotEmpty()) {
                    if (failures > 0) {
                        message = "已导入 ${imported.size} 张，$failures 张读取失败（$lastError），失败文件未加入列表"
                    }
                    onImagesPicked(imported)
                } else {
                    message = "图片导入失败：$lastError"
                }
            }
        }
    }

    // --- PDF picker (single) ---
    val pickPdf = rememberLauncherForActivityResult(
        ActivityResultContracts.GetContent()
    ) { uri: Uri? ->
        if (uri != null) onPdfPicked(uri)
    }

    // --- Camera capture via FileProvider temp file ---
    var pendingCapture by remember { mutableStateOf<File?>(null) }
    val takePicture = rememberLauncherForActivityResult(
        ActivityResultContracts.TakePicture()
    ) { success ->
        val shot = pendingCapture
        pendingCapture = null
        if (success && shot != null && shot.isFile && shot.length() > 0) {
            scope.launch {
                val saved = withContext(Dispatchers.IO) {
                    runCatching {
                        val imagesDir = File(context.filesDir, "images").apply { mkdirs() }
                        val target = File(imagesDir, "capture_${System.currentTimeMillis()}.jpg")
                        shot.copyTo(target, overwrite = true)
                        shot.delete()
                        target.absolutePath
                    }.getOrElse {
                        message = "相机照片保存失败：${it.message}"
                        null
                    }
                }
                if (saved != null) onImagesPicked(listOf(saved))
            }
        } else if (shot != null) {
            shot.delete()
        }
    }

    fun launchCamera() {
        runCatching {
            val dir = File(context.cacheDir, "capture").apply { mkdirs() }
            val file = File(dir, "capture_${System.currentTimeMillis()}.jpg")
            pendingCapture = file
            val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
            takePicture.launch(uri)
        }.onFailure {
            message = "无法启动相机：${it.message ?: "没有可用的相机应用"}"
        }
    }

    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = androidx.compose.foundation.layout.PaddingValues(
            start = Stage6Space.pageHorizontal,
            end = Stage6Space.pageHorizontal,
            bottom = Stage6Space.x8,
        ),
    ) {
        // ---- Brand bar ----
        item {
            Row(
                modifier = Modifier.fillMaxWidth().height(56.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "OCR Pro",
                    style = MaterialTheme.typography.headlineMedium.copy(
                        fontFamily = BrandSerif,
                        fontWeight = FontWeight.SemiBold,
                        fontSize = Stage6FontSizes.brand.sp,
                    ),
                    color = palette.textPrimary,
                    modifier = Modifier.weight(1f),
                )
                Stage6IconButton(
                    icon = Icons.Outlined.Search,
                    contentDescription = "搜索文档文字",
                    onClick = onOpenSearch,
                )
                Stage6IconButton(
                    icon = Icons.Outlined.MoreHoriz,
                    contentDescription = "更多",
                    onClick = onOpenSettings,
                )
            }
        }
        // ---- Page title ----
        item {
            Text(
                text = "文档",
                style = MaterialTheme.typography.headlineLarge,
                color = palette.textPrimary,
                modifier = Modifier.padding(top = Stage6Space.x4),
            )
        }
        // ---- Primary action card ----
        item {
            Surface(
                onClick = { showSourceSheet = true },
                shape = Stage6Corners.panel(),
                color = palette.surface1,
                border = androidx.compose.foundation.BorderStroke(1.dp, palette.accentBg),
                modifier = Modifier
                    .fillMaxWidth()
                    .height(160.dp)
                    .padding(top = Stage6Space.x4),
            ) {
                Column(
                    modifier = Modifier.fillMaxSize().padding(Stage6Space.x4),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    Text(
                        text = "开始识别文档",
                        style = MaterialTheme.typography.titleMedium,
                        color = palette.textPrimary,
                    )
                    Spacer(Modifier.height(Stage6Space.x1))
                    Text(
                        text = "图片 · PDF · 相机",
                        style = MaterialTheme.typography.bodySmall,
                        color = palette.textSecondary,
                    )
                    Spacer(Modifier.height(Stage6Space.x3))
                    Stage6PrimaryButton(
                        text = "开始",
                        onClick = { showSourceSheet = true },
                    )
                }
            }
        }
        // ---- Quick action grid (2 columns) ----
        item {
            Column(Modifier.padding(top = Stage6Space.x4)) {
                Row(horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3)) {
                    QuickActionCard(
                        icon = Icons.Outlined.CameraAlt,
                        title = "拍照识别",
                        subtitle = "拍摄纸张直接识别",
                        modifier = Modifier.weight(1f),
                        onClick = { launchCamera() },
                    )
                    QuickActionCard(
                        icon = Icons.Outlined.Image,
                        title = "图片导入",
                        subtitle = "选择相册中的图片",
                        modifier = Modifier.weight(1f),
                        onClick = { pickImages.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
                    )
                }
                Spacer(Modifier.height(Stage6Space.x3))
                Row(horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3)) {
                    QuickActionCard(
                        icon = Icons.Outlined.PictureAsPdf,
                        title = "PDF 识别",
                        subtitle = "扫描版或文字版 PDF",
                        modifier = Modifier.weight(1f),
                        onClick = { pickPdf.launch("application/pdf") },
                    )
                    QuickActionCard(
                        icon = Icons.Outlined.FolderOpen,
                        title = "所有文档",
                        subtitle = "查看全部识别结果",
                        modifier = Modifier.weight(1f),
                        onClick = onOpenAllDocuments,
                    )
                }
            }
        }
        // ---- Error / info message ----
        message?.let { text ->
            item {
                Stage6Card(Modifier.fillMaxWidth().padding(top = Stage6Space.x3), contentPadding = 12) {
                    Text(text, style = MaterialTheme.typography.bodySmall, color = palette.error)
                }
            }
        }
        // ---- Recent documents ----
        item {
            Row(
                Modifier.fillMaxWidth().padding(top = Stage6Space.x6, bottom = Stage6Space.x2),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "最近项目",
                    style = MaterialTheme.typography.titleLarge,
                    color = palette.textPrimary,
                    modifier = Modifier.weight(1f),
                )
                if (documents.isNotEmpty()) {
                    TextButton(onClick = onOpenAllDocuments) {
                        Text("全部", color = palette.accent, style = MaterialTheme.typography.labelLarge)
                    }
                }
            }
        }
        if (documents.isEmpty()) {
            item {
                Text(
                    text = "暂无项目",
                    style = MaterialTheme.typography.bodyMedium,
                    color = palette.textMuted,
                    modifier = Modifier.padding(vertical = Stage6Space.x5),
                )
            }
        } else {
            items(documents.take(5).size, key = { documents[it].path }) { index ->
                val doc = documents[index]
                RecentDocumentRow(
                    doc = doc,
                    onClick = { onOpenDocument(doc.path, 0) },
                    onRename = { renameTarget = doc },
                    onDelete = { deleteTarget = doc },
                )
            }
        }
    }

    // ---- Import source bottom sheet ----
    if (showSourceSheet) {
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        ModalBottomSheet(
            onDismissRequest = { showSourceSheet = false },
            sheetState = sheetState,
            shape = Stage6Corners.sheet(),
            containerColor = palette.overlay,
        ) {
            Column(Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(bottom = Stage6Space.x6)) {
                Text("开始识别", style = MaterialTheme.typography.titleLarge, color = palette.textPrimary)
                Spacer(Modifier.height(Stage6Space.x3))
                SourceOptionRow(
                    icon = Icons.Outlined.CameraAlt,
                    title = "拍照",
                    subtitle = "用相机拍摄纸张",
                    onClick = {
                        showSourceSheet = false
                        launchCamera()
                    },
                )
                SourceOptionRow(
                    icon = Icons.Outlined.Image,
                    title = "图片",
                    subtitle = "从相册选择一张或多张",
                    onClick = {
                        showSourceSheet = false
                        pickImages.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly))
                    },
                )
                SourceOptionRow(
                    icon = Icons.Outlined.PictureAsPdf,
                    title = "PDF",
                    subtitle = "文字版秒开 / 扫描版逐页识别",
                    onClick = {
                        showSourceSheet = false
                        pickPdf.launch("application/pdf")
                    },
                )
            }
        }
    }

    // ---- Rename dialog ----
    renameTarget?.let { doc ->
        var draft by remember(doc.path) { mutableStateOf(doc.title) }
        AlertDialog(
            onDismissRequest = { renameTarget = null },
            containerColor = palette.overlay,
            shape = Stage6Corners.dialog(),
            title = { Text("重命名文档", color = palette.textPrimary) },
            text = {
                com.ocrpro.app.ui.theme.Stage6TextField(
                    value = draft,
                    onValueChange = { draft = it },
                    placeholder = "文档名称",
                    modifier = Modifier.fillMaxWidth(),
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val newTitle = draft.trim()
                    if (newTitle.isNotEmpty()) {
                        scope.launch {
                            val ok = withContext(Dispatchers.IO) {
                                runCatching {
                                    val file = File(doc.path)
                                    val json = store.read(file)
                                    val root = JSONObject(json)
                                    val metadata = root.optJSONObject("metadata") ?: JSONObject().also {
                                        root.put("metadata", it)
                                    }
                                    metadata.put("title", newTitle)
                                    root.put("metadata", metadata)
                                    val updated = root.toString(2)
                                    store.write(file, updated)
                                    repository.indexDocument(file, updated)
                                    true
                                }.getOrDefault(false)
                            }
                            message = if (ok) "已重命名" else "重命名失败"
                        }
                    }
                    renameTarget = null
                }) { Text("保存", color = palette.accent) }
            },
            dismissButton = {
                TextButton(onClick = { renameTarget = null }) { Text("取消", color = palette.textSecondary) }
            },
        )
    }

    // ---- Delete confirmation (always asked) ----
    deleteTarget?.let { doc ->
        AlertDialog(
            onDismissRequest = { deleteTarget = null },
            containerColor = palette.overlay,
            shape = Stage6Corners.dialog(),
            title = { Text("删除文档", color = palette.textPrimary) },
            text = {
                Text(
                    "将删除「${doc.title}」及其已保存的识别结果（原图保留在本机）。此操作不可恢复。",
                    color = palette.textSecondary,
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    scope.launch {
                        withContext(Dispatchers.IO) {
                            store.deleteDocument(File(doc.path))
                            repository.remove(doc.path)
                        }
                        message = "已删除「${doc.title}」"
                    }
                    deleteTarget = null
                }) { Text("删除", color = palette.error) }
            },
            dismissButton = {
                TextButton(onClick = { deleteTarget = null }) { Text("取消", color = palette.textSecondary) }
            },
        )
    }
}

@Composable
private fun QuickActionCard(
    icon: ImageVector,
    title: String,
    subtitle: String,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    Stage6Card(modifier.height(108.dp), onClick = onClick, contentPadding = 14) {
        Column(Modifier.fillMaxSize()) {
            Icon(icon, contentDescription = null, tint = palette.accent, modifier = Modifier.size(24.dp))
            Spacer(Modifier.weight(1f))
            Text(title, style = MaterialTheme.typography.titleMedium, color = palette.textPrimary, maxLines = 1)
            Text(subtitle, style = MaterialTheme.typography.bodySmall, color = palette.textMuted, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
private fun SourceOptionRow(
    icon: ImageVector,
    title: String,
    subtitle: String,
    onClick: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(vertical = Stage6Space.x3),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            modifier = Modifier
                .size(48.dp)
                .background(palette.surface2, Stage6Corners.field()),
            contentAlignment = Alignment.Center,
        ) {
            Icon(icon, contentDescription = null, tint = palette.accent, modifier = Modifier.size(22.dp))
        }
        Spacer(Modifier.width(Stage6Space.x3))
        Column {
            Text(title, style = MaterialTheme.typography.titleMedium, color = palette.textPrimary)
            Text(subtitle, style = MaterialTheme.typography.bodySmall, color = palette.textSecondary)
        }
    }
}

@Composable
private fun RecentDocumentRow(
    doc: DocumentEntity,
    onClick: () -> Unit,
    onRename: () -> Unit,
    onDelete: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    var menuOpen by remember { mutableStateOf(false) }
    val thumbPath = remember(doc.path, doc.updatedAt) { firstPageImage(doc.path) }
    Column {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clickable(onClick = onClick)
                .padding(vertical = Stage6Space.x3),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(width = 44.dp, height = 58.dp)
                    .background(palette.surface2, Stage6Corners.paper()),
            ) {
                if (thumbPath != null) {
                    PageThumb(
                        path = thumbPath,
                        modifier = Modifier.fillMaxSize(),
                        reqW = 120,
                        reqH = 160,
                    )
                }
            }
            Spacer(Modifier.width(Stage6Space.x3))
            Column(Modifier.weight(1f)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = doc.title,
                        style = MaterialTheme.typography.titleMedium,
                        color = palette.textPrimary,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f, fill = false),
                    )
                    if (doc.reviewCount > 0) {
                        Spacer(Modifier.width(Stage6Space.x2))
                        Stage6Tag(
                            text = "待复核 ${doc.reviewCount}",
                            tint = palette.warning,
                            background = palette.surface2,
                        )
                    }
                }
                Spacer(Modifier.height(2.dp))
                Text(
                    text = "${doc.pageCount} 页 · ${relativeTime(doc.updatedAt)}",
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textMuted,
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
                        text = { Text("重命名", color = palette.textPrimary) },
                        onClick = { menuOpen = false; onRename() },
                    )
                    DropdownMenuItem(
                        text = { Text("删除", color = palette.error) },
                        onClick = { menuOpen = false; onDelete() },
                    )
                }
            }
        }
        com.ocrpro.app.ui.theme.Stage6Divider()
    }
}

/** Reads the first page's original image path from the saved ODM (for list thumbnails). */
private fun firstPageImage(docPath: String): String? {
    return runCatching {
        val file = File(docPath)
        if (!file.isFile) return null
        val root = JSONObject(file.readText(Charsets.UTF_8))
        val pages = root.optJSONArray("pages") ?: return null
        if (pages.length() == 0) return null
        pages.getJSONObject(0).optString("original_image").ifBlank { null }
    }.getOrNull()
}

private fun relativeTime(millis: Long): String {
    val now = Calendar.getInstance()
    val then = Calendar.getInstance().apply { timeInMillis = millis }
    val dayNow = now.get(Calendar.YEAR) * 1000 + now.get(Calendar.DAY_OF_YEAR)
    val dayThen = then.get(Calendar.YEAR) * 1000 + then.get(Calendar.DAY_OF_YEAR)
    return when {
        dayNow == dayThen -> "今天"
        dayNow - dayThen == 1 -> "昨天"
        now.get(Calendar.YEAR) == then.get(Calendar.YEAR) ->
            SimpleDateFormat("M月d日", Locale.CHINA).format(Date(millis))
        else -> SimpleDateFormat("yyyy年M月d日", Locale.CHINA).format(Date(millis))
    }
}
