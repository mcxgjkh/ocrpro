package com.ocrpro.app.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.ocrpro.app.data.ModelInstaller

@Composable
fun ModelsScreen(modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val statuses = remember {
        mutableStateMapOf<String, String>().apply {
            ModelInstaller.options.forEach { option ->
                put(
                    option.id,
                    if (ModelInstaller.isInstalled(context, option.id)) "已安装并校验"
                    else "尚未安装"
                )
            }
        }
    }
    var busyId by remember { mutableStateOf<String?>(null) }

    Column(modifier.fillMaxSize().padding(16.dp)) {
        Text("模型管理", style = MaterialTheme.typography.headlineSmall)
        Spacer(Modifier.height(4.dp))
        Text(
            "模型与 APK 分离，按需下载并用注册表 SHA-256 校验（支持断点续传）；仅点击下载时联网，笔记不会上传。",
            style = MaterialTheme.typography.bodySmall,
        )
        Spacer(Modifier.height(12.dp))
        ModelInstaller.options.forEach { option ->
            val installed = runCatching { ModelInstaller.isInstalled(context, option.id) }.getOrDefault(false)
            Card(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                Column(Modifier.padding(14.dp)) {
                    Text("${option.title} · ${option.tier}", style = MaterialTheme.typography.titleMedium)
                    Text(option.subtitle, style = MaterialTheme.typography.bodySmall)
                    Spacer(Modifier.height(8.dp))
                    Text(statuses[option.id] ?: "", style = MaterialTheme.typography.bodyMedium)
                    Spacer(Modifier.height(8.dp))
                    Button(
                        enabled = busyId == null,
                        onClick = {
                            busyId = option.id
                            statuses[option.id] = "正在下载并校验模型…"
                            Thread {
                                val result = runCatching { ModelInstaller.install(context, option.id) }
                                ModelInstaller.onMain {
                                    busyId = null
                                    result.fold(
                                        onSuccess = {
                                            statuses[option.id] =
                                                "已安装 ${it.version}（${it.installedCount} 个文件，SHA-256 已校验）"
                                        },
                                        onFailure = {
                                            statuses[option.id] = "安装失败：${it.message}"
                                            if (ModelInstaller.isInstalled(context, option.id)) {
                                                statuses[option.id] = "已安装（重新下载失败：${it.message}）"
                                            }
                                        },
                                    )
                                }
                            }.start()
                        },
                    ) { Text(if (installed) "重新下载并校验" else "下载并校验模型") }
                }
            }
        }
    }
}
