package com.ocrpro.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Close
import androidx.compose.material.icons.outlined.MoreHoriz
import androidx.compose.material.icons.outlined.Search
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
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
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentEntity
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.data.NodeEntity
import com.ocrpro.app.ui.PageThumb
import com.ocrpro.app.ui.loadThumbBitmap
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Corners
import com.ocrpro.app.ui.theme.Stage6IconButton
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6Tag
import com.ocrpro.app.ui.theme.Stage6TopBar
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** All documents list (plan §4.1 所有文档). */
@Composable
fun AllDocumentsScreen(
    onBack: () -> Unit,
    onOpenDocument: (String, Int) -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val scope = rememberCoroutineScope()
    val store = remember { DocumentStore(context) }
    val repository = remember { LibraryRepository(context) }
    val documents by repository.observeDocuments().collectAsState(initial = emptyList())
    var renameTarget by remember { mutableStateOf<DocumentEntity?>(null) }
    var deleteTarget by remember { mutableStateOf<DocumentEntity?>(null) }
    var message by remember { mutableStateOf<String?>(null) }

    Column(Modifier.fillMaxSize()) {
        Stage6TopBar(title = "所有文档", onBack = onBack)
        if (documents.isEmpty()) {
            Column(Modifier.padding(horizontal = Stage6Space.pageHorizontal)) {
                Text(
                    "暂无项目",
                    style = MaterialTheme.typography.bodyMedium,
                    color = palette.textMuted,
                    modifier = Modifier.padding(top = Stage6Space.x6),
                )
            }
        } else {
            LazyColumn(Modifier.fillMaxSize().padding(horizontal = Stage6Space.pageHorizontal)) {
                items(documents, key = { it.path }) { doc ->
                    DocumentFullRow(
                        doc = doc,
                        onClick = { onOpenDocument(doc.path, 0) },
                        onRename = { renameTarget = doc },
                        onDelete = { deleteTarget = doc },
                    )
                }
            }
        }
        message?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodySmall,
                color = palette.textSecondary,
                modifier = Modifier.padding(horizontal = Stage6Space.pageHorizontal, vertical = Stage6Space.x2),
            )
        }
    }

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
                                    val root = JSONObject(store.read(file))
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
                            message = if (ok) "已重命名为「$newTitle」" else "重命名失败"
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
private fun DocumentFullRow(
    doc: DocumentEntity,
    onClick: () -> Unit,
    onRename: () -> Unit,
    onDelete: () -> Unit,
) {
    val palette = LocalStage6Palette.current
    var menuOpen by remember { mutableStateOf(false) }
    val thumbPath = remember(doc.path, doc.updatedAt) { readFirstPageImage(doc.path) }
    Column {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clickable(onClick = onClick)
                .padding(vertical = Stage6Space.x3),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                Modifier
                    .size(width = 48.dp, height = 64.dp)
                    .background(palette.surface2, Stage6Corners.paper())
            ) {
                if (thumbPath != null) {
                    PageThumb(thumbPath, Modifier.fillMaxSize(), reqW = 120, reqH = 160)
                }
            }
            Spacer(Modifier.width(Stage6Space.x3))
            Column(Modifier.weight(1f)) {
                Text(
                    doc.title,
                    style = MaterialTheme.typography.titleMedium,
                    color = palette.textPrimary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Spacer(Modifier.height(2.dp))
                Text(
                    "${doc.pageCount} 页 · ${doc.nodeCount} 个文本区域 · " +
                        SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.CHINA).format(Date(doc.updatedAt)),
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.textMuted,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (doc.reviewCount > 0) {
                    Spacer(Modifier.height(4.dp))
                    Stage6Tag("待复核 ${doc.reviewCount}", tint = palette.warning)
                }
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

/** Search page: full-text over recognized nodes stored in Room (plan §4.1 搜索). */
@Composable
fun SearchScreen(
    onBack: () -> Unit,
    onOpenHit: (String, Int) -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val repository = remember { LibraryRepository(context) }
    val scope = rememberCoroutineScope()
    val focusRequester = remember { FocusRequester() }
    var query by remember { mutableStateOf("") }
    var results by remember { mutableStateOf<List<NodeEntity>>(emptyList()) }
    var searched by remember { mutableStateOf(false) }
    var searching by remember { mutableStateOf(false) }

    LaunchedEffect(Unit) {
        runCatching { focusRequester.requestFocus() }
    }
    LaunchedEffect(query) {
        val q = query.trim()
        if (q.isEmpty()) {
            results = emptyList()
            searched = false
            return@LaunchedEffect
        }
        searching = true
        results = withContext(Dispatchers.IO) { repository.search(q) }
        searching = false
        searched = true
    }

    Column(Modifier.fillMaxSize()) {
        Stage6TopBar(title = "搜索", onBack = onBack)
        Row(
            Modifier.fillMaxWidth().padding(horizontal = Stage6Space.pageHorizontal),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Row(
                Modifier
                    .weight(1f)
                    .height(48.dp)
                    .background(palette.surface2, Stage6Corners.field())
                    .padding(horizontal = Stage6Space.x3),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Icon(Icons.Outlined.Search, contentDescription = null, tint = palette.textMuted, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(Stage6Space.x2))
                Box(Modifier.weight(1f)) {
                    if (query.isEmpty()) {
                        Text("搜索文档文字", style = MaterialTheme.typography.bodyLarge, color = palette.textMuted)
                    }
                    BasicTextField(
                        value = query,
                        onValueChange = { query = it },
                        singleLine = true,
                        textStyle = MaterialTheme.typography.bodyLarge.copy(color = palette.textPrimary),
                        cursorBrush = SolidColor(palette.accent),
                        modifier = Modifier.fillMaxWidth().focusRequester(focusRequester),
                    )
                }
                if (query.isNotEmpty()) {
                    Stage6IconButton(
                        icon = Icons.Outlined.Close,
                        contentDescription = "清空搜索",
                        onClick = { query = "" },
                    )
                }
            }
        }
        if (searching) {
            LinearProgressIndicator(Modifier.fillMaxWidth().padding(top = Stage6Space.x2), color = palette.accent, trackColor = palette.surface2)
        }
        when {
            query.isBlank() -> Text(
                "输入关键词搜索已识别文档中的文字。",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
                modifier = Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(top = Stage6Space.x4),
            )
            searched && results.isEmpty() && !searching -> Text(
                "未找到匹配内容",
                style = MaterialTheme.typography.bodyMedium,
                color = palette.textMuted,
                modifier = Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(top = Stage6Space.x4),
            )
            else -> LazyColumn(Modifier.fillMaxSize().padding(horizontal = Stage6Space.pageHorizontal)) {
                items(results, key = { "${it.docPath}:${it.id}" }) { hit ->
                    val docTitle = remember(hit.docPath) { readDocTitle(hit.docPath) }
                    Column {
                        Row(
                            Modifier.fillMaxWidth().clickable { onOpenHit(hit.docPath, hit.pageIndex) }
                                .padding(vertical = Stage6Space.x3),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(Modifier.weight(1f)) {
                                if (docTitle != null) {
                                    Text(
                                        docTitle,
                                        style = MaterialTheme.typography.bodySmall,
                                        color = palette.textMuted,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis,
                                    )
                                }
                                Text(
                                    "第 ${hit.pageIndex + 1} 页 · ${hit.text.take(60).replace("\n", " ")}",
                                    style = MaterialTheme.typography.bodyLarge,
                                    color = palette.textPrimary,
                                    maxLines = 2,
                                    overflow = TextOverflow.Ellipsis,
                                )
                            }
                            if (hit.needsReview) {
                                Spacer(Modifier.width(Stage6Space.x2))
                                Stage6Tag("待复核", tint = palette.warning)
                            }
                        }
                        com.ocrpro.app.ui.theme.Stage6Divider()
                    }
                }
            }
        }
    }
}

private fun readFirstPageImage(docPath: String): String? = runCatching {
    val file = File(docPath)
    if (!file.isFile) return null
    val root = JSONObject(file.readText(Charsets.UTF_8))
    val pages = root.optJSONArray("pages") ?: return null
    if (pages.length() == 0) return null
    pages.getJSONObject(0).optString("original_image").ifBlank { null }
}.getOrNull()

private fun readDocTitle(docPath: String): String? = runCatching {
    val file = File(docPath)
    if (!file.isFile) return null
    val root = JSONObject(file.readText(Charsets.UTF_8))
    root.optJSONObject("metadata")?.optString("title")?.ifBlank { null }
}.getOrNull()
