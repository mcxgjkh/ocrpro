package com.ocrpro.app.ui.screens

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.material3.OutlinedTextField
import androidx.work.WorkInfo
import androidx.work.WorkManager
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.LibraryRepository
import com.ocrpro.app.data.NodeEntity
import com.ocrpro.app.data.PdfImporter
import com.ocrpro.app.data.RecognitionWorker
import com.ocrpro.app.data.TextLayerDocument
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

@Composable
fun HomeScreen(
    store: DocumentStore,
    modifier: Modifier = Modifier,
    onOpenDocument: (File) -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val repository = remember { LibraryRepository(context) }
    var message by remember { mutableStateOf<String?>(null) }
    var documents by remember { mutableStateOf(store.documents()) }
    var lastOpenedWorkPath by remember { mutableStateOf<String?>(null) }
    var searchQuery by remember { mutableStateOf(TextFieldValue("")) }
    var searchResults by remember { mutableStateOf<List<NodeEntity>>(emptyList()) }

    val workManager = remember { WorkManager.getInstance(context) }
    val workInfos by workManager.getWorkInfosForUniqueWorkFlow(RecognitionWorker.WORK_NAME)
        .collectAsState(initial = emptyList())
    val activeInfo = workInfos.lastOrNull()
    val busy = activeInfo?.state == WorkInfo.State.RUNNING || activeInfo?.state == WorkInfo.State.ENQUEUED

    LaunchedEffect(activeInfo) {
        val info = activeInfo ?: return@LaunchedEffect
        when (info.state) {
            WorkInfo.State.SUCCEEDED -> {
                val path = info.outputData.getString(RecognitionWorker.KEY_DOC_PATH)
                if (path != null && path != lastOpenedWorkPath) {
                    lastOpenedWorkPath = path
                    documents = store.documents()
                    message = null
                    onOpenDocument(File(path))
                }
            }
            WorkInfo.State.FAILED -> {
                val err = info.outputData.getString(RecognitionWorker.KEY_ERROR) ?: "未知错误"
                message = "后台识别失败：$err（原图已保存在本地）"
            }
            else -> Unit
        }
    }

    fun enqueueRecognition(images: List<File>, title: String) {
        message = "已加入后台识别队列（${images.size} 页），可切到后台运行…"
        RecognitionWorker.enqueue(context, images, title)
    }

    fun recognizeTextLayer(nativeText: String, title: String, sourceName: String) {
        scope.launch {
            val json = withContext(Dispatchers.Default) {
                TextLayerDocument.build(title, nativeText, sourceName)
            }
            val docFile = store.newDocumentFile("pdf_text")
            store.write(docFile, json)
            withContext(Dispatchers.IO) { repository.indexDocument(docFile, json) }
            documents = store.documents()
            message = null
            onOpenDocument(docFile)
        }
    }

    val pickImage = rememberLauncherForActivityResult(
        ActivityResultContracts.GetContent()
    ) { uri: Uri? ->
        if (uri != null && !busy) {
            runCatching {
                store.importImage(uri, uri.lastPathSegment)
            }.fold(
                onSuccess = { file -> enqueueRecognition(listOf(file), "OCR Pro") },
                onFailure = { message = "导入失败：${it.message}" },
            )
        }
    }

    val pickPdf = rememberLauncherForActivityResult(
        ActivityResultContracts.GetContent()
    ) { uri: Uri? ->
        if (uri != null && !busy) {
            scope.launch {
                message = "正在读取 PDF…"
                val imported = withContext(Dispatchers.IO) {
                    runCatching { PdfImporter.importSmart(context, uri) }
                }
                imported.fold(
                    onSuccess = { smart ->
                        if (smart.hasTextLayer) {
                            recognizeTextLayer(smart.nativeText ?: "", "OCR Pro PDF", uri.lastPathSegment ?: "document.pdf")
                        } else {
                            enqueueRecognition(smart.pageImages, "OCR Pro PDF")
                        }
                    },
                    onFailure = { error ->
                        message = "PDF 导入失败：${error.message}"
                    },
                )
            }
        }
    }

    Column(modifier.fillMaxSize().padding(16.dp)) {
        Text("OCR Pro", style = MaterialTheme.typography.headlineMedium)
        Spacer(Modifier.height(4.dp))
        Text(
            "本地离线手写笔记识别 · 原图与文字都不上传",
            style = MaterialTheme.typography.bodyMedium,
        )
        Spacer(Modifier.height(16.dp))
        Button(
            onClick = { pickImage.launch("image/*") },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("导入图片并识别") }
        Button(
            onClick = { pickPdf.launch("application/pdf") },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
        ) { Text("导入 PDF 并识别") }

        if (busy) {
            Spacer(Modifier.height(12.dp))
            LinearProgressIndicator(Modifier.fillMaxWidth())
        }
        Spacer(Modifier.height(12.dp))
        OutlinedTextField(
            value = searchQuery,
            onValueChange = { value ->
                searchQuery = value
                scope.launch {
                    searchResults = withContext(Dispatchers.IO) { repository.search(value.text) }
                }
            },
            label = { Text("搜索文档文字（Room）") },
            modifier = Modifier.fillMaxWidth(),
            singleLine = true,
        )
        if (searchResults.isNotEmpty()) {
            Card(Modifier.fillMaxWidth().padding(top = 4.dp)) {
                Column(Modifier.padding(12.dp)) {
                    searchResults.take(5).forEach { hit ->
                        val title = hit.text.take(30).replace("\n", " ")
                        Text("第 ${hit.pageIndex + 1} 页 · $title", style = MaterialTheme.typography.bodySmall)
                    }
                }
            }
        }

        message?.let {
            Spacer(Modifier.height(12.dp))
            Card(Modifier.fillMaxWidth()) {
                Text(it, Modifier.padding(12.dp), style = MaterialTheme.typography.bodySmall)
            }
        }

        Spacer(Modifier.height(20.dp))
        Text("文档", style = MaterialTheme.typography.titleMedium)
        Spacer(Modifier.height(8.dp))
        if (documents.isEmpty()) {
            Text("暂无文档。导入图片或 PDF 开始识别。", style = MaterialTheme.typography.bodyMedium)
        } else {
            LazyColumn(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                items(documents) { file ->
                    Card(
                        Modifier.fillMaxWidth().clickable { onOpenDocument(file) }
                    ) {
                        Row(Modifier.padding(14.dp)) {
                            Column(Modifier.fillMaxWidth()) {
                                Text(file.name, style = MaterialTheme.typography.bodyLarge)
                                Text(
                                    "点击打开编辑器",
                                    style = MaterialTheme.typography.bodySmall,
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}
