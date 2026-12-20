package com.ocrpro.app.data

import android.content.Context
import java.io.File

/** Stores ODM JSON documents and imported originals in app-private storage. */
class DocumentStore(private val context: Context) {
    private val documentsDir: File
        get() = File(context.filesDir, "documents").apply { mkdirs() }
    private val imagesDir: File
        get() = File(context.filesDir, "images").apply { mkdirs() }

    fun documents(): List<File> =
        documentsDir.listFiles { file -> file.isFile && file.name.endsWith(".odm.json") }
            ?.sortedByDescending { it.lastModified() } ?: emptyList()

    fun newDocumentFile(prefix: String): File {
        val safePrefix = prefix.replace(Regex("[^a-zA-Z0-9_\\-\\u4e00-\\u9fa5]"), "_").take(40)
        return File(documentsDir, "${safePrefix}_${System.currentTimeMillis()}.odm.json")
    }

    fun read(file: File): String = file.readText(Charsets.UTF_8)

    fun write(file: File, json: String) {
        val tmp = File(file.parentFile, file.name + ".tmp")
        tmp.writeText(json, Charsets.UTF_8)
        if (!tmp.renameTo(file)) {
            file.writeText(json, Charsets.UTF_8)
            tmp.delete()
        }
    }

    /** Copies a content URI into app-private storage and returns the copied image file. */
    fun importImage(uri: android.net.Uri, displayName: String?): File {
        val safeName = (displayName ?: "image_${System.currentTimeMillis()}.png")
            .replace(Regex("[^a-zA-Z0-9_\\-.\\u4e00-\\u9fa5]"), "_")
        val target = File(imagesDir, "${System.currentTimeMillis()}_$safeName")
        context.contentResolver.openInputStream(uri)?.use { input ->
            target.outputStream().use { output -> input.copyTo(output) }
        } ?: error("无法读取所选文件")
        return target
    }

    /** Total bytes occupied by saved documents and imported originals (settings screen). */
    fun storageUsageBytes(): Long {
        fun dirSize(dir: File): Long = dir.walkTopDown().filter { it.isFile }.sumOf { it.length() }
        return dirSize(documentsDir) + dirSize(imagesDir)
    }

    /** Deletes a document file (caller confirms first and removes its Room index). */
    fun deleteDocument(file: File): Boolean = runCatching { file.delete() }.getOrDefault(false)

    /** 清理缓存不会删除 documents/images 中的原稿与文档。 */
    fun clearCacheOnly(): Long {
        val cacheDir = context.cacheDir
        var freed = 0L
        cacheDir.listFiles()?.forEach { child ->
            freed += child.deleteRecursivelySafe()
        }
        return freed
    }

    private fun File.deleteRecursivelySafe(): Long {
        var total = 0L
        if (isDirectory) {
            listFiles()?.forEach { total += it.deleteRecursivelySafe() }
        } else {
            total += length()
        }
        delete()
        return total
    }
}
