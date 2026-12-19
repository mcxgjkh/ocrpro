package com.ocrpro.app.data

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.pdf.PdfRenderer
import android.net.Uri
import android.os.ParcelFileDescriptor
import com.ocrpro.app.native.NativeBridge
import java.io.File
import java.io.FileOutputStream

/**
 * Imports a PDF by rendering each page with Android's PdfRenderer into app-private PNGs.
 * The original PDF is only read through a content descriptor; nothing is uploaded.
 * Native text-layer extraction is not available in PdfRenderer, so scanned and digital
 * PDFs both go through page rendering (native-text fast path is tracked in TODO).
 */
object PdfImporter {
    private const val TARGET_LONG_SIDE_PX = 1600

    /** Either a native text layer (fast route for digital PDFs) or rendered page images. */
    class SmartResult(val nativeText: String?, val pageImages: List<File>) {
        val hasTextLayer: Boolean get() = !nativeText.isNullOrBlank()
    }

    /**
     * Tries the native PDF text-layer parser first; only scanned PDFs (or parse failures)
     * are rendered to PNG for OCR. Nothing leaves the device.
     */
    fun importSmart(context: Context, uri: Uri, maxPages: Int = 80): SmartResult {
        val temp = File(context.cacheDir, "import_${System.currentTimeMillis()}.pdf")
        try {
            context.contentResolver.openInputStream(uri)?.use { input ->
                temp.outputStream().use { output -> input.copyTo(output) }
            } ?: error("无法读取 PDF")
            val native = runCatching { NativeBridge.pdfExtractText(temp.absolutePath) }.getOrNull()
            if (!native.isNullOrBlank()) {
                val pages = native.split('\u000c').filter { it.isNotBlank() }
                if (pages.isNotEmpty()) {
                    val limited = pages.take(maxPages).joinToString("\u000c")
                    return SmartResult(limited, emptyList())
                }
            }
            return SmartResult(null, importPdf(context, uri, maxPages))
        } finally {
            temp.delete()
        }
    }

    fun importPdf(context: Context, uri: Uri, maxPages: Int = 80): List<File> {
        val imagesDir = File(context.filesDir, "images").apply { mkdirs() }
        val pfd: ParcelFileDescriptor = context.contentResolver.openFileDescriptor(uri, "r")
            ?: error("无法打开 PDF 文件")
        val outputs = mutableListOf<File>()
        try {
            PdfRenderer(pfd).use { renderer ->
                val pages = minOf(renderer.pageCount, maxPages)
                require(pages > 0) { "PDF 没有可渲染页面" }
                val stamp = System.currentTimeMillis()
                for (index in 0 until pages) {
                    renderer.openPage(index).use { page ->
                        val scale = TARGET_LONG_SIDE_PX.toFloat() /
                            maxOf(page.width, page.height, 1).toFloat()
                        val width = maxOf(1, (page.width * scale).toInt())
                        val height = maxOf(1, (page.height * scale).toInt())
                        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                        bitmap.eraseColor(Color.WHITE)
                        page.render(bitmap, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
                        val out = File(imagesDir, "pdf_${stamp}_p${index + 1}.png")
                        FileOutputStream(out).use { stream ->
                            bitmap.compress(Bitmap.CompressFormat.PNG, 100, stream)
                        }
                        bitmap.recycle()
                        outputs.add(out)
                    }
                }
            }
        } catch (t: Throwable) {
            outputs.forEach { it.delete() }
            throw t
        }
        return outputs
    }
}
