#include <cstdlib>

#include "image/image.hpp"
#include "layout/layout_analyzer.hpp"

#include "test_framework.hpp"

using namespace ocrpro;
using namespace ocrpro::odm;
using namespace ocrpro::layout;

namespace {

TextNode node(const std::string& id, const std::string& text, double x, double y, double w,
              double h, TextKind kind = TextKind::Chinese) {
  TextNode n;
  n.id = id;
  n.original_text = text;
  n.text = text;
  n.bbox = {x, y, w, h};
  n.kind = kind;
  n.confidence = 0.9;
  return n;
}

}  // namespace

OCRPRO_TEST(layout_classify_line_patterns) {
  const auto heading1 = classify_line("一、牛顿运动定律", TextKind::Chinese, 240, 800);
  CHECK(heading1.block_type == BlockType::Heading);
  CHECK_EQ(heading1.heading_level, 1);

  const auto chapter = classify_line("第一章 绪论", TextKind::Chinese, 200, 800);
  CHECK(chapter.block_type == BlockType::Heading);
  CHECK_EQ(chapter.heading_level, 1);

  const auto heading2 = classify_line("（一）基本概念", TextKind::Chinese, 180, 800);
  CHECK(heading2.block_type == BlockType::Heading);
  CHECK_EQ(heading2.heading_level, 2);

  const auto heading3 = classify_line("1.2 速度与加速度", TextKind::Chinese, 220, 800);
  CHECK(heading3.block_type == BlockType::Heading);
  CHECK_EQ(heading3.heading_level, 3);

  const auto bullet = classify_line("- 质量越大，加速度越小", TextKind::Chinese, 300, 800);
  CHECK(bullet.block_type == BlockType::List);
  CHECK(!bullet.ordered_list);
  CHECK_EQ(bullet.list_level, 0);

  const auto ordered = classify_line("2. 第二定律", TextKind::Chinese, 180, 800);
  CHECK(ordered.block_type == BlockType::List);
  CHECK(ordered.ordered_list);
  CHECK_EQ(ordered.list_number, 2);

  const auto paren = classify_line("(3) 加速度方向", TextKind::Chinese, 200, 800);
  CHECK(paren.block_type == BlockType::List);
  CHECK_EQ(paren.list_number, 3);

  const auto formula = classify_line("F = ma", TextKind::English, 100, 800);
  CHECK(formula.block_type == BlockType::Formula);

  // A long sentence is not mistaken for a heading even if numbered.
  const auto long_sentence = classify_line(
      "1. 物体在不受外力作用时保持静止或匀速直线运动状态，直到外力迫使它改变这种状态为止。",
      TextKind::Chinese, 760, 800);
  CHECK(long_sentence.block_type != BlockType::Heading);
}

OCRPRO_TEST(layout_xy_cut_two_columns) {
  std::vector<Rect> rects = {
      {420, 40, 300, 24}, {50, 40, 300, 24}, {420, 80, 300, 24},
      {50, 80, 300, 24},  {420, 120, 300, 24}, {50, 120, 300, 24},
  };
  const auto order = reading_order(rects);
  REQUIRE(order.size() == 6);
  // Left column top-down first, then right column top-down.
  CHECK_EQ(order[0], 1);
  CHECK_EQ(order[1], 3);
  CHECK_EQ(order[2], 5);
  CHECK_EQ(order[3], 0);
  CHECK_EQ(order[4], 2);
  CHECK_EQ(order[5], 4);
}

