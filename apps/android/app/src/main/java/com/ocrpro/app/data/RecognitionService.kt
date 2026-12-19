package com.ocrpro.app.data

import android.content.Context
import com.ocrpro.app.native.NativeBridge
import java.io.File

/**
 * Runs the native C++ ONNX OCR pipeline through the shared C ABI.
 * Prefers the lightest installed model (PP-OCRv6 tiny -> PP-OCRv5 mobile -> PP-OCRv4).
 * If no model or runtime is present an explicit error is returned instead of fabricating output.
 */
object RecognitionService {
    class EngineNotAvailableException(message: String) : Exception(message)

    data class ModelFiles(
        val id: String,
        val displayName: String,
        val det: File,
        val rec: File,
    )

    private data class Candidate(
        val id: String,
        val displayName: String,
        val category: String,
        val version: String,
        val detName: String,
        val recName: String,
    )

    // Android light models first; Windows-only server models are intentionally not offered here.
    private val candidates = listOf(
        Candidate("ppocrv6-tiny-onnx", "PP-OCRv6 tiny", "General", "3.10.0",
            "PP-OCRv6_det_tiny.onnx", "PP-OCRv6_rec_tiny.onnx"),
        Candidate("ppocrv5-mobile-onnx", "PP-OCRv5 mobile", "General", "3.10.0",
            "ch_PP-OCRv5_det_mobile.onnx", "ch_PP-OCRv5_rec_mobile.onnx"),
        Candidate("rapidocr-ppocrv4-onnx", "PP-OCRv4", "General", "1.4.4",
            "ch_PP-OCRv4_det_infer.onnx", "ch_PP-OCRv4_rec_infer.onnx"),
    )

    private fun modelDir(context: Context, c: Candidate): File =
        File(File(context.filesDir, "OCRProData"),
            "Models/${c.category}/${c.id}/${c.version}")

    fun installedModels(context: Context): List<ModelFiles> = candidates.mapNotNull { c ->
        val dir = modelDir(context, c)
        val det = File(dir, c.detName)
        val rec = File(dir, c.recName)
        if (det.isFile && rec.isFile) ModelFiles(c.id, c.displayName, det, rec) else null
    }

    fun activeModel(context: Context): ModelFiles? = installedModels(context).firstOrNull()

    fun recognize(context: Context, imageFile: File): Result<String> =
        recognizeImages(context, listOf(imageFile), "OCR Pro")

    /** Blocking; call from a background thread. Multiple images become a multi-page ODM. */
    fun recognizeImages(
        context: Context,
        images: List<File>,
        title: String = "OCR Pro",
    ): Result<String> {
        if (images.isEmpty()) return Result.failure(EngineNotAvailableException("没有可识别的图片"))
        val model = activeModel(context) ?: return Result.failure(
            EngineNotAvailableException(
                "尚未安装 OCR 模型包。请到「模型」页下载并校验模型（原图已保存在本地，不会上传）。"
            )
        )
        val engine = NativeBridge.engineCreateOnnx(model.det.absolutePath, model.rec.absolutePath, 2)
        if (engine == 0L) {
            return Result.failure(
                EngineNotAvailableException("ONNX 引擎初始化失败（需打包 libonnxruntime.so）：" + NativeBridge.lastError())
            )
        }
        try {
            val paths = Array(images.size) { images[it].absolutePath }
            val document = NativeBridge.engineProcessImages(engine, paths, title)
            if (document == 0L) {
                return Result.failure(EngineNotAvailableException("识别失败：" + NativeBridge.lastError()))
            }
            try {
                val json = NativeBridge.documentToJson(document, 2)
                    ?: return Result.failure(EngineNotAvailableException("ODM 序列化失败"))
                return Result.success(json)
            } finally {
                NativeBridge.destroy(document)
            }
        } finally {
            NativeBridge.engineDestroy(engine)
        }
    }
}
