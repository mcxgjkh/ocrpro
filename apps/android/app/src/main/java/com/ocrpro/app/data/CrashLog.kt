package com.ocrpro.app.data

import android.content.Context
import java.io.File
import java.io.PrintWriter
import java.io.StringWriter
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Stage 7 local diagnostics: records unexpected crashes into the app-private
 * `OCRProData/diagnostics/crash.log` (size-capped), never uploads anything.
 * The log is shown in Settings -> 关于 -> 诊断日志 for manual copy by the user.
 */
object CrashLog {
    const val MAX_BYTES = 256 * 1024
    private const val FILE_NAME = "crash.log"

    fun logFile(context: Context): File =
        File(File(context.filesDir, "OCRProData"), "diagnostics/$FILE_NAME")

    /** Installs a chaining uncaught-exception handler; keeps the previous handler. */
    fun install(context: Context) {
        val appContext = context.applicationContext
        val previous = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { thread, throwable ->
            runCatching { appendLimited(logFile(appContext), format(thread.name, throwable, Date())) }
            previous?.uncaughtException(thread, throwable)
        }
    }

    /** Pure: formats one crash record. */
    fun format(threadName: String, throwable: Throwable, now: Date = Date()): String {
        val writer = StringWriter()
        PrintWriter(writer).use { throwable.printStackTrace(it) }
        val stamp = SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(now)
        return "=== $stamp [$threadName] ===\n$writer\n"
    }

    /** Pure: appends [text], keeping only the newest [maxBytes] so the file stays bounded. */
    fun appendLimited(file: File, text: String, maxBytes: Int = MAX_BYTES) {
        file.parentFile?.mkdirs()
        val existing = if (file.isFile) file.readText() else ""
        var combined = existing + text
        if (combined.toByteArray().size > maxBytes) {
            val bytes = combined.toByteArray()
            combined = String(bytes.copyOfRange(bytes.size - maxBytes, bytes.size))
        }
        file.writeText(combined)
    }

    /** Returns the crash log text, or an empty string when no crash was recorded. */
    fun read(context: Context): String = runCatching {
        val file = logFile(context)
        if (file.isFile) file.readText() else ""
    }.getOrDefault("")

    /** Clears the crash log. */
    fun clear(context: Context) {
        runCatching { logFile(context).delete() }
    }
}
