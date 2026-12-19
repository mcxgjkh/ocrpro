#include "docx/docx_exporter.hpp"

#include <fstream>
#include <iterator>
#include <string>

#include "formula/latex_omml.hpp"
#include "image/image.hpp"
#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::odm;
using namespace ocrpro::exporter;

namespace {

TextNode make_node(const std::string& id, const std::string& text, double x, double y, double w,
                   double h) {
  TextNode n;
  n.id = id;
  n.original_text = text;
  n.text = text;
  n.page_index = 0;
  n.bbox = {x, y, w, h};
  n.confidence = 0.95;
  return n;
}

Document build_rich_document() {
  Document doc;
  doc.metadata.title = "笔记 <N>&\"1\"";

  Page p;
  p.index = 0;
  p.nodes.push_back(make_node("n1", "一、牛顿运动定律", 50, 40, 300, 30));
  p.nodes[0].heading_level = 1;
  p.nodes.push_back(make_node("n2", "物体在不受外力时保持静止 & <匀速>。", 50, 90, 500, 24));
  p.nodes.push_back(make_node("n3", "- 第一条要点", 50, 130, 300, 24));
  p.nodes[2].list_level = 0;
  p.nodes.push_back(make_node("n4", "1. 第一定律", 50, 160, 200, 24));
  p.nodes[3].list_level = 1;
  p.nodes[3].ordered_list = true;
  p.nodes[3].list_number = 1;
  p.nodes.push_back(make_node("n5", "F = ma", 50, 200, 120, 26));
  p.nodes.push_back(make_node("n6", "真实荧光笔标记", 50, 240, 200, 24));
  p.nodes[5].original_highlighter = true;
  p.nodes.push_back(make_node("n7", "低置信度待复核", 50, 270, 200, 24));
  p.nodes[6].needs_review = true;
  p.nodes[6].confidence_level = ConfidenceLevel::Low;
  p.nodes.push_back(make_node("n8", "公式区域X", 50, 300, 150, 24));

  LayoutBlock h;
  h.id = "b1";
  h.type = BlockType::Heading;
  h.level = 1;
  h.bbox = p.nodes[0].bbox;
  h.node_ids = {"n1"};
  p.nodes[0].block_id = "b1";

  LayoutBlock para;
  para.id = "b2";
  para.type = BlockType::Paragraph;
  para.bbox = p.nodes[1].bbox;
  para.node_ids = {"n2"};
  p.nodes[1].block_id = "b2";

  LayoutBlock list;
  list.id = "b3";
  list.type = BlockType::List;
  list.bbox = {50, 130, 300, 54};
  list.node_ids = {"n3", "n4"};
  p.nodes[2].block_id = "b3";
  p.nodes[3].block_id = "b3";

  LayoutBlock formula;
  formula.id = "b4";
  formula.type = BlockType::Formula;
  formula.bbox = p.nodes[4].bbox;
  formula.node_ids = {"n5"};
  p.nodes[4].block_id = "b4";

  LayoutBlock formula_bad;
  formula_bad.id = "b5";
  formula_bad.type = BlockType::Formula;
  formula_bad.unrecognized = true;
  formula_bad.bbox = p.nodes[7].bbox;
  formula_bad.node_ids = {"n8"};
  p.nodes[7].block_id = "b5";

  LayoutBlock marked;
  marked.id = "b6";
  marked.type = BlockType::Paragraph;
  marked.bbox = {50, 240, 200, 54};
  marked.node_ids = {"n6", "n7"};
  p.nodes[5].block_id = "b6";
  p.nodes[6].block_id = "b6";

  LayoutBlock table;
  table.id = "b7";
  table.type = BlockType::Table;
  table.table_cells = {{"列1", "列2"}, {"a", "b"}};
  table.bbox = {50, 330, 200, 60};

  p.blocks = {h, para, list, formula, formula_bad, marked, table};
  doc.pages.push_back(p);

  Page p2;
  p2.index = 1;
  p2.nodes.push_back(make_node("m1", "第二页内容", 50, 50, 200, 24));
  p2.nodes[0].page_index = 1;
  LayoutBlock p2b;
  p2b.id = "b1";
  p2b.type = BlockType::Paragraph;
  p2b.bbox = p2.nodes[0].bbox;
  p2b.node_ids = {"m1"};
  p2.blocks = {p2b};
  doc.pages.push_back(p2);
  return doc;
}

int count_substring(const std::string& haystack, const std::string& needle) {
  int count = 0;
  size_t pos = 0;
  while ((pos = haystack.find(needle, pos)) != std::string::npos) {
    ++count;
    pos += needle.size();
  }
  return count;
}

}  // namespace

