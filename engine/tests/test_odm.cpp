#include "document/odm.hpp"

#include <stdexcept>

#include "test_framework.hpp"

using namespace ocrpro;
using namespace ocrpro::odm;

namespace {

Document make_sample_document() {
  Document doc;
  doc.metadata.title = "物理笔记 第一页";
  doc.metadata.created_at = "2026-12-18T10:00:00Z";
  doc.metadata.updated_at = "2026-12-18T10:00:00Z";
  doc.metadata.source_type = "image";
  doc.metadata.source_name = "notes_001.jpg";

  Page p;
  p.index = 0;
  p.original_image = "pages/page_0_original.png";
  p.processed_image = "pages/page_0_processed.png";
  p.width = 1200;
  p.height = 1600;
  p.coordinates.original_width = 1200;
  p.coordinates.original_height = 1600;
  p.coordinates.processed_width = 1200;
  p.coordinates.processed_height = 1600;
  p.coordinates.recompute_inverse();

  LayoutBlock heading;
  heading.id = "b1";
  heading.type = BlockType::Heading;
  heading.level = 1;
  heading.bbox = {100, 80, 500, 60};
  heading.node_ids = {"n1"};

  LayoutBlock para;
  para.id = "b2";
  para.type = BlockType::Paragraph;
  para.bbox = {100, 160, 800, 120};
  para.node_ids = {"n2", "n3"};

  p.blocks = {heading, para};

  TextNode n1;
  n1.id = "n1";
  n1.original_text = "一、牛顿运动定律";
  n1.text = n1.original_text;
  n1.confidence = 0.98;
  n1.calibrated_confidence = 0.98;
  n1.confidence_level = ConfidenceLevel::High;
  n1.kind = TextKind::Chinese;
  n1.page_index = 0;
  n1.bbox = {100, 80, 500, 60};
  n1.quad = {{100, 80}, {600, 80}, {600, 140}, {100, 140}};
  n1.block_id = "b1";
  n1.heading_level = 1;
  n1.model_id = "ppocr-v5-ch";

  TextNode n2;
  n2.id = "n2";
  n2.original_text = "今天学习了 Newton's second law，";
  n2.text = n2.original_text;
  n2.confidence = 0.62;
  n2.calibrated_confidence = 0.58;
  n2.confidence_level = ConfidenceLevel::Low;
  n2.kind = TextKind::Mixed;
  n2.page_index = 0;
  n2.bbox = {100, 160, 700, 50};
  n2.block_id = "b2";
  n2.needs_review = true;
  n2.original_highlighter = true;  // yellow highlighter really drawn on paper
  n2.model_id = "ppocr-v5-ch";

  TextNode n3;
  n3.id = "n3";
  n3.original_text = "F = ma";
  n3.text = n3.original_text;
  n3.confidence = 0.45;
  n3.calibrated_confidence = 0.31;
  n3.confidence_level = ConfidenceLevel::VeryLow;
  n3.kind = TextKind::Formula;
  n3.page_index = 0;
  n3.bbox = {100, 220, 200, 50};
  n3.block_id = "b2";
  n3.needs_review = true;
  n3.model_id = "ppocr-formula-v1";

  p.nodes = {n1, n2, n3};
  doc.pages.push_back(p);
  doc.confidence_info.calibrated = true;
  doc.confidence_info.calibrator_id = "default-platt-v1";
  doc.refresh_confidence_info();
  return doc;
}

}  // namespace

