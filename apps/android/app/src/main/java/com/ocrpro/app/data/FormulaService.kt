package com.ocrpro.app.data

import android.content.Context
import com.ocrpro.app.native.NativeBridge
import java.io.File

/**
 * Formula recognition through the shared C++ engine (RapidLaTeXOCR ONNX:
 * image_resizer + encoder + decoder + tokenizer). Model files stay local under
 * filesDir/OCRProData/Models/Formula/rapid-latex-ocr/0.0.9 and are never uploaded.
 * Failures are explicit errors: a formula is never fabricated and failed blocks
 * keep their original image evidence (unrecognized=true in the ODM).
 */
object FormulaService {
    class FormulaNotAvailableException(message: String) : Exception(message)

    data class FormulaCounts(
        val candidates: Int,
        val recognized: Int,
        val failed: Int,
        val noImage: Int,
    )

    private val modelFileNames = listOf(
        "image_resizer.onnx", "encoder.onnx", "decoder.onnx", "tokenizer.json",
    )

    fun modelDir(context: Context): File =
        File(File(context.filesDir, "OCRProData"), "Models/Formula/rapid-latex-ocr/0.0.9")

    fun isInstalled(context: Context): Boolean {
        val dir = modelDir(context)
        return modelFileNames.all { File(dir, it).isFile }
    }

    /**
     * Recognizes a cropped formula image given as interleaved 8-bit pixels
     * (channels 1 = gray, 3 = RGB, 4 = RGBA). Blocking; call from a background thread.
     */
    fun recognize(
        context: Context,
        pixels: ByteArray,
        width: Int,
        height: Int,
        channels: Int,
        provider: String = RecognitionService.preferredProvider,
        allowCpuFallback: Boolean = RecognitionService.allowCpuFallback,
    ): Result<String> {
        if (!isInstalled(context)) {
            return Result.failure(
                FormulaNotAvailableException("尚未安装公式模型（rapid-latex-ocr 0.0.9）。请到「模型」页下载并校验。")
            )
        }
        val handle = NativeBridge.formulaCreate(modelDir(context).absolutePath, provider, allowCpuFallback)
        if (handle == 0L) {
            return Result.failure(
                FormulaNotAvailableException("公式识别器初始化失败：" + NativeBridge.lastError())
            )
        }
        try {
            val latex = NativeBridge.formulaRecognizeRgb(handle, pixels, width, height, channels)
                ?: return Result.failure(
                    FormulaNotAvailableException("公式未识别：" + NativeBridge.lastError())
                )
            return Result.success(latex)
        } finally {
            NativeBridge.formulaDestroy(handle)
        }
    }

    /**
     * Fills eligible Formula blocks of an ODM JSON document (empty formula_latex and not
     * unrecognized) by cropping each block from the page's original_image (resolved
     * relative to [imageRoot] when non-empty). Returns the updated ODM JSON and counters.
     */
    fun applyToDocument(
        context: Context,
        odmJson: String,
        imageRoot: String = "",
        provider: String = RecognitionService.preferredProvider,
        allowCpuFallback: Boolean = RecognitionService.allowCpuFallback,
    ): Result<Pair<String, FormulaCounts>> {
        if (!isInstalled(context)) {
            return Result.failure(
                FormulaNotAvailableException("尚未安装公式模型（rapid-latex-ocr 0.0.9）。请到「模型」页下载并校验。")
            )
        }
        val formulaHandle =
            NativeBridge.formulaCreate(modelDir(context).absolutePath, provider, allowCpuFallback)
        if (formulaHandle == 0L) {
            return Result.failure(
                FormulaNotAvailableException("公式识别器初始化失败：" + NativeBridge.lastError())
            )
        }
        var docHandle = 0L
        try {
            docHandle = NativeBridge.documentFromJson(odmJson)
            if (docHandle == 0L) {
                return Result.failure(
                    FormulaNotAvailableException("ODM 解析失败：" + NativeBridge.lastError())
                )
            }
            val counts = NativeBridge.documentApplyFormulas(docHandle, formulaHandle, imageRoot)
                ?: return Result.failure(
                    FormulaNotAvailableException("公式识别失败：" + NativeBridge.lastError())
                )
            val json = NativeBridge.documentToJson(docHandle, 2)
                ?: return Result.failure(FormulaNotAvailableException("ODM 序列化失败"))
            return Result.success(
                json to FormulaCounts(counts[0], counts[1], counts[2], counts[3])
            )
        } finally {
            if (docHandle != 0L) NativeBridge.destroy(docHandle)
            NativeBridge.formulaDestroy(formulaHandle)
        }
    }
}
