package com.ocrpro.app.data

/**
 * Pure model-selection rules (stage 7, JVM-testable).
 *
 * General packages bundle a detector and recognizer. Self-trained handwriting models
 * are recognition-only: they reuse the detector from an installed general package,
 * so they are only usable when at least one general package is installed.
 */
object ModelSelection {
    const val AUTO = "auto"

    /**
     * Picks the active model id.
     *
     * @param preferredId user selection, or [AUTO]
     * @param installedGeneralIds installed general package ids, lightest first
     * @param installedHandwritingIds installed rec-only handwriting model ids
     * @return the id to run, or null when no usable model exists
     */
    fun pick(
        preferredId: String,
        installedGeneralIds: List<String>,
        installedHandwritingIds: List<String>,
    ): String? {
        if (preferredId.isNotBlank() && preferredId != AUTO) {
            if (preferredId in installedHandwritingIds) {
                // Handwriting rec needs a general detector; unusable without one.
                return if (installedHandwritingIds.isNotEmpty() && installedGeneralIds.isNotEmpty()) preferredId else null
            }
            if (preferredId in installedGeneralIds) return preferredId
        }
        return installedGeneralIds.firstOrNull()
    }

    /** True when [modelId] is a recognition-only handwriting model. */
    fun usesSharedDetector(modelId: String, handwritingIds: Set<String>): Boolean = modelId in handwritingIds
}
