package com.ocrpro.app.ui

/**
 * Pure stage-6 UI logic extracted for JVM unit tests (no Android framework types).
 */
object Stage6Logic {
    /**
     * Stable key for a page thumbnail in lazy lists. Identity = original image path +
     * page index; never the list position alone (plan §8.3: 禁止用页码索引作为唯一身份).
     */
    fun pageIdentityKey(pageIndex: Int, originalImage: String): String =
        "${pageIndex}|${originalImage.trim()}"

    /** Suggested SAF display name: adds the extension unless already present. */
    fun suggestedExportFileName(base: String, extension: String): String {
        val trimmed = base.trim().ifBlank { "OCR Pro" }
        val suffix = ".$extension"
        return if (trimmed.endsWith(suffix, ignoreCase = true)) trimmed else trimmed + suffix
    }

    /** True when a tap inside page-space falls in the node box (used by original-image mode). */
    fun hitTest(
        nodes: List<Pair<String, FloatArray>>, // id -> [x, y, w, h]
        pageX: Float,
        pageY: Float,
    ): String? {
        return nodes
            .filter { (_, b) -> b.size == 4 && pageX >= b[0] && pageX <= b[0] + b[2] && pageY >= b[1] && pageY <= b[1] + b[3] }
            .minByOrNull { (_, b) -> b[2] * b[3] }
            ?.first
    }

    /** Export sheet state rule: while exporting the sheet cannot be dismissed. */
    fun canDismissExportSheet(exporting: Boolean): Boolean = !exporting
}
