#include "docx/docx_exporter.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "confidence/calibration.hpp"
#include "exporter/zip_writer.hpp"

namespace ocrpro::exporter {

namespace {

std::string xml_escape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&apos;"; break;
      default: out.push_back(c); break;
    }
  }
  return out;
}

std::string xml_text_runs(const std::string& text) {
  // Split on newlines; emit <w:br/> between segments, tabs as <w:tab/>.
  std::string out;
  std::string segment;
  auto flush_segment = [&]() {
    if (!segment.empty()) {
      out += "<w:t xml:space=\"preserve\">" + xml_escape(segment) + "</w:t>";
      segment.clear();
    }
  };
  for (char c : text) {
    if (c == '\n') {
      flush_segment();
      out += "<w:br/>";
    } else if (c == '\t') {
      flush_segment();
      out += "<w:tab/>";
    } else {
      segment.push_back(c);
    }
  }
  flush_segment();
  return out;
}

struct RunContext {
  bool preserve_layout = false;
  bool include_review_highlights = false;
  int num_id = 0;
  int ilvl = 0;
  std::string pstyle = "Normal";
  bool centered = false;
};

std::string build_run_props(const odm::TextNode& node, bool include_review_highlights) {
  std::string props;
  if (node.bold) props += "<w:b/>";
  if (node.italic) props += "<w:i/>";
  if (node.strikethrough) props += "<w:strike/>";
  const bool review = confidence::should_highlight_for_review(node, include_review_highlights);
  // Real highlighter marks on paper are preserved; confidence marks only on request.
  if (node.original_highlighter || review) {
    props += "<w:highlight w:val=\"yellow\"/>";
  }
  if (node.underline) props += "<w:u w:val=\"single\"/>";
  if (props.empty()) return {};
  return "<w:rPr>" + props + "</w:rPr>";
}

std::string build_paragraph_props(const RunContext& ctx, const Rect* frame) {
  std::string ppr;
  if (frame) {
    // 96 DPI pixels -> twips (1/20 pt); 1 px = 15 twips.
    const int x = static_cast<int>(std::lround(frame->x * 15.0));
    const int y = static_cast<int>(std::lround(frame->y * 15.0));
    const int w = std::max(100, static_cast<int>(std::lround(frame->w * 15.0)));
    const int h = std::max(100, static_cast<int>(std::lround(frame->h * 15.0)));
    ppr += "<w:framePr w:w=\"" + std::to_string(w) + "\" w:h=\"" + std::to_string(h) +
           "\" w:hAnchor=\"page\" w:vAnchor=\"page\" w:x=\"" + std::to_string(x) +
           "\" w:y=\"" + std::to_string(y) + "\" w:wrap=\"around\"/>";
  }
  if (ctx.pstyle != "Normal") ppr += "<w:pStyle w:val=\"" + ctx.pstyle + "\"/>";
  if (ctx.num_id > 0) {
    ppr += "<w:numPr><w:ilvl w:val=\"" + std::to_string(ctx.ilvl) + "\"/><w:numId w:val=\"" +
           std::to_string(ctx.num_id) + "\"/></w:numPr>";
  }
  if (ctx.centered) ppr += "<w:jc w:val=\"center\"/>";
  if (ppr.empty()) return {};
  return "<w:pPr>" + ppr + "</w:pPr>";
}

std::string join_block_text(const odm::Page& page, const odm::LayoutBlock& block) {
  std::string text;
  bool first = true;
  for (const auto& nid : block.node_ids) {
    const auto* node = page.find_node(nid);
    if (!node) continue;
    if (!first) text += "\n";
    text += node->text;
    first = false;
  }
  return text;
}

std::string paragraph_with_runs(const odm::Page& page, const odm::LayoutBlock& block,
                                const RunContext& ctx, bool include_review,
                                const Rect* frame = nullptr) {
  std::string xml = "<w:p>";
  xml += build_paragraph_props(ctx, frame);
  bool first = true;
  for (const auto& nid : block.node_ids) {
    const auto* node = page.find_node(nid);
    if (!node) continue;
    if (!first) xml += "<w:r><w:br/></w:r>";
    first = false;
    xml += "<w:r>" + build_run_props(*node, include_review) + xml_text_runs(node->text) + "</w:r>";
  }
  xml += "</w:p>";
  return xml;
}

std::string render_table(const odm::LayoutBlock& block) {
  std::string xml = "<w:tbl><w:tblPr><w:tblW w:w=\"0\" w:type=\"auto\"/>"
                    "<w:tblBorders>"
                    "<w:top w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "<w:left w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "<w:bottom w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "<w:right w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "<w:insideH w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "<w:insideV w:val=\"single\" w:sz=\"4\" w:color=\"999999\"/>"
                    "</w:tblBorders></w:tblPr>";
  for (const auto& row : block.table_cells) {
    xml += "<w:tr>";
    for (const auto& cell : row) {
      xml += "<w:tc><w:tcPr><w:tcW w:w=\"0\" w:type=\"auto\"/></w:tcPr><w:p>" +
             ("<w:r>" + xml_text_runs(cell) + "</w:r>") + "</w:p></w:tc>";
    }
    xml += "</w:tr>";
  }
  xml += "</w:tbl>";
  return xml;
}

