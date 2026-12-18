package com.ocrpro.app.data

import android.content.Context
import java.io.File

/**
 * Recognition entry point. The ONNX Runtime / model download integration is tracked in
 * PROJECT_STATUS.md; until a model package is installed this returns an explicit error
 * instead of fabricating a document.
 */
object RecognitionService {
    class EngineNotAvailableException(message: String) : Exception(message)

    fun recognize(context: Context, imageFile: File): Result<String> {
        val modelDir = File(File(context.filesDir, "OCRProData"), "Models")
        if (!modelDir.exists()) {
            return Result.failure(
                EngineNotAvailableException(
                    "尚未安装 OCR 模型包。请在「模型管理」下载轻量中文/英文模型后再试；" +
                        "原图已保存在本地，不会上传。"
                )
            )
        }
        return Result.failure(
            EngineNotAvailableException("Android 端推理后端尚未接入（等待 ONNX Runtime 模型包集成）。")
        )
    }
}
