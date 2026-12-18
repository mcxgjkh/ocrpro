#include "pdf/pdf_exporter.hpp"

#include <string>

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
