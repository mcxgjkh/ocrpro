package com.ocrpro.app.data

import org.json.JSONArray
import org.json.JSONObject

/**
 * Builds a minimal ODM document from a PDF's native text layer (extracted by the native
 * parser). Page geometry is a plain A4 placeholder and each page holds one paragraph node
 * spanning the printable area: this path is a fast text-only route for digital PDFs,
 * not a layout reconstruction, so users needing layout fidelity should render+OCR.
 */
object TextLayerDocument {
    private const val A4_WIDTH = 595.0
    private const val A4_HEIGHT = 842.0

    fun build(title: String, nativeText: String, sourceName: String): String {
        val pages = nativeText.split('\u000c').map { it.trim('\n', '\r') }.filter { it.isNotEmpty() }
        val now = "2026-01-01T00:00:00Z"
        val root = JSONObject()
        root.put("odm_version", "1.0.0")
        root.put("metadata", JSONObject().apply {
            put("title", title.ifBlank { "PDF" })
            put("created_at", now)
            put("updated_at", now)
            put("app_version", "0.2.0")
            put("source_type", "pdf_text")
            put("source_name", sourceName)
        })
        val pagesArray = JSONArray()
        var totalNodes = 0
        pages.forEachIndexed { pageIndex, text ->
            val nodeId = "p${pageIndex}_n1"
            val blockId = "b1"
            val bbox = JSONObject().apply {
                put("x", 40.0); put("y", 40.0); put("w", A4_WIDTH - 80.0); put("h", A4_HEIGHT - 80.0)
            }
            val node = JSONObject().apply {
                put("id", nodeId)
                put("original_text", text)
                put("text", text)
                put("confidence", 1.0)
                put("calibrated_confidence", 1.0)
                put("confidence_level", "high")
                put("kind", "other")
                put("page_index", pageIndex)
                put("bbox", bbox)
                put("quad", JSONArray())
                put("block_id", blockId)
                put("heading_level", 0)
                put("list_level", -1)
                put("ordered_list", false)
                put("list_number", 0)
                put("style", JSONObject().apply {
                    put("bold", false); put("italic", false); put("underline", false); put("strikethrough", false)
                })
                put("original_highlighter", false)
                put("human_edited", false)
                put("confirmed", false)
                put("needs_review", false)
                put("model_id", "pdf-native-text")
                put("backend", "pdf_text_layer")
            }
            val block = JSONObject().apply {
                put("id", blockId)
                put("type", "paragraph")
                put("bbox", bbox)
                put("node_ids", JSONArray().put(nodeId))
                put("level", 0)
                put("formula_latex", "")
                put("unrecognized", false)
                put("table_cells", JSONArray())
            }
            val page = JSONObject().apply {
                put("index", pageIndex)
                put("original_image", "")
                put("processed_image", "")
                put("width", A4_WIDTH)
                put("height", A4_HEIGHT)
                put("coordinate_map", JSONObject().apply {
                    put("original_to_processed", JSONObject().apply {
                        put("a", 1.0); put("b", 0.0); put("c", 0.0); put("d", 1.0); put("e", 0.0); put("f", 0.0)
                    })
                    put("processed_to_original", JSONObject().apply {
                        put("a", 1.0); put("b", 0.0); put("c", 0.0); put("d", 1.0); put("e", 0.0); put("f", 0.0)
                    })
                    put("original_width", A4_WIDTH.toInt()); put("original_height", A4_HEIGHT.toInt())
                    put("processed_width", A4_WIDTH.toInt()); put("processed_height", A4_HEIGHT.toInt())
                })
                put("layout_blocks", JSONArray().put(block))
                put("ocr_results", JSONArray().put(node))
            }
            pagesArray.put(page)
            totalNodes++
        }
        root.put("pages", pagesArray)
        root.put("confidence_info", JSONObject().apply {
            put("calibrated", false); put("calibrator_id", "")
            put("high_count", totalNodes); put("medium_count", 0); put("low_count", 0)
            put("very_low_count", 0); put("review_count", 0)
        })
        root.put("edit_history", JSONArray())
        root.put("export_settings", JSONObject().apply {
            put("include_review_highlights", false); put("preserve_layout", false)
            put("formulas_as_objects", true); put("pdf_font_path", "")
        })
        return root.toString(2)
    }
}
