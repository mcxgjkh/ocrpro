package com.ocrpro.app.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

private data class ModelRow(val name: String, val role: String, val status: String)

private val candidateModels = listOf(
    ModelRow("PP-OCRv5 轻量检测", "文字区域检测（移动端）", "候选 · 待评估"),
    ModelRow("PP-OCRv6 tiny", "中英文行识别（低功耗）", "候选 · 待评估"),
    ModelRow("PP-OCRv6 small", "中英文行识别（均衡）", "候选 · 待评估"),
    ModelRow("手写中文专用模型", "中文手写识别", "候选 · 待实测"),
    ModelRow("公式识别模型", "LaTeX 公式", "候选 · 待实测"),
)

@Composable
fun ModelsScreen(modifier: Modifier = Modifier) {
    Column(modifier.fillMaxSize().padding(16.dp)) {
        Text("模型管理", style = MaterialTheme.typography.headlineSmall)
        Spacer(Modifier.height(4.dp))
        Text(
            "模型与 APK 分离，按需下载并校验 SHA-256。当前版本尚未接入模型下载与推理后端，以下为候选清单。",
            style = MaterialTheme.typography.bodySmall,
        )
        Spacer(Modifier.height(12.dp))
        LazyColumn {
            items(candidateModels) { model ->
                Card(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
                    Column(Modifier.padding(14.dp)) {
                        Text(model.name, style = MaterialTheme.typography.titleMedium)
                        Text(model.role, style = MaterialTheme.typography.bodyMedium)
                        Text(model.status, style = MaterialTheme.typography.bodySmall)
                    }
                }
            }
        }
    }
}
