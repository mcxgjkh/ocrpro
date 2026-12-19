#include "pdf/pdf_exporter.hpp"
#include "pdf_text/pdf_text_extractor.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

#include "pdf/ttf_font.hpp"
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
  n.bbox = {x, y, w, h};
  n.confidence = 0.95;
  return n;
}

Document build_pdf_document() {
  Document doc;
  doc.metadata.title = "PDF 测试";
  Page p;
  p.index = 0;
  p.width = 800;
  p.height = 1000;
  p.nodes.push_back(make_node("n1", "一、牛顿运动定律", 50, 50, 300, 32));
  p.nodes[0].heading_level = 1;
  p.nodes.push_back(make_node("n2", "物体在不受外力时保持静止。", 50, 110, 500, 24));
  p.nodes.push_back(make_node("n3", "第一条要点", 50, 150, 200, 24));
  p.nodes[2].list_level = 0;
  p.nodes.push_back(make_node("n4", "第二定律", 50, 180, 200, 24));
  p.nodes[3].list_level = 0;
  p.nodes[3].ordered_list = true;
  p.nodes[3].list_number = 2;
  p.nodes.push_back(make_node("n5", "F = ma", 50, 220, 120, 26));

  LayoutBlock h{"b1", BlockType::Heading, p.nodes[0].bbox, {"n1"}, 1, false, "", false, {}};
  LayoutBlock para{"b2", BlockType::Paragraph, p.nodes[1].bbox, {"n2"}, 0, false, "", false, {}};
  LayoutBlock list{"b3", BlockType::List, {50, 150, 200, 54}, {"n3", "n4"}, 0, false, "", false, {}};
  LayoutBlock formula{"b4", BlockType::Formula, p.nodes[4].bbox, {"n5"}, 0, false, "", false, {}};
  p.blocks = {h, para, list, formula};
  doc.pages.push_back(p);
  return doc;
}

image::Image make_background() {
  image::Image img(400, 300, 1, 245);
  for (int y = 40; y < 260; y += 50) {
    for (int x = 30; x < 360; ++x) {
      if ((x / 8) % 4 != 3) img.pixel(x, y)[0] = 30;
    }
  }
  return img;
}

}  // namespace

OCRPRO_TEST(pdf_text_export_contains_font_and_tounicode) {
  const Document doc = build_pdf_document();
  const auto bytes = build_pdf(doc, {});
  REQUIRE(bytes.size() > 500);
  const std::string text(bytes.begin(), bytes.end());
  CHECK(text.rfind("%PDF-1.7", 0) == 0);
  CHECK(text.find("/STSong-Light") != std::string::npos);
  CHECK(text.find("/ToUnicode") != std::string::npos);
  CHECK(text.find("/Subtype /Type0") != std::string::npos);
  CHECK(text.find("startxref") != std::string::npos);
  CHECK(text.find("%%EOF") != std::string::npos);

  const std::string path = ::ocrpro::test::temp_path("ocrpro_test_text.pdf");
  const auto res = export_pdf(doc, path, {});
  CHECK_MSG(res.ok, res.error);
  CHECK(res.bytes_written == bytes.size());
}

OCRPRO_TEST(pdf_fidelity_embeds_image_and_invisible_text) {
  const Document doc = build_pdf_document();
  PdfExportOptions options;
  options.fidelity = true;
  options.page_images = {make_background()};
  const auto bytes = build_pdf(doc, options);
  const std::string text(bytes.begin(), bytes.end());
  CHECK(text.find("/Subtype /Image") != std::string::npos);
  CHECK(text.find("/Im0 Do") != std::string::npos);
  CHECK(text.find("3 Tr") != std::string::npos);  // invisible text rendering mode
  CHECK(text.find("/MediaBox [0 0 300.00 225.00]") != std::string::npos);  // 400x300 px at 96dpi

  const std::string path = ::ocrpro::test::temp_path("ocrpro_test_fidelity.pdf");
  const auto res = export_pdf(doc, path, options);
  CHECK_MSG(res.ok, res.error);
}

