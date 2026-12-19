package com.ocrpro.app.data

import org.json.JSONArray
import org.json.JSONObject

data class OcrNode(
    val id: String,
    val pageIndex: Int,
    var text: String,
    val originalText: String,
    val confidence: Double,
    val needsReview: Boolean,
    val originalHighlighter: Boolean,
    val x: Double,
    val y: Double,
    val w: Double,
    val h: Double,
)

data class OcrPage(
    val index: Int,
    val width: Double,
    val height: Double,
    val originalImage: String,
    val nodes: MutableList<OcrNode>,
)

data class ParsedDocument(
    val title: String,
    val pages: List<OcrPage>,
) {
    val reviewCount: Int get() = pages.sumOf { p -> p.nodes.count { it.needsReview } }
}

object OdmParser {
    fun parse(json: String): ParsedDocument {
        val root = JSONObject(json)
        val title = root.optJSONObject("metadata")?.optString("title").orEmpty()
        val pages = mutableListOf<OcrPage>()
        val pagesArray = root.optJSONArray("pages") ?: JSONArray()
        for (i in 0 until pagesArray.length()) {
            val pageObj = pagesArray.getJSONObject(i)
            val nodes = mutableListOf<OcrNode>()
            val results = pageObj.optJSONArray("ocr_results") ?: JSONArray()
            for (j in 0 until results.length()) {
                val n = results.getJSONObject(j)
                val bbox = n.optJSONObject("bbox") ?: JSONObject()
                nodes.add(
                    OcrNode(
                        id = n.optString("id"),
                        pageIndex = n.optInt("page_index", i),
                        text = n.optString("text"),
                        originalText = n.optString("original_text"),
                        confidence = n.optDouble("confidence", 0.0),
                        needsReview = n.optBoolean("needs_review", false),
                        originalHighlighter = n.optBoolean("original_highlighter", false),
                        x = bbox.optDouble("x", 0.0),
                        y = bbox.optDouble("y", 0.0),
                        w = bbox.optDouble("w", 0.0),
                        h = bbox.optDouble("h", 0.0),
                    )
                )
            }
            pages.add(
                OcrPage(
                    index = pageObj.optInt("index", i),
                    width = pageObj.optDouble("width", 0.0),
                    height = pageObj.optDouble("height", 0.0),
                    originalImage = pageObj.optString("original_image", ""),
                    nodes = nodes,
                )
            )
        }
        return ParsedDocument(title, pages)
    }
}
