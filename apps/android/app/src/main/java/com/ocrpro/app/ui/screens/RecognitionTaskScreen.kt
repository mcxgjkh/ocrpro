package com.ocrpro.app.ui.screens

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.work.WorkInfo
import androidx.work.WorkManager
import com.ocrpro.app.data.RecognitionWorker
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6Card
import com.ocrpro.app.ui.theme.Stage6PrimaryButton
import com.ocrpro.app.ui.theme.Stage6SecondaryButton
import com.ocrpro.app.ui.theme.Stage6Space
import com.ocrpro.app.ui.theme.Stage6TopBar

/**
 * Recognition task page (plan §7): document name, page counts, real per-page progress
 * from the WorkManager worker, cancel action. Leaving the page never cancels the task —
 * WorkManager keeps it running in the background and the app navigates to the editor on
 * success (handled at app level).
 */
@Composable
fun RecognitionTaskScreen(
    title: String,
    pageCount: Int,
    onBack: () -> Unit,
) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val workManager = remember { WorkManager.getInstance(context) }
    val workInfos by workManager
        .getWorkInfosForUniqueWorkFlow(RecognitionWorker.WORK_NAME)
        .collectAsState(initial = emptyList())
    val info = workInfos.lastOrNull()

    val state = info?.state
    val progress = info?.progress?.getInt(RecognitionWorker.KEY_PROGRESS, 0) ?: 0
    val done = info?.progress?.getInt(RecognitionWorker.KEY_DONE_PAGES, 0) ?: 0
    val total = info?.progress?.getInt(RecognitionWorker.KEY_TOTAL_PAGES, pageCount) ?: pageCount
    val current = info?.progress?.getInt(RecognitionWorker.KEY_CURRENT_PAGE, 1) ?: 1
    val failed = info?.progress?.getInt(RecognitionWorker.KEY_FAILED_PAGES, 0) ?: 0
    val errorText = info?.outputData?.getString(RecognitionWorker.KEY_ERROR)

    Column(Modifier.fillMaxSize()) {
        Stage6TopBar(title = "识别任务", onBack = onBack)
        Column(Modifier.padding(horizontal = Stage6Space.pageHorizontal).weight(1f)) {
            Text(title, style = MaterialTheme.typography.headlineSmall, color = palette.textPrimary)
            Spacer(Modifier.height(Stage6Space.x1))
            Text(
                "共 $pageCount 页 · 本地离线识别（不上传原图）",
                style = MaterialTheme.typography.bodySmall,
                color = palette.textMuted,
            )
            Spacer(Modifier.height(Stage6Space.x5))
            when (state) {
                WorkInfo.State.RUNNING, WorkInfo.State.ENQUEUED -> {
                    val shownTotal = if (total > 0) total else pageCount
                    val shownCurrent = current.coerceIn(1, shownTotal.coerceAtLeast(1))
                    Text(
                        text = "正在识别第 $shownCurrent 页，共 $shownTotal 页",
                        style = MaterialTheme.typography.titleMedium,
                        color = palette.textPrimary,
                    )
                    Spacer(Modifier.height(Stage6Space.x3))
                    LinearProgressIndicator(
                        progress = { (progress.coerceIn(0, 100)) / 100f },
                        modifier = Modifier.fillMaxWidth().height(4.dp),
                        color = palette.accent,
                        trackColor = palette.surface2,
                    )
                    Spacer(Modifier.height(Stage6Space.x2))
                    Text(
                        text = "已完成 $done 页 · 失败 $failed 页 · $progress%",
                        style = MaterialTheme.typography.bodySmall,
                        color = palette.textSecondary,
                    )
                    Spacer(Modifier.height(Stage6Space.x5))
                    Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
                        Text(
                            "可以返回首页或切到后台，任务会继续在后台运行；完成后会自动打开编辑器。",
                            style = MaterialTheme.typography.bodySmall,
                            color = palette.textSecondary,
                        )
                    }
                }
                WorkInfo.State.SUCCEEDED -> {
                    Text("识别完成，正在打开编辑器…", style = MaterialTheme.typography.titleMedium, color = palette.success)
                }
                WorkInfo.State.FAILED -> {
                    Stage6Card(Modifier.fillMaxWidth(), backgroundColor = palette.surface1) {
                        Column {
                            Text("识别失败", style = MaterialTheme.typography.titleMedium, color = palette.error)
                            Spacer(Modifier.height(Stage6Space.x1))
                            Text(
                                errorText ?: "未知错误（原图已保存在本地）",
                                style = MaterialTheme.typography.bodyMedium,
                                color = palette.textSecondary,
                            )
                        }
                    }
                }
                WorkInfo.State.CANCELLED -> {
                    Stage6Card(Modifier.fillMaxWidth(), contentPadding = 14) {
                        Text(
                            "已取消识别任务。已保存的原图不会被删除。",
                            style = MaterialTheme.typography.bodyMedium,
                            color = palette.textSecondary,
                        )
                    }
                }
                null -> {
                    Text("任务状态未知，可能已结束。", style = MaterialTheme.typography.bodyMedium, color = palette.textMuted)
                }
                else -> {
                    Text("等待识别…", style = MaterialTheme.typography.bodyMedium, color = palette.textSecondary)
                }
            }
        }
        Box(Modifier.padding(horizontal = Stage6Space.pageHorizontal).padding(vertical = Stage6Space.x3)) {
            if (state == WorkInfo.State.RUNNING || state == WorkInfo.State.ENQUEUED) {
                Stage6SecondaryButton(
                    text = "取消任务",
                    onClick = { workManager.cancelUniqueWork(RecognitionWorker.WORK_NAME) },
                    modifier = Modifier.fillMaxWidth(),
                )
            } else {
                Stage6PrimaryButton(
                    text = "返回首页",
                    onClick = onBack,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        }
    }
}