OCRPRO_TEST(layout_builds_heading_paragraph_list_formula_blocks) {
  Page page;
  page.index = 2;
  page.nodes = {
      node("", "2. 第二定律", 50, 210, 160, 24),
      node("", "F = ma", 50, 260, 120, 26, TextKind::Formula),
      node("", "物体在不受外力作用时保持静止。", 50, 100, 500, 24),
      node("", "一、牛顿运动定律", 50, 30, 260, 32),
      node("", "或者做匀速直线运动。", 50, 130, 420, 24),
      node("", "1. 第一定律", 50, 180, 160, 24),
  };
  apply_layout(page);

  REQUIRE(page.blocks.size() == 4);
  CHECK(page.blocks[0].type == BlockType::Heading);
  CHECK_EQ(page.blocks[0].level, 1);
  CHECK(page.blocks[1].type == BlockType::Paragraph);
  CHECK_EQ(page.blocks[1].node_ids.size(), static_cast<size_t>(2));
  CHECK(page.blocks[2].type == BlockType::List);
  CHECK_EQ(page.blocks[2].node_ids.size(), static_cast<size_t>(2));
  CHECK(page.blocks[2].ordered_list);
  CHECK(page.blocks[3].type == BlockType::Formula);

  // Reading order is restored and node ids filled.
  CHECK_EQ(page.nodes.size(), static_cast<size_t>(6));
  CHECK_EQ(page.nodes.front().text, std::string("一、牛顿运动定律"));
  CHECK(page.nodes.front().id == "p2_n1");
  CHECK_EQ(page.nodes[1].text, std::string("物体在不受外力作用时保持静止。"));
  CHECK_EQ(page.nodes[3].text, std::string("1. 第一定律"));
  CHECK_EQ(page.nodes[3].list_number, 1);
  CHECK_EQ(page.nodes[4].list_number, 2);
  CHECK_EQ(page.nodes[5].text, std::string("F = ma"));
  CHECK_EQ(page.nodes[4].block_id, std::string("b3"));
  CHECK_EQ(page.nodes[5].block_id, std::string("b4"));

  // Every node belongs to exactly one block and block bboxes cover their nodes.
  for (const auto& b : page.blocks) {
    CHECK(!b.node_ids.empty());
    for (const auto& nid : b.node_ids) {
      const TextNode* n = page.find_node(nid);
      REQUIRE(n != nullptr);
      CHECK_EQ(n->block_id, b.id);
    }
  }
}

OCRPRO_TEST(layout_paragraph_breaks_on_large_gap) {
  Page page;
  page.nodes = {
      node("a", "第一段第一行。", 50, 50, 400, 24),
      node("b", "第一段第二行。", 50, 80, 400, 24),
      node("c", "第二段第一行。", 50, 160, 400, 24),
  };
  apply_layout(page);
  REQUIRE(page.blocks.size() == 2);
  CHECK_EQ(page.blocks[0].node_ids.size(), static_cast<size_t>(2));
  CHECK_EQ(page.blocks[1].node_ids.size(), static_cast<size_t>(1));
}

OCRPRO_TEST(layout_list_indentation_increases_level) {
  Page page;
  page.nodes = {
      node("a", "- 一级条目", 50, 50, 300, 24),
      node("b", "- 二级条目", 120, 80, 300, 24),
  };
  apply_layout(page);
  REQUIRE(page.nodes.size() == 2);
  CHECK_EQ(page.nodes[0].list_level, 0);
  CHECK(page.nodes[1].list_level >= 1);
  CHECK_EQ(page.blocks.size(), static_cast<size_t>(1));  // same list block
}

OCRPRO_TEST(layout_synonym_notes_are_not_formulas) {
  // Real vocabulary notes use '=' between synonyms; those must stay notes.
  const auto syn = classify_line("despair n.绝望= hopelessness = desperation", TextKind::English, 500, 800);
  CHECK(syn.block_type != BlockType::Formula);
  const auto syn_cn = classify_line("绝望 = 无望 = 失望", TextKind::Chinese, 300, 800);
  CHECK(syn_cn.block_type != BlockType::Formula);
  const auto mixed_sentence = classify_line("其基本表达式为 F = ma。", TextKind::Mixed, 400, 800);
  CHECK(mixed_sentence.block_type != BlockType::Formula);
  // Real formulas remain formulas.
  const auto f1 = classify_line("F = ma", TextKind::English, 100, 800);
  CHECK(f1.block_type == BlockType::Formula);
  const auto f2 = classify_line("a = (v2 - v1) / t", TextKind::English, 180, 800);
  CHECK(f2.block_type == BlockType::Formula);
  const auto f3 = classify_line("E = mc^2", TextKind::English, 100, 800);
  CHECK(f3.block_type == BlockType::Formula);
  CHECK(classify_line("x + y", TextKind::Formula, 80, 800).block_type == BlockType::Formula);
}

