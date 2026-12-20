package com.ocrpro.app.data

import android.content.Context
import androidx.work.BackoffPolicy
import androidx.work.CoroutineWorker
import androidx.work.Data
import androidx.work.ExistingWorkPolicy
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import androidx.work.workDataOf
import java.io.File
import java.util.concurrent.TimeUnit

/**
 * Background OCR task persisted by WorkManager: survives app backgrounding/process death,
 * retries on transient failures and writes the ODM + Room index on success.
 */
class RecognitionWorker(appContext: Context, params: WorkerParameters) : CoroutineWorker(appContext, params) {
    override suspend fun doWork(): Result {
        val paths = inputData.getStringArray(KEY_IMAGES) ?: return Result.failure(error("缺少图片参数"))
        val images = paths.map { File(it) }.filter { it.isFile }
        if (images.isEmpty()) return Result.failure(error("图片文件不存在"))
        val title = inputData.getString(KEY_TITLE) ?: "OCR Pro"
        setProgress(workDataOf(KEY_PROGRESS to 0, KEY_DONE_PAGES to 0,
            KEY_TOTAL_PAGES to images.size, KEY_FAILED_PAGES to 0, KEY_CURRENT_PAGE to 1))
        var failedPages = 0
        val result = RecognitionService.recognizeImages(
            applicationContext, images, title,
            onProgress = { p ->
                failedPages = p.failedPages
                // onProgress fires from the caller thread inside the blocking loop;
                // runBlocking bridges to suspend setProgress (one tiny write per page).
                runCatching {
                    kotlinx.coroutines.runBlocking {
                        setProgress(
                            workDataOf(
                                KEY_PROGRESS to (p.donePages * 100 / p.totalPages.coerceAtLeast(1)),
                                KEY_DONE_PAGES to p.donePages,
                                KEY_TOTAL_PAGES to p.totalPages,
                                KEY_CURRENT_PAGE to (p.currentPage + 1).coerceAtMost(p.totalPages),
                                KEY_FAILED_PAGES to p.failedPages,
                            )
                        )
                    }
                }
            },
            shouldStop = { isStopped },
        )
        val json = result.getOrElse { t ->
            val msg = t.message ?: "识别失败"
            return if (runAttemptCount < 2 && msg.contains("失败") && !msg.contains("取消")) {
                Result.retry()
            } else {
                Result.failure(error(msg))
            }
        }
        val store = DocumentStore(applicationContext)
        val doc = store.newDocumentFile("note")
        store.write(doc, json)
        runCatching { LibraryRepository(applicationContext).indexDocument(doc, json) }
        setProgress(workDataOf(KEY_PROGRESS to 100, KEY_DONE_PAGES to images.size,
            KEY_TOTAL_PAGES to images.size, KEY_FAILED_PAGES to failedPages,
            KEY_CURRENT_PAGE to images.size))
        return Result.success(workDataOf(KEY_DOC_PATH to doc.absolutePath, KEY_FAILED_PAGES to failedPages))
    }

    private fun error(message: String): Data = workDataOf(KEY_ERROR to message)

    companion object {
        const val WORK_NAME = "ocr_recognize"
        const val KEY_IMAGES = "images"
        const val KEY_TITLE = "title"
        const val KEY_PROGRESS = "progress"
        const val KEY_DONE_PAGES = "donePages"
        const val KEY_TOTAL_PAGES = "totalPages"
        const val KEY_CURRENT_PAGE = "currentPage"
        const val KEY_FAILED_PAGES = "failedPages"
        const val KEY_DOC_PATH = "docPath"
        const val KEY_ERROR = "error"

        fun enqueue(context: Context, images: List<File>, title: String) {
            val input = workDataOf(
                KEY_IMAGES to Array(images.size) { images[it].absolutePath },
                KEY_TITLE to title,
            )
            val request = OneTimeWorkRequestBuilder<RecognitionWorker>()
                .setInputData(input)
                .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 15, TimeUnit.SECONDS)
                .addTag(WORK_NAME)
                .build()
            WorkManager.getInstance(context)
                .enqueueUniqueWork(WORK_NAME, ExistingWorkPolicy.REPLACE, request)
        }
    }
}
