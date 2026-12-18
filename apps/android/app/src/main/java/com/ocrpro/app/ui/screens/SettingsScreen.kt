package com.ocrpro.app.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.DocumentStore

@Composable
fun SettingsScreen(store: DocumentStore, modifier: Modifier = Modifier) {
    var message by remember { mutableStateOf("") }
    Column(modifier.fillMaxSize().padding(16.dp)) {
        Text("设置", style = MaterialTheme.typography.headlineSmall)
        Spacer(Modifier.height(12.dp))
        Text("隐私", style = MaterialTheme.typography.titleMedium)
        Text(
            "默认完全本地处理：不自动上传笔记图片，不调用第三方云端识别，不把正文写入日志。",
            style = MaterialTheme.typography.bodyMedium,
        )
        Spacer(Modifier.height(16.dp))
        Text("缓存", style = MaterialTheme.typography.titleMedium)
        Text("清理缓存不会删除原稿与已保存文档。", style = MaterialTheme.typography.bodyMedium)
        Spacer(Modifier.height(8.dp))
        Button(onClick = {
            val freed = store.clearCacheOnly()
            message = "已清理缓存 ${freed / 1024} KB"
        }) { Text("清理缓存") }
        if (message.isNotEmpty()) {
            Spacer(Modifier.height(8.dp))
            Text(message, style = MaterialTheme.typography.bodySmall)
        }
    }
}
