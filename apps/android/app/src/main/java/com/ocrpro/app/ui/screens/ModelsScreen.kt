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
    var installed by remember { mutableStateOf(ModelInstaller.isInstalled(context)) }
    var busy by remember { mutableStateOf(false) }
    var status by remember {
        mutableStateOf(if (installed) "RapidOCR PP-OCRv4 已安装并校验" else "尚未安装模型")
    }

    Column(modifier.fillMaxSize().padding(16.dp)) {
        Text("模型管理", style = MaterialTheme.typography.headlineSmall)
        Spacer(Modifier.height(4.dp))
        Text(
            "模型与 APK 分离，按需下载并用注册表 SHA-256 校验；仅点击下载时联网，笔记不会上传。",
            style = MaterialTheme.typography.bodySmall,
        )
        Spacer(Modifier.height(12.dp))
        Card(Modifier.fillMaxWidth()) {
            Column(Modifier.padding(14.dp)) {
                Text("RapidOCR PP-OCRv4（ONNX）", style = MaterialTheme.typography.titleMedium)
                Text("中文/英文/混合 · 检测+识别+方向分类 · Apache-2.0",
                    style = MaterialTheme.typography.bodySmall)
                Spacer(Modifier.height(8.dp))
                Text(status, style = MaterialTheme.typography.bodyMedium)
                Spacer(Modifier.height(8.dp))
                Button(
                    enabled = !busy,
                    onClick = {
                        busy = true
                        status = "正在下载并校验模型…"
                        Thread {
                            val result = runCatching { ModelInstaller.installRapidOcr(context) }
                            ModelInstaller.onMain {
                                busy = false
                                result.fold(
                                    onSuccess = {
                                        installed = true
                                        status = "已安装 ${it.version}（${it.installedCount} 个文件，SHA-256 已校验）"
                                    },
                                    onFailure = { status = "安装失败：${it.message}" }
                                )
                            }
                        }.start()
                    },
                ) { Text(if (installed) "重新下载并校验" else "下载并校验模型") }
            }
        }
    }
}
