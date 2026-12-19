package com.ocrpro.app.ui.screens

import android.graphics.BitmapFactory
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.data.OcrNode
import com.ocrpro.app.data.OcrPage
import com.ocrpro.app.data.OdmParser
import com.ocrpro.app.native.NativeBridge
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import java.io.File

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun EditorScreen(
    store: DocumentStore,
    file: File,
    onBack: () -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val repository = remember { LibraryRepository(context) }
    var json by remember { mutableStateOf(store.read(file)) }
    val handle = remember { NativeBridge.documentFromJson(json) }
    var parsed by remember { mutableStateOf(runCatching { OdmParser.parse(json) }.getOrNull()) }
    var status by remember { mutableStateOf("") }
    var selectedPage by remember { mutableStateOf(0) }
    var selectedNodeId by remember { mutableStateOf<String?>(null) }
    var dirty by remember { mutableStateOf(false) }

    fun save() {
        val docJson = if (handle != 0L) NativeBridge.documentToJson(handle, 2) else json
        store.write(file, docJson)
        scope.launch(Dispatchers.IO) { repository.indexDocument(file, docJson) }
        dirty = false
        status = "已保存（已更新 Room 索引）"
    }

    // Autosave every 30 s while there are unsaved edits (plan 10.1).
    LaunchedEffect(dirty) {
        if (!dirty) return@LaunchedEffect
        kotlinx.coroutines.delay(30_000)
        if (dirty) save()
    }

    DisposableEffect(handle) {
        onDispose { if (handle != 0L) NativeBridge.destroy(handle) }
    }

    fun refresh() {
        if (handle != 0L) {
            json = NativeBridge.documentToJson(handle, 2)
            parsed = runCatching { OdmParser.parse(json) }.getOrNull()
        }
    }

    val pages = parsed?.pages ?: emptyList()
    val page = pages.getOrNull(selectedPage.coerceIn(0, (pages.size - 1).coerceAtLeast(0)))

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text(parsed?.title?.ifBlank { file.name } ?: file.name) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Outlined.ArrowBack, contentDescription = "返回")
                    }
                },
                actions = {
                    TextButton(onClick = {
                        if (handle != 0L && NativeBridge.undo(handle)) {
                            refresh(); dirty = true; status = "已撤销"
                        }
                    }) { Text("撤销") }
                    TextButton(onClick = {
                        if (handle != 0L && NativeBridge.redo(handle)) {
                            refresh(); dirty = true; status = "已重做"
                        }
                    }) { Text("重做") }
                    TextButton(onClick = { save() }) { Text(if (dirty) "保存*" else "保存") }
                },
            )
        },
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding).fillMaxSize().padding(horizontal = 12.dp),
        ) {
            item {
                Text(
                    "黄色背景/黄框 = 低置信度，请核对；导出时默认不会带出黄色。",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(vertical = 8.dp),
                )
                Row {
                    Button(onClick = {
                        val count = if (handle != 0L) NativeBridge.confirmAllReview(handle) else 0
                        refresh()
                        if (count > 0) dirty = true
                        status = "已批量确认 $count 处低置信度文字"
                    }) { Text("全部确认") }
                    Spacer(Modifier.padding(4.dp))
                    Button(onClick = {
                        val out = File(context.cacheDir, file.nameWithoutExtension + ".docx")
                        val ok = handle != 0L && NativeBridge.exportDocx(handle, out.absolutePath, false, false)
                        status = if (ok) "已导出 DOCX：${out.absolutePath}" else "导出失败：${NativeBridge.lastError()}"
                    }) { Text("导出 DOCX") }
                    Spacer(Modifier.padding(4.dp))
                    Button(onClick = {
                        val out = File(context.cacheDir, file.nameWithoutExtension + ".pdf")
                        val ok = handle != 0L && NativeBridge.exportPdf(handle, out.absolutePath, false, emptyArray())
                        status = if (ok) "已导出 PDF：${out.absolutePath}" else "导出失败：${NativeBridge.lastError()}"
                    }) { Text("导出 PDF") }
                }
                if (status.isNotEmpty()) {
                    Text(status, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(vertical = 6.dp))
                }
                if (pages.size > 1) {
                    Row(Modifier.padding(vertical = 4.dp)) {
                        pages.forEachIndexed { index, _ ->
                            TextButton(onClick = {
                                selectedPage = index
                                selectedNodeId = null
                            }) {
                                Text(if (index == selectedPage) "第 ${index + 1} 页 ●" else "第 ${index + 1} 页")
                            }
                        }
                    }
                }
            }
            page?.let { current ->
                item {
                    PagePreview(page = current, selectedNodeId = selectedNodeId)
                    Spacer(Modifier.height(8.dp))
                }
            }
            items(page?.nodes ?: emptyList(), key = { it.id }) { node ->
                NodeEditor(
                    node = node,
                    selected = node.id == selectedNodeId,
                    onLocate = {
                        selectedPage = node.pageIndex
                        selectedNodeId = node.id
                    },
                    onTextChange = { newText ->
                        if (handle != 0L) {
                            NativeBridge.applyEdit(handle, node.pageIndex, node.id, newText)
                            dirty = true
                            refresh()
                        }
                    },
                    onConfirm = {
                        dirty = true
                        if (handle != 0L) {
                            NativeBridge.confirmNode(handle, node.pageIndex, node.id)
                            refresh()
                        }
                    },
                )
            }
        }
    }
}