std::string render_page(const odm::Page& page, const DocxExportOptions& options) {
  std::string xml;
  for (const auto& block : page.blocks) {
    Rect frame_rect = block.bbox;
    const Rect* frame = options.preserve_layout ? &frame_rect : nullptr;
    switch (block.type) {
      case odm::BlockType::Heading: {
        RunContext ctx;
        ctx.pstyle = "Heading" + std::to_string(std::clamp(block.level <= 0 ? 1 : block.level, 1, 6));
        if (options.preserve_layout) ctx.pstyle = "Normal";
        xml += paragraph_with_runs(page, block, ctx, options.include_review_highlights, frame);
        break;
      }
      case odm::BlockType::Paragraph: {
        RunContext ctx;
        ctx.pstyle = "Normal";
        xml += paragraph_with_runs(page, block, ctx, options.include_review_highlights, frame);
        break;
      }
      case odm::BlockType::Annotation: {
        RunContext ctx;
        ctx.pstyle = "Annotation";
        xml += paragraph_with_runs(page, block, ctx, options.include_review_highlights, frame);
        break;
      }
      case odm::BlockType::Formula: {
        std::string text = block.formula_latex.empty() ? join_block_text(page, block) : block.formula_latex;
        RunContext ctx;
        ctx.pstyle = "Formula";
        ctx.centered = !options.preserve_layout;
        std::string body = block.unrecognized
                               ? std::string("[\u516c\u5f0f\u672a\u8bc6\u522b\uff0c\u8bf7\u6838\u5bf9\u539f\u56fe]")
                               : text;
        xml += "<w:p>" + build_paragraph_props(ctx, frame) + "<w:r>";
        if (block.unrecognized) {
          xml += "<w:rPr><w:highlight w:val=\"yellow\"/></w:rPr>";
        }
        xml += xml_text_runs(body) + "</w:r></w:p>";
        break;
      }
      case odm::BlockType::List: {
        if (options.preserve_layout) {
          RunContext ctx;
          ctx.pstyle = "Normal";
          xml += paragraph_with_runs(page, block, ctx, options.include_review_highlights, frame);
        } else {
          for (const auto& nid : block.node_ids) {
            const auto* node = page.find_node(nid);
            if (!node) continue;
            RunContext ctx;
            ctx.pstyle = "ListParagraph";
            ctx.num_id = node->ordered_list ? 2 : 1;
            ctx.ilvl = std::clamp(node->list_level, 0, 8);
            xml += "<w:p>" + build_paragraph_props(ctx, nullptr) + "<w:r>" +
                   build_run_props(*node, options.include_review_highlights) +
                   xml_text_runs(node->text) + "</w:r></w:p>";
          }
        }
        break;
      }
      case odm::BlockType::Table: {
        if (!block.table_cells.empty()) {
          xml += render_table(block);
        } else {
          RunContext ctx;
          ctx.pstyle = "Normal";
          xml += paragraph_with_runs(page, block, ctx, options.include_review_highlights, frame);
        }
        break;
      }
      case odm::BlockType::Image: {
        xml += "<w:p><w:pPr><w:pStyle w:val=\"Normal\"/></w:pPr><w:r><w:t xml:space=\"preserve\">"
               "[\u56fe\u50cf\u533a\u57df]</w:t></w:r></w:p>";
        break;
      }
    }
  }
  return xml;
}

std::string build_document_xml_impl(const odm::Document& doc, const DocxExportOptions& options) {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
      "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
      "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><w:body>";
  for (size_t i = 0; i < doc.pages.size(); ++i) {
    if (i > 0) {
      xml += "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>";
    }
    xml += render_page(doc.pages[i], options);
  }
  xml += "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/>"
         "<w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" "
         "w:header=\"708\" w:footer=\"708\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>";
  return xml;
}

std::string numbering_level_xml(int lvl, bool bullet) {
  std::string xml = "<w:lvl w:ilvl=\"" + std::to_string(lvl) + "\"><w:start w:val=\"1\"/>";
  xml += bullet ? "<w:numFmt w:val=\"bullet\"/><w:lvlText w:val=\"\u2022\"/>"
                : "<w:numFmt w:val=\"decimal\"/><w:lvlText w:val=\"%1.\"/>";
  xml += "<w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"" +
         std::to_string(720 + lvl * 360) + "\" w:hanging=\"360\"/></w:pPr>";
  if (bullet) xml += "<w:rPr><w:rFonts w:ascii=\"Symbol\" w:hAnsi=\"Symbol\"/></w:rPr>";
  xml += "</w:lvl>";
  return xml;
}