OCRPRO_TEST(docx_xml_structure_and_styles) {
  const Document doc = build_rich_document();
  const std::string xml = build_document_xml(doc, {});
  CHECK(xml.find("<w:document") != std::string::npos);
  CHECK(xml.find("w:pStyle w:val=\"Heading1\"") != std::string::npos);
  CHECK(xml.find("w:pStyle w:val=\"Formula\"") != std::string::npos);
  CHECK(xml.find("<w:numId w:val=\"1\"/>") != std::string::npos);  // bullet
  CHECK(xml.find("<w:numId w:val=\"2\"/>") != std::string::npos);  // ordered
  CHECK(xml.find("<w:ilvl w:val=\"1\"/>") != std::string::npos);   // nested list
  CHECK(xml.find("<w:tbl>") != std::string::npos);
  CHECK(xml.find("<w:br w:type=\"page\"/>") != std::string::npos);
  CHECK(xml.find("第二页内容") != std::string::npos);
  // Special characters are escaped.
  CHECK(xml.find("保持静止 &amp; &lt;匀速&gt;。") != std::string::npos);
  // Formulas keep their structure as editable text; unrecognized formulas are flagged,
  // never invented.
  CHECK(xml.find("F = ma") != std::string::npos);
  CHECK(xml.find("\u516c\u5f0f\u672a\u8bc6\u522b") != std::string::npos);
}

OCRPRO_TEST(docx_review_highlights_excluded_but_original_highlighter_kept) {
  const Document doc = build_rich_document();
  const std::string default_xml = build_document_xml(doc, {});
  // Yellow appears for the real highlighter mark and the unrecognized-formula warning;
  // the low-confidence review mark itself is dropped by default.
  CHECK_EQ(count_substring(default_xml, "<w:highlight w:val=\"yellow\"/>"), 2);
  CHECK(default_xml.find("真实荧光笔标记") != std::string::npos);
  CHECK(default_xml.find("低置信度待复核") != std::string::npos);

  DocxExportOptions with_review;
  with_review.include_review_highlights = true;
  const std::string review_xml = build_document_xml(doc, with_review);
  CHECK_EQ(count_substring(review_xml, "<w:highlight w:val=\"yellow\"/>"), 3);
}

OCRPRO_TEST(docx_preserve_layout_uses_page_frames) {
  const Document doc = build_rich_document();
  DocxExportOptions options;
  options.preserve_layout = true;
  const std::string xml = build_document_xml(doc, options);
  CHECK(xml.find("<w:framePr") != std::string::npos);
  // 50px * 15 twips = 750 twips.
  CHECK(xml.find("w:x=\"750\"") != std::string::npos);
  CHECK(xml.find("w:hAnchor=\"page\"") != std::string::npos);
}

OCRPRO_TEST(docx_archive_and_file_export) {
  const Document doc = build_rich_document();
  const auto bytes = build_docx(doc, {});
  REQUIRE(bytes.size() > 1000);
  CHECK_EQ(bytes[0], static_cast<uint8_t>('P'));
  CHECK_EQ(bytes[1], static_cast<uint8_t>('K'));
  CHECK_EQ(bytes[2], static_cast<uint8_t>(3));
  CHECK_EQ(bytes[3], static_cast<uint8_t>(4));

  const std::string path = ::ocrpro::test::temp_path("ocrpro_test_export.docx");
  const auto res = export_docx(doc, path, {});
  CHECK_MSG(res.ok, res.error);
  CHECK(res.bytes_written == bytes.size());

  Document empty;
  const auto bad = export_docx(empty, ::ocrpro::test::temp_path("ocrpro_test_empty.docx"), {});
  CHECK(!bad.ok);
  CHECK(!bad.error.empty());
}

