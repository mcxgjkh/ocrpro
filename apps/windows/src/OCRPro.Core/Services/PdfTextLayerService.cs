using System.Text;
using System.Text.Json.Nodes;
using OCRPro.Core.Native;

namespace OCRPro.Core.Services;

/// <summary>
/// Fast path for digital PDFs: extracts the native text layer with the shared C++ parser
/// (no rendering, no OCR). Returns null for scanned PDFs so callers fall back to rendering.
/// </summary>
public static class PdfTextLayerService
{
    public static string? TryExtract(string pdfPath)
    {
        if (string.IsNullOrWhiteSpace(pdfPath) || !File.Exists(pdfPath)) return null;
        var ptr = NativeMethods.ocrpro_pdf_extract_text(pdfPath);
        if (ptr == IntPtr.Zero) return null;
        var text = NativeMethods.PtrToUtf8AndFree(ptr);
        return string.IsNullOrWhiteSpace(text) ? null : text;
    }
}

/// <summary>
/// Builds a minimal ODM JSON for a native-text PDF: one page per form-feed separated
/// section, each with one paragraph node spanning an A4 printable box. No layout
/// reconstruction is attempted on this fast path.
/// </summary>
public static class TextLayerDocumentBuilder
{
    private const double A4Width = 595.0;
    private const double A4Height = 842.0;

    public static string Build(string title, string nativeText, string sourceName)
    {
        var pagesArray = new JsonArray();
        var sections = nativeText.Split('\f')
            .Select(s => s.Trim('\n', '\r'))
            .Where(s => !string.IsNullOrWhiteSpace(s))
            .ToList();
        for (int i = 0; i < sections.Count; i++)
        {
            var text = sections[i];
            var nodeId = $"p{i}_n1";
            var blockId = "b1";
            JsonObject MakeBbox() => new()
            {
                ["x"] = 40.0, ["y"] = 40.0, ["w"] = A4Width - 80.0, ["h"] = A4Height - 80.0,
            };
            var node = new JsonObject
            {
                ["id"] = nodeId,
                ["original_text"] = text,
                ["text"] = text,
                ["confidence"] = 1.0,
                ["calibrated_confidence"] = 1.0,
                ["confidence_level"] = "high",
                ["kind"] = "other",
                ["page_index"] = i,
                ["bbox"] = MakeBbox(),
                ["quad"] = new JsonArray(),
                ["block_id"] = blockId,
                ["heading_level"] = 0,
                ["list_level"] = -1,
                ["ordered_list"] = false,
                ["list_number"] = 0,
                ["style"] = new JsonObject
                {
                    ["bold"] = false, ["italic"] = false, ["underline"] = false, ["strikethrough"] = false,
                },
                ["original_highlighter"] = false,
                ["human_edited"] = false,
                ["confirmed"] = false,
                ["needs_review"] = false,
                ["model_id"] = "pdf-native-text",
                ["backend"] = "pdf_text_layer",
            };
            var block = new JsonObject
            {
                ["id"] = blockId,
                ["type"] = "paragraph",
                ["bbox"] = MakeBbox(),
                ["node_ids"] = new JsonArray(nodeId),
                ["level"] = 0,
                ["formula_latex"] = "",
                ["unrecognized"] = false,
                ["table_cells"] = new JsonArray(),
            };
            var coord = new JsonObject
            {
                ["original_to_processed"] = new JsonObject
                {
                    ["a"] = 1.0, ["b"] = 0.0, ["c"] = 0.0, ["d"] = 1.0, ["e"] = 0.0, ["f"] = 0.0,
                },
                ["processed_to_original"] = new JsonObject
                {
                    ["a"] = 1.0, ["b"] = 0.0, ["c"] = 0.0, ["d"] = 1.0, ["e"] = 0.0, ["f"] = 0.0,
                },
                ["original_width"] = (int)A4Width, ["original_height"] = (int)A4Height,
                ["processed_width"] = (int)A4Width, ["processed_height"] = (int)A4Height,
            };
            pagesArray.Add(new JsonObject
            {
                ["index"] = i,
                ["original_image"] = "",
                ["processed_image"] = "",
                ["width"] = A4Width,
                ["height"] = A4Height,
                ["coordinate_map"] = coord,
                ["layout_blocks"] = new JsonArray(block),
                ["ocr_results"] = new JsonArray(node),
            });
        }
        var root = new JsonObject
        {
            ["odm_version"] = "1.0.0",
            ["metadata"] = new JsonObject
            {
                ["title"] = string.IsNullOrWhiteSpace(title) ? "PDF" : title,
                ["created_at"] = "2026-01-01T00:00:00Z",
                ["updated_at"] = "2026-01-01T00:00:00Z",
                ["app_version"] = "0.2.0",
                ["source_type"] = "pdf_text",
                ["source_name"] = sourceName,
            },
            ["pages"] = pagesArray,
            ["confidence_info"] = new JsonObject
            {
                ["calibrated"] = false, ["calibrator_id"] = "",
                ["high_count"] = sections.Count, ["medium_count"] = 0, ["low_count"] = 0,
                ["very_low_count"] = 0, ["review_count"] = 0,
            },
            ["edit_history"] = new JsonArray(),
            ["export_settings"] = new JsonObject
            {
                ["include_review_highlights"] = false, ["preserve_layout"] = false,
                ["formulas_as_objects"] = true, ["pdf_font_path"] = "",
            },
        };
        return root.ToJsonString(new System.Text.Json.JsonSerializerOptions { WriteIndented = true });
    }
}
