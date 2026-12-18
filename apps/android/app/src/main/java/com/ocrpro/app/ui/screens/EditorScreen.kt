package com.ocrpro.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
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
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.OcrNode
import com.ocrpro.app.data.OdmParser
import com.ocrpro.app.native.NativeBridge
import java.io.File

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun EditorScreen(
    store: DocumentStore,
    file: File,
    onBack: () -> Unit,
) {
    val context = LocalContext.current
    var json by remember { mutableStateOf(store.read(file)) }
    val handle = remember { NativeBridge.documentFromJson(json) }
    var parsed by remember { mutableStateOf(runCatching { OdmParser.parse(json) }.getOrNull()) }
    var status by remember { mutableStateOf("") }

    DisposableEffect(handle) {
        onDispose { if (handle != 0L) NativeBridge.destroy(handle) }
    }

    fun refresh() {
        if (handle != 0L) {
            json = NativeBridge.documentToJson(handle, 2)
            parsed = runCatching { OdmParser.parse(json) }.getOrNull()
        }
    }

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
                        val docJson = if (handle != 0L) NativeBridge.documentToJson(handle, 2) else json
                        store.write(file, docJson)
                        status = "已保存"
                    }) { Text("保存") }
                },
            )
        },
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding).fillMaxSize().padding(horizontal = 12.dp),
        ) {
            item {
                Text(
                    "黄色背景 = 低置信度，请核对；导出时默认不会带出黄色。",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(vertical = 8.dp),
                )
                Row {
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
            }
            items(parsed?.pages?.flatMap { it.nodes } ?: emptyList(), key = { it.id }) { node ->
                NodeEditor(
                    node = node,
                    onTextChange = { newText ->
                        if (handle != 0L) {
                            NativeBridge.applyEdit(handle, node.pageIndex, node.id, newText)
                            refresh()
                        }
                    },
                    onConfirm = {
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
private fun NodeEditor(node: OcrNode, onTextChange: (String) -> Unit, onConfirm: () -> Unit) {
    val container = when {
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
                }
            },
        )
    }
}
