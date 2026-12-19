package com.ocrpro.app.native

/**
 * JNI binding for the shared C++ engine (libocrpro_jni.so).
 * Handles are opaque pointers to OcrproDocument; always destroy them in `use`-like fashion.
 */
object NativeBridge {
    init {
        System.loadLibrary("ocrpro_jni")
    }

    external fun nativeVersion(): String
    external fun documentFromJson(json: String): Long
    external fun documentToJson(handle: Long, indent: Int): String
    external fun applyEdit(handle: Long, pageIndex: Int, nodeId: String, newText: String): Boolean
    external fun confirmNode(handle: Long, pageIndex: Int, nodeId: String): Boolean
    external fun undo(handle: Long): Boolean
    external fun redo(handle: Long): Boolean

    /** Confirms every node flagged for review; returns how many were confirmed. */
    external fun confirmAllReview(handle: Long): Int
    external fun exportDocx(
        handle: Long,
        outputPath: String,
        preserveLayout: Boolean,
        includeReviewHighlights: Boolean,
    ): Boolean
    external fun exportPdf(
        handle: Long,
        outputPath: String,
        fidelity: Boolean,
        pageImagePaths: Array<String>,
    ): Boolean
    external fun destroy(handle: Long)
    external fun lastError(): String

    // Native ONNX OCR engine (PP-OCRv4 det + rec, requires libonnxruntime.so in APK)
    external fun engineCreateOnnx(detModelPath: String, recModelPath: String, threads: Int): Long

    /**
     * Creates the engine with an explicit execution provider request
     * ("cpu" | "nnapi" | "xnnpack"). When the provider is unavailable and
     * [allowCpuFallback] is true the engine runs on CPU and records the real provider in
     * the ODM `engine_info`; pass false to fail instead of silently degrading.
     */
    external fun engineCreateOnnxEx(
        detModelPath: String,
        recModelPath: String,
        threads: Int,
        provider: String,
        allowCpuFallback: Boolean,
    ): Long
    external fun engineDestroy(engine: Long)
    external fun engineProcessImages(engine: Long, imagePaths: Array<String>, title: String): Long

    /** Extracts a PDF native text layer (pages separated by '\f'); null if scanned/unsupported. */
    external fun pdfExtractText(pdfPath: String): String?

    // Formula recognizer (RapidLaTeXOCR ONNX: image_resizer + encoder + decoder + tokenizer)
    external fun formulaCreate(modelDir: String, provider: String, allowCpuFallback: Boolean): Long
    external fun formulaDestroy(handle: Long)

    /**
     * Recognizes a cropped formula image (interleaved 8-bit pixels, channels 1/3/4).
     * Returns LaTeX or null on failure (blank crop / model error / empty output).
     */
    external fun formulaRecognizeRgb(
        handle: Long,
        pixels: ByteArray,
        width: Int,
        height: Int,
        channels: Int,
    ): String?

    /**
     * Fills ODM Formula blocks from the document handle using the page original images.
     * Returns [candidates, recognized, failed, noImage] or null on error.
     */
    external fun documentApplyFormulas(
        docHandle: Long,
        formulaHandle: Long,
        imageRoot: String,
    ): IntArray?
}
