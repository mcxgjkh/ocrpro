using System.Text.Json;
using System.Text.Json.Serialization;

namespace OCRPro.Core.Models;

public sealed class OdmDocument
{
    [JsonPropertyName("odm_version")] public string OdmVersion { get; set; } = "1.0.0";
    [JsonPropertyName("metadata")] public OdmMetadata Metadata { get; set; } = new();
    [JsonPropertyName("pages")] public List<OdmPage> Pages { get; set; } = new();
    [JsonPropertyName("confidence_info")] public OdmConfidenceInfo ConfidenceInfo { get; set; } = new();
    [JsonPropertyName("edit_history")] public List<OdmEditRecord> EditHistory { get; set; } = new();
    [JsonPropertyName("export_settings")] public OdmExportSettings ExportSettings { get; set; } = new();
}

public sealed class OdmMetadata
{
    [JsonPropertyName("title")] public string Title { get; set; } = "";
    [JsonPropertyName("created_at")] public string CreatedAt { get; set; } = "";
    [JsonPropertyName("updated_at")] public string UpdatedAt { get; set; } = "";
    [JsonPropertyName("app_version")] public string AppVersion { get; set; } = "0.1.0";
    [JsonPropertyName("source_type")] public string SourceType { get; set; } = "image";
    [JsonPropertyName("source_name")] public string SourceName { get; set; } = "";
}

public sealed class OdmPage
{
    [JsonPropertyName("index")] public int Index { get; set; }
    [JsonPropertyName("original_image")] public string OriginalImage { get; set; } = "";
    [JsonPropertyName("processed_image")] public string ProcessedImage { get; set; } = "";
    [JsonPropertyName("width")] public double Width { get; set; }
    [JsonPropertyName("height")] public double Height { get; set; }
    [JsonPropertyName("layout_blocks")] public List<OdmLayoutBlock> LayoutBlocks { get; set; } = new();
    [JsonPropertyName("ocr_results")] public List<OdmTextNode> OcrResults { get; set; } = new();
}

public sealed class OdmLayoutBlock
{
    [JsonPropertyName("id")] public string Id { get; set; } = "";
    [JsonPropertyName("type")] public string Type { get; set; } = "paragraph";
    [JsonPropertyName("bbox")] public OdmRect Bbox { get; set; } = new();
    [JsonPropertyName("node_ids")] public List<string> NodeIds { get; set; } = new();
    [JsonPropertyName("level")] public int Level { get; set; }
    [JsonPropertyName("formula_latex")] public string FormulaLatex { get; set; } = "";
    [JsonPropertyName("unrecognized")] public bool Unrecognized { get; set; }
}

public sealed class OdmRect
{
    [JsonPropertyName("x")] public double X { get; set; }
    [JsonPropertyName("y")] public double Y { get; set; }
    [JsonPropertyName("w")] public double W { get; set; }
    [JsonPropertyName("h")] public double H { get; set; }
}

public sealed class OdmTextNode
{
    [JsonPropertyName("id")] public string Id { get; set; } = "";
    [JsonPropertyName("original_text")] public string OriginalText { get; set; } = "";
    [JsonPropertyName("text")] public string Text { get; set; } = "";
    [JsonPropertyName("confidence")] public double Confidence { get; set; }
    [JsonPropertyName("calibrated_confidence")] public double CalibratedConfidence { get; set; }
    [JsonPropertyName("confidence_level")] public string ConfidenceLevel { get; set; } = "high";
    [JsonPropertyName("kind")] public string Kind { get; set; } = "other";
    [JsonPropertyName("page_index")] public int PageIndex { get; set; }
    [JsonPropertyName("bbox")] public OdmRect Bbox { get; set; } = new();
    [JsonPropertyName("block_id")] public string BlockId { get; set; } = "";
    [JsonPropertyName("heading_level")] public int HeadingLevel { get; set; }
    [JsonPropertyName("list_level")] public int ListLevel { get; set; } = -1;
    [JsonPropertyName("ordered_list")] public bool OrderedList { get; set; }
    [JsonPropertyName("list_number")] public int ListNumber { get; set; }
    [JsonPropertyName("original_highlighter")] public bool OriginalHighlighter { get; set; }
    [JsonPropertyName("human_edited")] public bool HumanEdited { get; set; }
    [JsonPropertyName("confirmed")] public bool Confirmed { get; set; }
    [JsonPropertyName("needs_review")] public bool NeedsReview { get; set; }
    [JsonPropertyName("model_id")] public string ModelId { get; set; } = "";
    [JsonPropertyName("backend")] public string Backend { get; set; } = "";
}

public sealed class OdmConfidenceInfo
{
    [JsonPropertyName("calibrated")] public bool Calibrated { get; set; }
    [JsonPropertyName("calibrator_id")] public string CalibratorId { get; set; } = "";
    [JsonPropertyName("high_count")] public int HighCount { get; set; }
    [JsonPropertyName("medium_count")] public int MediumCount { get; set; }
    [JsonPropertyName("low_count")] public int LowCount { get; set; }
    [JsonPropertyName("very_low_count")] public int VeryLowCount { get; set; }
    [JsonPropertyName("review_count")] public int ReviewCount { get; set; }
}

public sealed class OdmEditRecord
{
    [JsonPropertyName("timestamp")] public string Timestamp { get; set; } = "";
    [JsonPropertyName("page_index")] public int PageIndex { get; set; }
    [JsonPropertyName("node_id")] public string NodeId { get; set; } = "";
    [JsonPropertyName("action")] public string Action { get; set; } = "";
    [JsonPropertyName("old_text")] public string OldText { get; set; } = "";
    [JsonPropertyName("new_text")] public string NewText { get; set; } = "";
}

public sealed class OdmExportSettings
{
    [JsonPropertyName("include_review_highlights")] public bool IncludeReviewHighlights { get; set; }
    [JsonPropertyName("preserve_layout")] public bool PreserveLayout { get; set; }
    [JsonPropertyName("formulas_as_objects")] public bool FormulasAsObjects { get; set; } = true;
    [JsonPropertyName("pdf_font_path")] public string PdfFontPath { get; set; } = "";
}

public static class OdmJson
{
    private static readonly JsonSerializerOptions Options = new()
    {
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
        Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    public static OdmDocument Parse(string json) =>
        JsonSerializer.Deserialize<OdmDocument>(json, Options) ?? new OdmDocument();

    public static string Serialize(OdmDocument doc) => JsonSerializer.Serialize(doc, Options);
}