std::string build_numbering_xml() {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
      "<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";
  xml += "<w:abstractNum w:abstractNumId=\"0\">";
  for (int lvl = 0; lvl < 9; ++lvl) xml += numbering_level_xml(lvl, true);
  xml += "</w:abstractNum>";
  xml += "<w:abstractNum w:abstractNumId=\"1\">";
  for (int lvl = 0; lvl < 9; ++lvl) xml += numbering_level_xml(lvl, false);
  xml += "</w:abstractNum>";
  xml += "<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>";
  xml += "<w:num w:numId=\"2\"><w:abstractNumId w:val=\"1\"/></w:num>";
  xml += "</w:numbering>";
  return xml;
}

std::string build_styles_xml() {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
      "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
      "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" "
      "w:eastAsia=\"SimSun\"/><w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/></w:rPr></w:rPrDefault>"
      "<w:pPrDefault><w:pPr><w:spacing w:after=\"120\" w:line=\"320\" w:lineRule=\"auto\"/>"
      "</w:pPr></w:pPrDefault></w:docDefaults>"
      "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/>"
      "</w:style>";
  for (int level = 1; level <= 6; ++level) {
    xml += "<w:style w:type=\"paragraph\" w:styleId=\"Heading" + std::to_string(level) +
           "\"><w:name w:val=\"heading " + std::to_string(level) +
           "\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
           "<w:pPr><w:outlineLvl w:val=\"" + std::to_string(level - 1) +
           "\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"" + std::to_string(36 - level * 3) +
           "\"/></w:rPr></w:style>";
  }
  xml +=
      "<w:style w:type=\"paragraph\" w:styleId=\"ListParagraph\"><w:name w:val=\"List Paragraph\"/>"
      "<w:basedOn w:val=\"Normal\"/><w:pPr><w:ind w:left=\"720\"/></w:pPr></w:style>"
      "<w:style w:type=\"paragraph\" w:styleId=\"Formula\"><w:name w:val=\"Formula\"/>"
      "<w:basedOn w:val=\"Normal\"/><w:rPr><w:rFonts w:ascii=\"Cambria Math\" "
      "w:hAnsi=\"Cambria Math\"/></w:rPr></w:style>"
      "<w:style w:type=\"paragraph\" w:styleId=\"Annotation\"><w:name w:val=\"Annotation\"/>"
      "<w:basedOn w:val=\"Normal\"/><w:rPr><w:i/><w:color w:val=\"666666\"/></w:rPr></w:style>"
      "</w:styles>";
  return xml;
}

}  // namespace

std::string build_document_xml(const odm::Document& doc, const DocxExportOptions& options) {
  return build_document_xml_impl(doc, options);
}

std::vector<uint8_t> build_docx(const odm::Document& doc, const DocxExportOptions& options) {
  ZipWriter zip;
  zip.add_file("[Content_Types].xml",
               "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
               "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
               "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
               "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
               "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
               "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
               "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>"
               "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
               "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
               "</Types>");
  zip.add_file("_rels/.rels",
               "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
               "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
               "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
               "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
               "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" Target=\"docProps/app.xml\"/>"
               "</Relationships>");
  zip.add_file("word/document.xml", build_document_xml_impl(doc, options));
  zip.add_file("word/styles.xml", build_styles_xml());
  zip.add_file("word/numbering.xml", build_numbering_xml());
  zip.add_file("word/_rels/document.xml.rels",
               "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
               "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
               "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
               "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Target=\"numbering.xml\"/>"
               "</Relationships>");
  zip.add_file("docProps/core.xml",
               "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
               "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
               "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" "
               "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
               "<dc:title>" + xml_escape(doc.metadata.title) + "</dc:title>"
               "<dc:creator>OCR Pro</dc:creator>"
               "<cp:lastModifiedBy>OCR Pro</cp:lastModifiedBy>"
               "<dcterms:created xsi:type=\"dcterms:W3CDTF\">2026-01-01T00:00:00Z</dcterms:created>"
               "</cp:coreProperties>");
  zip.add_file("docProps/app.xml",
               "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
               "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
               "<Application>OCR Pro</Application></Properties>");
  return zip.finish();
}

ExportResult export_docx(const odm::Document& doc, const std::string& output_path,
                         const DocxExportOptions& options) {
  ExportResult result;
  result.output_path = output_path;
  if (doc.pages.empty()) {
    result.error = "document has no pages";
    return result;
  }
  try {
    const auto bytes = build_docx(doc, options);
    write_zip_file(output_path, bytes);
    result.bytes_written = bytes.size();
    result.ok = true;
  } catch (const std::exception& e) {
    result.error = e.what();
  }
  return result;
}

}  // namespace ocrpro::exporter