OCRPRO_TEST(pdf_text_export_embeds_image_blocks_when_page_image_available) {
  Document doc;
  Page p;
  p.index = 0;
  p.width = 600;
  p.height = 400;
  p.nodes.push_back(make_node("n1", "图片上方文字", 40, 30, 200, 24));
  LayoutBlock text_block{"b1", BlockType::Paragraph, p.nodes[0].bbox, {"n1"}, 0, false, "", false, {}};
  image::Image source(300, 400, 3, 255);
  for (int y = 50; y < 150; ++y) {
    for (int x = 50; x < 250; ++x) source.pixel(x, y)[0] = 0;
  }
  const std::string image_path = test::temp_path("ocrpro_pdf_image_block.png");
  image::save_png(image_path, source);
  p.original_image = image_path;
  LayoutBlock image_block{"b2", BlockType::Image, {40, 200, 200, 100}, {}, 0, false, "", false, {}};
  p.blocks = {text_block, image_block};
  doc.pages.push_back(p);

  const std::vector<uint8_t> pdf = build_pdf(doc);
  const std::string text(pdf.begin(), pdf.end());
  CHECK(text.find("/Subtype /Image") != std::string::npos);
  CHECK(text.find("/Im1 Do") != std::string::npos);
  CHECK(text.find("/XObject <<") != std::string::npos);

  // Disabling image embedding keeps the actionable placeholder and writes no XObject.
  PdfExportOptions plain;
  plain.embed_images = false;
  const std::vector<uint8_t> plain_pdf = build_pdf(doc, plain);
  const std::string plain_text(plain_pdf.begin(), plain_pdf.end());
  CHECK(plain_text.find("/Subtype /Image") == std::string::npos);
  std::remove(image_path.c_str());
}

