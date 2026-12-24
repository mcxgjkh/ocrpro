package com.ocrpro.app.ui.screens

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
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
import androidx.compose.material.icons.outlined.Add
import androidx.compose.material.icons.outlined.CameraAlt
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material.icons.outlined.FolderOpen
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material.icons.outlined.Lock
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
import androidx.compose.ui.graphics.Brush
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
                Box(
                    modifier = Modifier.size(28.dp).background(palette.accent, Stage6Corners.field()),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        text = "O",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontFamily = BrandSerif,
                            fontWeight = FontWeight.Bold,
                        ),
                        color = palette.onAccent,
                    )
                }
                Spacer(Modifier.width(Stage6Space.x2))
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
        // ---- Page head (Fieldnote) ----
        item {
            Row(
                modifier = Modifier.fillMaxWidth().padding(top = Stage6Space.x2, bottom = Stage6Space.x1),
                verticalAlignment = Alignment.Bottom,
            ) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = "你的纸质工作区",
                        style = MaterialTheme.typography.labelSmall.copy(letterSpacing = 1.1.sp),
                        color = palette.textMuted,
                    )
                    Spacer(Modifier.height(Stage6Space.x1))
                    Text(
                        text = "让纸上内容\n重新变得可编辑。",
                        style = MaterialTheme.typography.headlineLarge,
                        color = palette.textPrimary,
                    )
                }
                Stage6Tag("本地优先", tint = palette.accent, background = palette.accentBg)
            }
        }
        // ---- Hero: one dominant import action ----
        item {
            Surface(
                shape = Stage6Corners.panel(),
                color = palette.surface1,
                border = BorderStroke(1.dp, palette.accent.copy(alpha = 0.19f)),
                modifier = Modifier.fillMaxWidth().padding(top = Stage6Space.x3),
            ) {
                Box(
                    modifier = Modifier.background(
                        Brush.linearGradient(listOf(palette.accentBg, palette.surface1))
                    )
                ) {
                    Column(Modifier.fillMaxWidth().padding(horizontal = 18.dp, vertical = 20.dp)) {
                        Text(
                            text = "从一页笔记开始",
                            style = MaterialTheme.typography.labelSmall.copy(letterSpacing = 1.1.sp),
                            color = palette.accent,
                        )
                        Spacer(Modifier.height(Stage6Space.x1))
                        Text(
                            text = "从一页笔记开始。",
                            style = MaterialTheme.typography.titleLarge,
                            color = palette.textPrimary,
                        )
                        Spacer(Modifier.height(Stage6Space.x2))
                        Text(
                            text = "导入图片或 PDF，识别后逐段校对，并导出为可继续编辑的文档。",
                            style = MaterialTheme.typography.bodySmall,
                            color = palette.textSecondary,
                        )
                        Spacer(Modifier.height(Stage6Space.x4))
                        Stage6PrimaryButton(
                            text = "导入文档",
                            onClick = { showSourceSheet = true },
                            leadingIcon = Icons.Outlined.Add,
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                }
            }
        }
        // ---- Small quick actions (secondary to the single CTA) ----
        item {
            Row(
                modifier = Modifier.fillMaxWidth().padding(top = Stage6Space.x3),
                horizontalArrangement = Arrangement.spacedBy(Stage6Space.x3),
            ) {
                QuickActionCard(
                    icon = Icons.Outlined.CameraAlt,
                    title = "拍照扫描",
                    subtitle = "使用相机采集纸张",
                    modifier = Modifier.weight(1f),
                    onClick = { launchCamera() },
                )
                QuickActionCard(
                    icon = Icons.Outlined.Image,
                    title = "图片导入",
                    subtitle = "支持多张图片",
                    modifier = Modifier.weight(1f),
                    onClick = { pickImages.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
                )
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
                Modifier.fillMaxWidth().padding(top = Stage6Space.x6, bottom = Stage6Space.x1),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "最近文档",
                    style = MaterialTheme.typography.titleLarge,
                    color = palette.textPrimary,
                    modifier = Modifier.weight(1f),
                )
                if (documents.isNotEmpty()) {
                    TextButton(onClick = onOpenAllDocuments) {
                        Text("查看全部", color = palette.accent, style = MaterialTheme.typography.labelMedium)
                    }
                }
            }
        }
        if (documents.isEmpty()) {
            item {
                Stage6Card(Modifier.fillMaxWidth().padding(top = Stage6Space.x2), contentPadding = 18) {
                    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
                        Box(
                            modifier = Modifier.size(52.dp).background(palette.surface2, Stage6Corners.field()),
                            contentAlignment = Alignment.Center,
                        ) {
                            Icon(Icons.Outlined.Description, contentDescription = null, tint = palette.accent)
                        }
                        Spacer(Modifier.height(Stage6Space.x3))
                        Text("这里还没有文档", style = MaterialTheme.typography.titleMedium, color = palette.textPrimary)
                        Spacer(Modifier.height(Stage6Space.x1))
                        Text(
                            "导入图片或 PDF 后，识别结果会保存在本机文档库。",
                            style = MaterialTheme.typography.bodySmall,
                            color = palette.textSecondary,
                        )
                        Spacer(Modifier.height(Stage6Space.x3))
                        Stage6PrimaryButton(
                            text = "导入第一份文档",
                            onClick = { showSourceSheet = true },
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                }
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
        // ---- Privacy status ----
        item {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(top = Stage6Space.x4)
                    .background(palette.surface2, Stage6Corners.field())
                    .padding(12.dp),
                verticalAlignment = Alignment.Top,
            ) {
                Icon(
                    Icons.Outlined.Lock,
                    contentDescription = null,
                    tint = palette.accent,
                    modifier = Modifier.size(16.dp),
                )
                Spacer(Modifier.width(Stage6Space.x2))
                Text(
                    "识别与编辑默认在本机完成。原图和正文不会自动上传。",
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textSecondary,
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
                Text("导入来源", style = MaterialTheme.typography.titleLarge, color = palette.textPrimary)
                Text(
                    "选择要识别的内容来源",
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textSecondary,
                    modifier = Modifier.padding(top = 2.dp, bottom = Stage6Space.x2),
                )
                SourceOptionRow(
                    icon = Icons.Outlined.CameraAlt,
                    title = "拍照扫描",
                    subtitle = "打开相机拍摄纸张",
                    onClick = {
                        showSourceSheet = false
                        launchCamera()
                    },
                )
                SourceOptionRow(
                    icon = Icons.Outlined.Image,
                    title = "图片导入",
                    subtitle = "选择一张或多张图片",
                    onClick = {
                        showSourceSheet = false
                        pickImages.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly))
                    },
                )
                SourceOptionRow(
                    icon = Icons.Outlined.PictureAsPdf,
                    title = "PDF 文档",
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
    Stage6Card(modifier.height(94.dp), onClick = onClick, contentPadding = 12) {
        Column(Modifier.fillMaxSize()) {
            Box(
                modifier = Modifier.size(30.dp).background(palette.accentBg, Stage6Corners.field()),
                contentAlignment = Alignment.Center,
            ) {
                Icon(icon, contentDescription = null, tint = palette.accent, modifier = Modifier.size(18.dp))
            }
            Spacer(Modifier.weight(1f))
            Text(title, style = MaterialTheme.typography.titleMedium, color = palette.textPrimary, maxLines = 1)
            Text(subtitle, style = MaterialTheme.typography.bodySmall, color = palette.textSecondary, maxLines = 1, overflow = TextOverflow.Ellipsis)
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
                    .size(width = 38.dp, height = 44.dp)
                    .background(palette.warmBg, Stage6Corners.field()),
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
