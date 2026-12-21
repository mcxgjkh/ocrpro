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

    /** Model tier (plan 7.1): Lite for previews, Standard for daily notes, High Quality when resources allow. */
    enum class Tier { Lite, Standard, HighQuality }

    private data class Candidate(
        val id: String,
        val displayName: String,
        val category: String,
        val version: String,
        val detName: String,
        val recName: String,
        val tier: Tier,
    )

    // Rec-only self-trained handwriting models (stage 7). They reuse the detector of an
    // installed general package and swap in their own recognizer.
    private data class HandwritingCandidate(
        val id: String,
        val displayName: String,
        val category: String,
        val version: String,
        val recName: String,
    )

    private val handwritingCandidates = listOf(
        HandwritingCandidate("stage4-hwdb2all-svtrlite", "自研中文手写 SVTR-Lite 0.2.1",
            "ChineseHandwriting", "0.2.1", "rec.onnx"),
        HandwritingCandidate("stage5-iam-en-svtrlite", "自研英文手写 SVTR-Lite 0.1.0",
            "EnglishHandwriting", "0.1.0", "rec.onnx"),
    )

    // Android light models first; Windows-only server models are intentionally not offered here.
    private val candidates = listOf(
        Candidate("ppocrv6-tiny-onnx", "PP-OCRv6 tiny", "General", "3.10.0",
            "PP-OCRv6_det_tiny.onnx", "PP-OCRv6_rec_tiny.onnx", Tier.Lite),
        Candidate("ppocrv6-small-onnx", "PP-OCRv6 small", "General", "3.10.0",
            "PP-OCRv6_det_small.onnx", "PP-OCRv6_rec_small.onnx", Tier.Standard),
        Candidate("ppocrv5-mobile-onnx", "PP-OCRv5 mobile", "General", "3.10.0",
            "ch_PP-OCRv5_det_mobile.onnx", "ch_PP-OCRv5_rec_mobile.onnx", Tier.Standard),
        Candidate("rapidocr-ppocrv4-onnx", "PP-OCRv4", "General", "1.4.4",
            "ch_PP-OCRv4_det_infer.onnx", "ch_PP-OCRv4_rec_infer.onnx", Tier.Standard),
    )

    /**
     * Execution provider preference. CPU is the safe default; NNAPI/XNNPACK are opt-in
     * because accelerator availability and accuracy must be verified per device.
     */
    @Volatile
    var preferredProvider: String = "cpu"

    /** When false, an unavailable provider fails instead of falling back to CPU. */
    @Volatile
    var allowCpuFallback: Boolean = true

    private fun modelDir(context: Context, c: Candidate): File =
        File(File(context.filesDir, "OCRProData"),
            "Models/${c.category}/${c.id}/${c.version}")

    fun installedModels(context: Context): List<ModelFiles> = candidates.mapNotNull { c ->
        val dir = modelDir(context, c)
        val det = File(dir, c.detName)
        val rec = File(dir, c.recName)
        if (det.isFile && rec.isFile) ModelFiles(c.id, c.displayName, det, rec) else null
    }

    fun tierOf(modelId: String): Tier? = candidates.firstOrNull { it.id == modelId }?.tier

    private fun handwritingDir(context: Context, c: HandwritingCandidate): File =
        File(File(context.filesDir, "OCRProData"),
            "Models/${c.category}/${c.id}/${c.version}")

    /** Handwriting models whose rec.onnx is installed (usable only with a detector present). */
    fun installedHandwritingModels(context: Context): List<ModelFiles> {
        val detector = installedModels(context).firstOrNull()?.det
        return handwritingCandidates.mapNotNull { c ->
            val rec = File(handwritingDir(context, c), c.recName)
            if (!rec.isFile || detector == null) null
            else ModelFiles(c.id, c.displayName, detector, rec)
        }
    }

    /**
     * Picks the active model. Order: user-selected model (if usable) -> installed model
     * for [tier] -> lightest installed general model. Rec-only handwriting models need an
     * installed general package for text detection.
     */
    fun activeModel(
        context: Context,
        tier: Tier = Tier.Lite,
        preferredId: String = AppPreferences(context).recognitionModelId,
    ): ModelFiles? {
        val general = installedModels(context)
        val supported = general.map { it.id }
        val handwriting = installedHandwritingModels(context)
        val picked = ModelSelection.pick(preferredId, supported, handwriting.map { it.id }) ?: return null
        if (ModelSelection.usesSharedDetector(picked, handwriting.map { it.id }.toSet())) {
            return handwriting.firstOrNull { it.id == picked }
        }
        return general.firstOrNull { it.id == picked }
            ?: general.firstOrNull { tierOf(it.id) == tier }
            ?: general.firstOrNull()
    }

    fun recognize(context: Context, imageFile: File): Result<String> =
        recognizeImages(context, listOf(imageFile), "OCR Pro")

    /** Progress snapshot reported after each page (stage 6 task page). */
    data class PageProgress(
        val donePages: Int,
        val failedPages: Int,
        val totalPages: Int,
        val currentPage: Int,
    )

    /**
     * Blocking; call from a background thread. Multiple images become a multi-page ODM.
     *
     * Pages are recognized one by one through the same native engine so the task screen
     * can show real per-page progress; a failed page is counted and skipped rather than
     * aborting the whole document. If every page fails the call fails with the last error
     * (never fabricates an empty document). [onProgress] is invoked from the calling thread
     * after each page; [shouldStop] is polled between pages for cooperative cancellation.
     */
    fun recognizeImages(
        context: Context,
        images: List<File>,
        title: String = "OCR Pro",
        onProgress: ((PageProgress) -> Unit)? = null,
        shouldStop: (() -> Boolean)? = null,
    ): Result<String> {
        if (images.isEmpty()) return Result.failure(EngineNotAvailableException("没有可识别的图片"))
        val model = activeModel(context) ?: return Result.failure(
            EngineNotAvailableException(
                "尚未安装可用的 OCR 模型：请到「模型」页下载并校验通用模型；" +
                    "自研手写模型需要搭配至少一个通用模型提供文字检测（原图已保存在本地，不会上传）。"
            )
        )
        val engine = NativeBridge.engineCreateOnnxEx(
            model.det.absolutePath, model.rec.absolutePath, 2, preferredProvider, allowCpuFallback
        )
        if (engine == 0L) {
            return Result.failure(
                EngineNotAvailableException("ONNX 引擎初始化失败（需打包 libonnxruntime.so）：" + NativeBridge.lastError())
            )
        }
        try {
            val mergedPages = org.json.JSONArray()
            var failed = 0
            var lastError = ""
            var firstEngineInfo: org.json.JSONObject? = null
            var firstPageMeta: org.json.JSONObject? = null
            for ((index, image) in images.withIndex()) {
                if (shouldStop?.invoke() == true) {
                    return Result.failure(EngineNotAvailableException("识别任务已取消"))
                }
                val document = NativeBridge.engineProcessImages(engine, arrayOf(image.absolutePath), title)
                if (document == 0L) {
                    failed++
                    lastError = NativeBridge.lastError()
                    onProgress?.invoke(PageProgress(index + 1, failed, images.size, index + 1))
                    continue
                }
                try {
                    val json = NativeBridge.documentToJson(document, 2)
                    if (json == null) {
                        failed++
                        lastError = "ODM 序列化失败"
                    } else {
                        val single = org.json.JSONObject(json)
                        if (firstEngineInfo == null) firstEngineInfo = single.optJSONObject("engine_info")
                        if (firstPageMeta == null) firstPageMeta = single.optJSONObject("metadata")
                        val pages = single.optJSONArray("pages")
                        if (pages != null) {
                            for (p in 0 until pages.length()) {
                                val page = pages.getJSONObject(p)
                                val globalIndex = mergedPages.length()
                                page.put("index", globalIndex)
                                val nodes = page.optJSONArray("ocr_results")
                                if (nodes != null) {
                                    for (n in 0 until nodes.length()) {
                                        nodes.getJSONObject(n).put("page_index", globalIndex)
                                    }
                                }
                                mergedPages.put(page)
                            }
                        }
                    }
                } finally {
                    NativeBridge.destroy(document)
                }
                onProgress?.invoke(PageProgress(index + 1, failed, images.size, index + 1))
            }
            if (mergedPages.length() == 0) {
                return Result.failure(
                    EngineNotAvailableException("识别失败：" + (lastError.ifBlank { "所有页面均无法识别" }))
                )
            }
            val root = org.json.JSONObject()
            root.put("odm_version", "1.1.0")
            val metadata = firstPageMeta ?: org.json.JSONObject()
            metadata.put("title", title)
            root.put("metadata", metadata)
            root.put("pages", mergedPages)
            if (firstEngineInfo != null) root.put("engine_info", firstEngineInfo)
            root.put("failed_pages", failed)
            return Result.success(root.toString(2))
        } finally {
            NativeBridge.engineDestroy(engine)
        }
    }
}