#include "layout/neural_layout.hpp"
#include "layout/onnx_layout_detector.hpp"

OCRPRO_TEST(neural_layout_assigns_nodes_to_regions) {
  using namespace ocrpro::layout;
  odm::Page page;
  page.index = 0;
  auto add_node = [&](const std::string& text, double x, double y) {
    odm::TextNode node;
    node.text = text;
    node.original_text = text;
    node.bbox = {x, y, 100, 20};
    page.nodes.push_back(node);
  };
  add_node("标题", 100, 100);
  add_node("正文一", 100, 300);
  add_node("正文二", 100, 340);
  add_node("页脚", 100, 900);

  std::vector<LayoutRegion> regions;
  regions.push_back({"doc_title", 0.9, {90, 90, 400, 40}});
  regions.push_back({"text", 0.8, {90, 290, 400, 90}});
  regions.push_back({"footer", 0.7, {90, 890, 400, 40}});

  apply_neural_layout(page, regions);
  REQUIRE(page.blocks.size() == 3);
  CHECK(page.blocks[0].type == odm::BlockType::Heading);
  CHECK(page.blocks[1].type == odm::BlockType::Paragraph);
  CHECK(page.blocks[2].type == odm::BlockType::Paragraph);
  CHECK_EQ(page.blocks[0].node_ids.size(), static_cast<size_t>(1));
  CHECK_EQ(page.blocks[1].node_ids.size(), static_cast<size_t>(2));
  // Reading order follows the regions and nodes keep their block reference.
  CHECK_EQ(page.nodes[0].text, std::string("标题"));
  CHECK_EQ(page.nodes[1].text, std::string("正文一"));
  CHECK_EQ(page.nodes[3].text, std::string("页脚"));
  for (const auto& node : page.nodes) CHECK(!node.block_id.empty());

  // Unassigned nodes fall back to a paragraph block instead of being dropped.
  odm::Page sparse;
  sparse.index = 1;
  odm::TextNode orphan;
  orphan.text = "孤立";
  orphan.bbox = {10, 10, 50, 20};
  sparse.nodes.push_back(orphan);
  apply_neural_layout(sparse, regions);
  REQUIRE(sparse.blocks.size() == 1);
  CHECK(sparse.blocks[0].type == odm::BlockType::Paragraph);
  CHECK_EQ(sparse.blocks[0].node_ids.size(), static_cast<size_t>(1));
}

OCRPRO_TEST(layout_label_mapping_covers_model_classes) {
  using namespace ocrpro::layout;
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("doc_title"), std::string("heading"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("paragraph_title"), std::string("heading"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("display_formula"), std::string("formula"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("table"), std::string("table"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("image"), std::string("image"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("footnote"), std::string("annotation"));
  CHECK_EQ(OnnxLayoutDetector::block_type_for_label("text"), std::string("paragraph"));
  CHECK_EQ(OnnxLayoutDetector::labels().size(), static_cast<size_t>(25));
}

OCRPRO_TEST(onnx_layout_detector_runs_when_model_available) {
  const char* model = std::getenv("OCRPRO_TEST_LAYOUT_MODEL");
  const char* image_path = std::getenv("OCRPRO_TEST_REAL_IMAGE");
  if (!model || !image_path) return;  // env-gated: needs the layout model
  std::string error;
  OnnxLayoutConfig config;
  config.model_path = model;
  auto detector = OnnxLayoutDetector::create(config, &error);
  REQUIRE(detector != nullptr);
  const auto regions = detector->detect(image::load(image_path));
  CHECK(!regions.empty());
  for (const auto& region : regions) {
    CHECK(region.score >= config.score_threshold);
    CHECK(region.rect.w > 0 && region.rect.h > 0);
  }
}
