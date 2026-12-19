package com.ocrpro.app.data

import android.content.Context
import com.ocrpro.app.native.NativeBridge
import java.io.File

/**
 * Runs the native C++ ONNX OCR pipeline (PP-OCRv4 det + rec) through the shared C ABI.
 * Requires model files under files/OCRProData/Models/General/rapidocr-ppocrv4-onnx/1.4.4
 * and libonnxruntime.so packaged in the APK's jniLibs. If either is missing an explicit
 * error is returned instead of fabricating output.
 */
object RecognitionService {
    class EngineNotAvailableException(message: String) : Exception(message)

    fun modelDirectory(context: Context): File =
        File(File(context.filesDir, "OCRProData"), "Models/General/rapidocr-ppocrv4-onnx/1.4.4")

    fun recognize(context: Context, imageFile: File): Result<String> {
        val dir = modelDirectory(context)
        val det = File(dir, "ch_PP-OCRv4_det_infer.onnx")
        val rec = File(dir, "ch_PP-OCRv4_rec_infer.onnx")
        if (!det.exists() || !rec.exists()) {
            return Result.failure(
                EngineNotAvailableException(
                    "尚未安装 OCR 模型包（需 det/rec 两个 ONNX 文件）。原图已保存在本地，不会上传。"
                )
            )
        }
        val engine = NativeBridge.engineCreateOnnx(det.absolutePath, rec.absolutePath, 2)
        if (engine == 0L) {
            return Result.failure(
                EngineNotAvailableException("ONNX 引擎初始化失败（需打包 libonnxruntime.so）：" + NativeBridge.lastError())
            )
        }
        try {
            val document = NativeBridge.engineProcessImages(
                engine, arrayOf(imageFile.absolutePath), "OCR Pro"
            )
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