OCRPRO_TEST(docx_image_block_embeds_cropped_png) {
  // Synthetic red page with a blue 60x40 region covered by an Image block.
  const std::string img_path = ::ocrpro::test::temp_path("ocrpro_test_docx_page.png");
  image::Image page_img(200, 120, 3, 200);
  for (int y = 30; y < 70; ++y) {
    for (int x = 50; x < 110; ++x) {
      uint8_t* p = page_img.pixel(x, y);
      p[0] = 10; p[1] = 20; p[2] = 220;
    }
  }
  image::save_png(img_path, page_img);

  Document doc;
  Page page;
  page.index = 0;
  page.original_image = img_path;
  page.width = 794;
  page.height = 1123;
  LayoutBlock image_block;
  image_block.id = "b1";
  image_block.type = BlockType::Image;
  image_block.bbox = {40, 20, 90, 70};  // clamped crop: x 40..130, y 20..90 -> 90x70
  page.blocks.push_back(image_block);
  doc.pages.push_back(page);

  const std::string xml = build_document_xml(doc, {});
  CHECK(xml.find("<w:drawing>") != std::string::npos);
  CHECK(xml.find("r:embed=\"rId3\"") != std::string::npos);
  CHECK(xml.find("<a:ext cx=\"857250\" cy=\"666750\"/>") != std::string::npos);  // 90x70 px EMU

  const auto bytes = build_docx(doc, {});
  const std::string path = ::ocrpro::test::temp_path("ocrpro_test_docx_image.docx");
  {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  std::ifstream in(path, std::ios::binary);
  std::string archive((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(archive.find("word/media/image1.png") != std::string::npos);
  CHECK(archive.find("word/_rels/document.xml.rels") != std::string::npos);

  // Missing original image falls back to the placeholder instead of fabricating content.
  page.original_image = img_path + ".missing";
  doc.pages[0] = page;
  const std::string fallback = build_document_xml(doc, {});
  CHECK(fallback.find("<w:drawing>") == std::string::npos);
  CHECK(fallback.find("\u56fe\u50cf\u533a\u57df") != std::string::npos);

  // embed_images=false disables embedding explicitly.
  DocxExportOptions no_images;
  no_images.embed_images = false;
  page.original_image = img_path;
  doc.pages[0] = page;
  CHECK(build_document_xml(doc, no_images).find("<w:drawing>") == std::string::npos);
}

OCRPRO_TEST(docx_preserve_layout_calibrates_page_coordinates) {
  // A4 page at 96 DPI (794x1123) maps into A4 printable area (1 inch margins).
  Document doc = build_rich_document();
  doc.pages[0].width = 794.0;
  doc.pages[0].height = 1123.0;
  doc.pages[1].width = 794.0;
  doc.pages[1].height = 1123.0;
  DocxExportOptions options;
  options.preserve_layout = true;
  const std::string xml = build_document_xml(doc, options);
  // Node n1 bbox x=50,y=40: x -> 1440 + 50*9026/794 = 2008; y -> 1440 + 40*13958/1123 = 1937.
  CHECK(xml.find("w:x=\"2008\"") != std::string::npos);
  CHECK(xml.find("w:y=\"1937\"") != std::string::npos);
  // No frame may exceed the printable bottom-right corner.
  CHECK(xml.find("w:x=\"750\"") == std::string::npos);
}

OCRPRO_TEST(latex_to_omml_common_structures) {
  using exporter::latex_to_omml;
  const std::string frac = latex_to_omml("\\frac{a+b}{c}");
  CHECK(frac.find("<m:oMath>") == 0);
  CHECK(frac.find("<m:f><m:num>") != std::string::npos);
  CHECK(frac.find("<m:den>") != std::string::npos);
  CHECK(frac.find("a+b") != std::string::npos);

  const std::string scripts = latex_to_omml("x^2 + y_1 + z_i^2");
  CHECK(scripts.find("<m:sSup>") != std::string::npos);
  CHECK(scripts.find("<m:sSub>") != std::string::npos);
  CHECK(scripts.find("<m:sSubSup>") != std::string::npos);

  const std::string roots = latex_to_omml("\\sqrt{x+1} + \\sqrt[3]{y}");
  CHECK(roots.find("<m:degHide m:val=\"1\"/>") != std::string::npos);
  CHECK(roots.find("<m:deg>") != std::string::npos);
  CHECK(roots.find("<m:deg><m:r><m:t xml:space=\"preserve\">3</m:t>") != std::string::npos);

  const std::string symbols = latex_to_omml("\\alpha \\le \\beta \\cdot \\infty");
  CHECK(symbols.find("\u03b1") != std::string::npos);
  CHECK(symbols.find("\u2264") != std::string::npos);
  CHECK(symbols.find("\u221e") != std::string::npos);

  const std::string nested = latex_to_omml("\\frac{\\sqrt{x^2}}{\\text{total}}");
  CHECK(nested.find("<m:nor/>") != std::string::npos);

  // Unsupported / malformed input must fail instead of emitting invented math.
  CHECK(latex_to_omml("\\begin{tikzpicture}a\\end{tikzpicture}").empty());
  CHECK(latex_to_omml("\\frac{a}{b").empty());
  CHECK(latex_to_omml("x^").empty());
  CHECK(latex_to_omml("").empty());
}

OCRPRO_TEST(docx_formula_latex_renders_as_omml_and_falls_back_safely) {
  Document doc;
  Page p;
  p.index = 0;
  LayoutBlock b;
  b.id = "b1";
  b.type = BlockType::Formula;
  b.bbox = {10, 10, 100, 30};
  b.formula_latex = "\\frac{F}{m}";
  p.blocks.push_back(b);
  doc.pages.push_back(p);
  const std::string xml = build_document_xml(doc, {});
  CHECK(xml.find("<m:oMathPara>") != std::string::npos);
  CHECK(xml.find("<m:f><m:num>") != std::string::npos);
  CHECK(xml.find("xmlns:m=\"http://schemas.openxmlformats.org/officeDocument/2006/math\"") != std::string::npos);

  // Unsupported LaTeX stays visible as text, never silently dropped.
  doc.pages[0].blocks[0].formula_latex = "\\begin{tikzpicture}a\\end{tikzpicture}";
  const std::string fallback = build_document_xml(doc, {});
  CHECK(fallback.find("<m:oMathPara>") == std::string::npos);
  CHECK(fallback.find("tikzpicture") != std::string::npos);

  // Unrecognized formulas stay highlighted and are never converted to OMML.
  doc.pages[0].blocks[0].unrecognized = true;
  doc.pages[0].blocks[0].formula_latex = "\\frac{a}{b}";
  const std::string flagged = build_document_xml(doc, {});
  CHECK(flagged.find("<m:oMathPara>") == std::string::npos);
  CHECK(flagged.find("\u516c\u5f0f\u672a\u8bc6\u522b") != std::string::npos);
}

OCRPRO_TEST(latex_to_omml_environments_accents_and_style_commands) {
  using exporter::latex_to_omml;
  const std::string aligned = latex_to_omml("\\begin{aligned} a &= b \\\\ c &= d \\end{aligned}");
  CHECK(aligned.find("<m:eqArr>") != std::string::npos);
  CHECK(aligned.find("<m:num>") == std::string::npos);
  CHECK(aligned.find(">a</m:t>") != std::string::npos);
  CHECK(aligned.find("=d</m:t>") != std::string::npos);

  const std::string cases = latex_to_omml("\\begin{cases} x & x>0 \\\\ -x & x\\le 0 \\end{cases}");
  CHECK(cases.find("<m:eqArr>") != std::string::npos);
  CHECK(cases.find("<m:d>") != std::string::npos);
  CHECK(cases.find("\u2264") != std::string::npos);

  const std::string accents = latex_to_omml("\\displaystyle \\dot{x} + \\hat{y} + \\mathcal{F} + \\ell");
  CHECK(accents.find("<m:acc>") != std::string::npos);
  CHECK(accents.find("\u02d9") != std::string::npos);
  CHECK(accents.find("\u2113") != std::string::npos);
  CHECK(accents.find("<m:nor/>") == std::string::npos);
  CHECK(latex_to_omml("\\begin{unknownenv} a \\end{unknownenv}").empty());
}
