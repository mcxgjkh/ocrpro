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
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.PdfImporter
import com.ocrpro.app.data.RecognitionService
import java.io.File

@Composable
fun HomeScreen(
    store: DocumentStore,
    modifier: Modifier = Modifier,
    onOpenDocument: (File) -> Unit,
) {
    val context = LocalContext.current
    var message by remember { mutableStateOf<String?>(null) }
    var documents by remember { mutableStateOf(store.documents()) }

    val pickImage = rememberLauncherForActivityResult(
        ActivityResultContracts.GetContent()
    ) { uri: Uri? ->
        if (uri != null) {
            runCatching {
                val file = store.importImage(uri, uri.lastPathSegment)
                val result = RecognitionService.recognize(context, file)
                result.fold(
                    onSuccess = { json ->
                        val docFile = store.newDocumentFile("note")
                        store.write(docFile, json)
                        documents = store.documents()
                        onOpenDocument(docFile)
                    },
                    onFailure = { error ->
                        message = "已保存原图：${file.name}\n识别暂不可用：${error.message}"
                    },
                )
            }.onFailure { message = "导入失败：${it.message}" }
        }
    }

    val pickPdf = rememberLauncherForActivityResult(
        ActivityResultContracts.GetContent()
    ) { uri: Uri? ->
        if (uri != null) {
            runCatching {
                val pages = PdfImporter.importPdf(context, uri)
                message = "已导入 PDF 共 ${pages.size} 页到本地 images 目录（原文件不上传）。" +
                    "识别后端接入后可直接对这些页面运行 OCR。"
            }.onFailure { error ->
                message = "PDF 导入失败：${error.message}"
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
        Button(onClick = { pickImage.launch("image/*") }, modifier = Modifier.fillMaxWidth()) {
            Text("导入图片")
        }
        Button(
            onClick = { pickPdf.launch("application/pdf") },
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
        ) { Text("导入 PDF") }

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
            Text("暂无文档。导入图片或打开已有 ODM 文档。", style = MaterialTheme.typography.bodyMedium)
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