OCRPRO_TEST(pdf_export_rejects_invalid_requests) {
  Document empty;
  bool threw = false;
  try {
    build_pdf(empty, {});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  const Document doc = build_pdf_document();
  PdfExportOptions fidelity_without_images;
  fidelity_without_images.fidelity = true;
  threw = false;
  try {
    build_pdf(doc, fidelity_without_images);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
  CHECK(!export_pdf(doc, ::ocrpro::test::temp_path("x.pdf"), fidelity_without_images).ok);
}

OCRPRO_TEST(truetype_subset_rewrites_glyphs_and_cmap) {
  const std::filesystem::path font_path = ::ocrpro::test::repo_path("testdata/fonts/wqy_microhei_subset.ttf");
  CHECK(std::filesystem::exists(font_path));
  const TtfFont font = TtfFont::load(font_path.string(), 0);
  CHECK(font.valid());
  CHECK(font.units_per_em() == 2048 || font.units_per_em() == 1024 || font.units_per_em() > 0);
  CHECK(font.glyph_for('A') != 0);
  const uint32_t han = 0x4F60;  // 你
  const uint16_t old_gid = font.glyph_for(han);
  CHECK(old_gid != 0);

  std::set<uint32_t> wanted = {'A', 'B', ' ', han, 0x597D};  // A B space 你 好
  const TtfSubset subset = subset_truetype(font, wanted);
  CHECK(!subset.font_bytes.empty());
  CHECK(subset.font_bytes.size() < 120000);
  CHECK(subset.codepoint_to_gid.count('A'));
  CHECK(subset.codepoint_to_gid.count(han));
  // Re-load the subset to ensure it is a valid sfnt with the remapped cmap.
  const std::string out_path = ::ocrpro::test::temp_path("ocrpro_test_subset.ttf");
  {
    std::ofstream out(out_path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(subset.font_bytes.data()),
              static_cast<std::streamsize>(subset.font_bytes.size()));
  }
  const TtfFont reloaded = TtfFont::load(out_path, 0);
  CHECK(reloaded.valid());
  CHECK(reloaded.glyph_for('A') == subset.codepoint_to_gid.at('A'));
  CHECK(reloaded.glyph_for(han) == subset.codepoint_to_gid.at(han));
  CHECK(reloaded.advance_width(reloaded.glyph_for(han)) > 0);
  CHECK(reloaded.glyph_for('Z') == 0);  // not in subset

  const std::string encoded = subset.encode_hex("A\u4f60");
  CHECK_EQ(encoded.size(), static_cast<size_t>(8));
  CHECK(subset.tounicode_cmap().find("beginbfchar") != std::string::npos);
  CHECK(subset.text_width("A\u4f60", 12.0) > 12.0);
}

OCRPRO_TEST(pdf_embeds_truetype_subset_when_font_available) {
  Document doc = build_pdf_document();
  PdfExportOptions options;
  options.font_path = ::ocrpro::test::repo_path("testdata/fonts/wqy_microhei_subset.ttf");
  const auto bytes = build_pdf(doc, options);
  const std::string pdf(bytes.begin(), bytes.end());
  CHECK(pdf.find("/CIDFontType2") != std::string::npos);
  CHECK(pdf.find("/FontFile2") != std::string::npos);
  CHECK(pdf.find("/Identity-H") != std::string::npos);
  CHECK(pdf.find("/Length1 ") != std::string::npos);
  CHECK(pdf.find("/STSong-Light") == std::string::npos);

  // Fidelity mode also uses the embedded subset.
  PdfExportOptions fidelity = options;
  fidelity.fidelity = true;
  fidelity.page_images.push_back(image::Image(100, 120, 3, 240));
  const auto fbytes = build_pdf(doc, fidelity);
  const std::string fpdf(fbytes.begin(), fbytes.end());
  CHECK(fpdf.find("/CIDFontType2") != std::string::npos);
  CHECK(fpdf.find("/Subtype /Image") != std::string::npos);

  // Missing/broken font path falls back to the built-in CID font.
  PdfExportOptions bad;
  bad.font_path = ::ocrpro::test::repo_path("testdata/fonts/does_not_exist.ttf");
  const auto fallback = build_pdf(doc, bad);
  CHECK(std::string(fallback.begin(), fallback.end()).find("/STSong-Light") != std::string::npos);
}

OCRPRO_TEST(pdf_text_layer_extractor_reads_own_exports) {
  Document doc = build_pdf_document();
  // Fallback STSong PDF (ToUnicode maps CIDs directly to Unicode).
  const auto plain = build_pdf(doc, {});
  const std::string plain_path = ::ocrpro::test::temp_path("ocrpro_test_pdftext.pdf");
  {
    std::ofstream out(plain_path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(plain.data()), static_cast<std::streamsize>(plain.size()));
  }
  const auto layer = pdf::extract_text_layer_from_file(plain_path);
  CHECK(layer.ok);
  CHECK(!layer.pages.empty());
  const std::string text = layer.joined();
  CHECK(text.find("\u725b\u987f\u8fd0\u52a8\u5b9a\u5f8b") != std::string::npos);
  CHECK(text.find("F = ma") != std::string::npos);

  // Embedded TrueType subset PDF: hex codes are glyph IDs mapped back Via ToUnicode.
  PdfExportOptions embedded;
  embedded.font_path = ::ocrpro::test::repo_path("testdata/fonts/wqy_microhei_subset.ttf");
  const auto ebytes = build_pdf(doc, embedded);
  const auto elayer = pdf::extract_text_layer(std::string(ebytes.begin(), ebytes.end()));
  CHECK(elayer.ok);
  const std::string etext = elayer.joined();
  CHECK(etext.find("\u725b\u987f\u8fd0\u52a8\u5b9a\u5f8b") != std::string::npos);
  CHECK(etext.find("F = ma") != std::string::npos);

  // Not a PDF / binary garbage => no text layer (caller falls back to rendering).
  CHECK(!pdf::extract_text_layer("not a pdf").ok);
}