OCRPRO_TEST(odm_roundtrip_preserves_all_fields) {
  const Document doc = make_sample_document();
  const std::string json_text = doc.to_json(2);
  CHECK(json_text.find("\"odm_version\": \"1.1.0\"") != std::string::npos);
  CHECK(json_text.find("\"engine_info\"") != std::string::npos);
  CHECK(json_text.find("今天学习了") != std::string::npos);

  Document parsed = Document::from_json(json_text);
  CHECK_EQ(parsed.odm_version, std::string("1.1.0"));
  CHECK_EQ(parsed.metadata.title, std::string("物理笔记 第一页"));
  REQUIRE(parsed.pages.size() == 1);
  const Page& p = parsed.pages[0];
  CHECK_EQ(p.nodes.size(), static_cast<size_t>(3));
  CHECK_EQ(p.blocks.size(), static_cast<size_t>(2));
  CHECK_EQ(p.blocks[1].type, BlockType::Paragraph);
  CHECK_EQ(p.nodes[1].kind, TextKind::Mixed);
  CHECK_EQ(p.nodes[2].confidence_level, ConfidenceLevel::VeryLow);
  CHECK(p.nodes[1].needs_review);
  CHECK(p.nodes[1].original_highlighter);
  CHECK_EQ(p.nodes[1].bbox.w, 700.0);
  CHECK_EQ(p.nodes[0].quad.size(), static_cast<size_t>(4));
  CHECK_EQ(p.blocks[0].node_ids.size(), static_cast<size_t>(1));
  CHECK(parsed.confidence_info.calibrated);
  CHECK_EQ(parsed.confidence_info.review_count, 2);
  CHECK_EQ(parsed.confidence_info.high_count, 1);
  CHECK_EQ(parsed.confidence_info.low_count, 1);
  CHECK_EQ(parsed.confidence_info.very_low_count, 1);

  // Re-serializing a parsed document must be stable.
  const std::string again = parsed.to_json(2);
  CHECK_EQ(again, json_text);
}

OCRPRO_TEST(odm_edit_keeps_original_and_adds_history) {
  Document doc = make_sample_document();
  CHECK(!doc.apply_edit(0, "missing", "x"));
  CHECK(doc.apply_edit(0, "n2", "今天学习了牛顿第二定律，", "2026-12-18T11:00:00Z"));

  const TextNode* n = doc.find_node(0, "n2");
  REQUIRE(n != nullptr);
  CHECK_EQ(n->text, std::string("今天学习了牛顿第二定律，"));
  CHECK_EQ(n->original_text, std::string("今天学习了 Newton's second law，"));
  CHECK(n->human_edited);
  CHECK(n->confirmed);
  CHECK(!n->needs_review);
  CHECK_EQ(doc.edit_history.size(), static_cast<size_t>(1));
  CHECK_EQ(doc.edit_history.back().action, std::string("edit"));
  CHECK_EQ(doc.metadata.updated_at, std::string("2026-12-18T11:00:00Z"));

  // Editing back to the original text still counts as edited (human touched it),
  // but `original_text` stays intact.
  CHECK(doc.undo_last_action());
  CHECK_EQ(doc.find_node(0, "n2")->text, std::string("今天学习了 Newton's second law，"));
  CHECK(!doc.find_node(0, "n2")->human_edited);
  CHECK(doc.find_node(0, "n2")->needs_review);
  CHECK_EQ(doc.edit_history.size(), static_cast<size_t>(0));
}

OCRPRO_TEST(odm_confirm_clears_review_only) {
  Document doc = make_sample_document();
  REQUIRE(doc.find_node(0, "n3")->needs_review);
  CHECK(doc.confirm_node(0, "n3", "2026-12-18T12:00:00Z"));
  const TextNode* n = doc.confirm_node(0, "n3") ? doc.find_node(0, "n3") : nullptr;
  REQUIRE(n != nullptr);
  CHECK(n->confirmed);
  CHECK(!n->needs_review);
  CHECK_EQ(n->text, n->original_text);
  CHECK(!n->human_edited);
  CHECK_EQ(doc.confidence_info.review_count, 1);
  CHECK_EQ(doc.confidence_info.very_low_count, 1);  // confidence bucket is untouched
  CHECK(doc.undo_last_action());
  CHECK(!doc.find_node(0, "n3")->confirmed);
  CHECK_EQ(doc.confidence_info.review_count, 2);
}

OCRPRO_TEST(odm_rejects_unknown_major_version) {
  bool threw = false;
  try {
    Document::from_json(R"({"odm_version":"2.0.0","pages":[]})");
  } catch (const std::runtime_error& e) {
    threw = std::string(e.what()).find("unsupported ODM major version") != std::string::npos;
  }
  CHECK(threw);

  bool threw_bad = false;
  try {
    Document::from_json(R"({"odm_version":"not-a-version"})");
  } catch (const std::runtime_error&) {
    threw_bad = true;
  }
  CHECK(threw_bad);
}