@Composable
private fun PagePreview(page: OcrPage, selectedNodeId: String?) {
    if (page.width <= 0.0 || page.height <= 0.0) return
    val bitmap = remember(page.originalImage) {
        runCatching { BitmapFactory.decodeFile(page.originalImage) }.getOrNull()
    } ?: return
    val imageBitmap = remember(bitmap) { bitmap.asImageBitmap() }
    Box(
        Modifier.fillMaxWidth()
            .aspectRatio((page.width / page.height).toFloat())
            .background(MaterialTheme.colorScheme.surfaceVariant)
    ) {
        Image(
            bitmap = imageBitmap,
            contentDescription = "原始页面",
            contentScale = ContentScale.Fit,
            modifier = Modifier.fillMaxSize(),
        )
        Canvas(Modifier.fillMaxSize()) {
            val scaleX = size.width / page.width.toFloat()
            val scaleY = size.height / page.height.toFloat()
            val stroke = 2.dp.toPx()
            page.nodes.forEach { node ->
                val topLeft = Offset((node.x * scaleX.toDouble()).toFloat(), (node.y * scaleY.toDouble()).toFloat())
                val boxSize = Size((node.w * scaleX.toDouble()).toFloat(), (node.h * scaleY.toDouble()).toFloat())
                when {
                    node.id == selectedNodeId -> drawRect(
                        color = Color(0xCC1565C0), topLeft = topLeft, size = boxSize, style = Stroke(stroke * 2)
                    )
                    node.needsReview -> drawRect(
                        color = Color(0xFFE65100), topLeft = topLeft, size = boxSize, style = Stroke(stroke)
                    )
                }
            }
        }
    }
}

@Composable
private fun NodeEditor(
    node: OcrNode,
    selected: Boolean,
    onLocate: () -> Unit,
    onTextChange: (String) -> Unit,
    onConfirm: () -> Unit,
) {
    val container = when {
        selected -> Color(0xFFE3F2FD)
        node.needsReview -> Color(0xFFFFF3C4) // 低置信度黄色提醒
        else -> MaterialTheme.colorScheme.surface
    }
    val confidenceText = "%.2f".format(node.confidence)
    val labelText = if (node.originalHighlighter) {
        "置信度 $confidenceText · 原稿荧光笔"
    } else {
        "置信度 $confidenceText"
    }
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        OutlinedTextField(
            value = node.text,
            onValueChange = onTextChange,
            modifier = Modifier.fillMaxWidth().background(container),
            label = { Text(labelText) },
            supportingText = {
                Row {
                    if (node.needsReview) {
                        Text("待复核")
                        TextButton(onClick = onConfirm) { Text("确认") }
                    }
                    TextButton(onClick = onLocate) { Text("原图定位") }
                }
            },
        )
    }
}