OCRPRO_TEST(odm_minimal_json_gets_defaults) {
  // 1.0.x documents migrate forward to the current version without losing data.
  Document doc = Document::from_json(R"({"odm_version":"1.0.0"})");
  CHECK_EQ(doc.odm_version, std::string("1.1.0"));
  CHECK(doc.engine_info.detector_id.empty());
  CHECK(doc.pages.empty());
  CHECK(!doc.export_settings.include_review_highlights);
}

OCRPRO_TEST(coordinate_map_inverse_roundtrip) {
  CoordinateMap cm;
  cm.original_to_processed = Affine{0.5, 0.0, 0.0, 0.5, 10.0, 20.0};
  cm.recompute_inverse();
  const Point p = cm.processed_to_original.apply(cm.original_to_processed.apply(Point{100.0, 200.0}));
  CHECK_NEAR(p.x, 100.0, 1e-9);
  CHECK_NEAR(p.y, 200.0, 1e-9);

  // Scale plus translation with rotation.
  CoordinateMap cm2;
  cm2.original_to_processed = Affine{0.0, 1.0, -1.0, 0.0, 500.0, 0.0};
  cm2.recompute_inverse();
  const Point q = cm2.processed_to_original.apply(cm2.original_to_processed.apply(Point{33.0, 77.0}));
  CHECK_NEAR(q.x, 33.0, 1e-9);
  CHECK_NEAR(q.y, 77.0, 1e-9);
}

OCRPRO_TEST(rect_geometry) {
  const Rect a{0, 0, 10, 10};
  const Rect b{5, 5, 10, 10};
  CHECK_EQ(a.iou(b) > 0.14 && a.iou(b) < 0.15, true);
  const Rect u = a.united(b);
  CHECK_EQ(u.w, 15.0);
  CHECK_EQ(u.h, 15.0);
  CHECK(a.contains(5, 5));
  CHECK(!a.contains(15, 5));
}

OCRPRO_TEST(odm_redo_and_batch_confirm) {
  Document doc = Document::from_json(R"({
    "odm_version": "1.0.0",
    "pages": [{"index": 0, "ocr_results": [
      {"id": "n1", "original_text": "甲", "text": "甲", "confidence": 0.4,
       "confidence_level": "low", "needs_review": true, "page_index": 0,
       "bbox": {"x":0,"y":0,"w":10,"h":10}, "block_id": "b1"},
      {"id": "n2", "original_text": "乙", "text": "乙", "confidence": 0.3,
       "confidence_level": "very_low", "needs_review": true, "page_index": 0,
       "bbox": {"x":0,"y":20,"w":10,"h":10}, "block_id": "b1"}
    ], "layout_blocks": []}]
  })");
  REQUIRE(doc.pages.size() == 1);
  CHECK(doc.apply_edit(0, "n1", "甲改"));
  CHECK_EQ(doc.pages[0].nodes[0].text, std::string("甲改"));
  CHECK(doc.undo_last_action());
  CHECK_EQ(doc.pages[0].nodes[0].text, std::string("甲"));
  CHECK(doc.can_redo());
  CHECK(doc.redo_last_action());
  CHECK_EQ(doc.pages[0].nodes[0].text, std::string("甲改"));
  CHECK(!doc.can_redo());
  // A new edit clears the redo stack.
  CHECK(doc.undo_last_action());
  CHECK(doc.apply_edit(0, "n1", "甲再改"));
  CHECK(!doc.can_redo());
  CHECK(!doc.redo_last_action());

  // n1 was edited (editing confirms it), so only n2 is still flagged for review.
  CHECK(doc.pages[0].nodes[0].confirmed);
  CHECK(!doc.pages[0].nodes[0].needs_review);
  const int confirmed = doc.confirm_all_review_nodes("2026-01-01T00:00:00Z");
  CHECK_EQ(confirmed, 1);
  CHECK(!doc.pages[0].nodes[1].needs_review);
  CHECK(doc.pages[0].nodes[1].confirmed);
  CHECK_EQ(doc.confidence_info.review_count, 0);
  // Undo of a batch confirm restores exactly one node.
  CHECK(doc.undo_last_action());
  CHECK(doc.pages[0].nodes[1].needs_review);
}
