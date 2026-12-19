#include "document/odm.hpp"

#include <cmath>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "core/time_utils.hpp"

namespace ocrpro::odm {

using json = nlohmann::json;

const char* to_string(BlockType type) {
  switch (type) {
    case BlockType::Heading: return "heading";
    case BlockType::Paragraph: return "paragraph";
    case BlockType::List: return "list";
    case BlockType::Formula: return "formula";
    case BlockType::Table: return "table";
    case BlockType::Image: return "image";
    case BlockType::Annotation: return "annotation";
  }
  return "paragraph";
}

BlockType block_type_from_string(std::string_view s) {
  if (s == "heading") return BlockType::Heading;
  if (s == "paragraph") return BlockType::Paragraph;
  if (s == "list") return BlockType::List;
  if (s == "formula") return BlockType::Formula;
  if (s == "table") return BlockType::Table;
  if (s == "image") return BlockType::Image;
  if (s == "annotation") return BlockType::Annotation;
  throw std::invalid_argument("unknown block type: " + std::string(s));
}

void CoordinateMap::recompute_inverse() {
  const double det = original_to_processed.a * original_to_processed.d -
                     original_to_processed.b * original_to_processed.c;
  if (std::abs(det) < 1e-12) {
    processed_to_original = Affine{};
    return;
  }
  const double a = original_to_processed.a;
  const double b = original_to_processed.b;
  const double c = original_to_processed.c;
  const double d = original_to_processed.d;
  const double e = original_to_processed.e;
  const double f = original_to_processed.f;
  processed_to_original.a = d / det;
  processed_to_original.b = -b / det;
  processed_to_original.c = -c / det;
  processed_to_original.d = a / det;
  processed_to_original.e = (c * f - d * e) / det;
  processed_to_original.f = (b * e - a * f) / det;
}

TextNode* Page::find_node(std::string_view id) {
  for (auto& n : nodes) {
    if (n.id == id) return &n;
  }
  return nullptr;
}

const TextNode* Page::find_node(std::string_view id) const {
  for (const auto& n : nodes) {
    if (n.id == id) return &n;
  }
  return nullptr;
}

LayoutBlock* Page::find_block(std::string_view id) {
  for (auto& b : blocks) {
    if (b.id == id) return &b;
  }
  return nullptr;
}

const LayoutBlock* Page::find_block(std::string_view id) const {
  for (const auto& b : blocks) {
    if (b.id == id) return &b;
  }
  return nullptr;
}

std::vector<TextNode*> Document::all_nodes() {
  std::vector<TextNode*> out;
  for (auto& p : pages) {
    for (auto& n : p.nodes) out.push_back(&n);
  }
  return out;
}

std::vector<const TextNode*> Document::all_nodes() const {
  std::vector<const TextNode*> out;
  for (const auto& p : pages) {
    for (const auto& n : p.nodes) out.push_back(&n);
  }
  return out;
}

TextNode* Document::find_node(int page_index, std::string_view node_id) {
  if (page_index < 0 || page_index >= static_cast<int>(pages.size())) return nullptr;
  return pages[static_cast<size_t>(page_index)].find_node(node_id);
}

bool Document::apply_edit(int page_index, const std::string& node_id, const std::string& new_text,
                          std::string timestamp) {
  auto* node = find_node(page_index, node_id);
  if (!node) return false;
  if (node->text == new_text) return true;
  EditRecord rec;
  rec.timestamp = timestamp.empty() ? now_iso8601() : timestamp;
  rec.page_index = page_index;
  rec.node_id = node_id;
  rec.action = "edit";
  rec.old_text = node->text;
  rec.new_text = new_text;
  rec.old_confirmed = node->confirmed;
  rec.old_needs_review = node->needs_review;
  rec.old_human_edited = node->human_edited;
  edit_history.push_back(rec);
  redo_stack_.clear();
  node->text = new_text;
  node->human_edited = true;
  // Editing implies the human looked at the value; a later confidence pass may still
  // re-flag untouched nodes, but an explicit edit clears the review mark.
  node->needs_review = false;
  node->confirmed = true;
  metadata.updated_at = rec.timestamp;
  refresh_confidence_info();
  return true;
}

bool Document::confirm_node(int page_index, const std::string& node_id, std::string timestamp) {
  auto* node = find_node(page_index, node_id);
  if (!node) return false;
  if (node->confirmed && !node->needs_review) return true;
  EditRecord rec;
  rec.timestamp = timestamp.empty() ? now_iso8601() : timestamp;
  rec.page_index = page_index;
  rec.node_id = node_id;
  rec.action = "confirm";
  rec.old_text = node->text;
  rec.new_text = node->text;
  rec.old_confirmed = node->confirmed;
  rec.old_needs_review = node->needs_review;
  rec.old_human_edited = node->human_edited;
  edit_history.push_back(rec);
  redo_stack_.clear();
  node->confirmed = true;
  node->needs_review = false;
  metadata.updated_at = rec.timestamp;
  refresh_confidence_info();
  return true;
}

int Document::confirm_all_review_nodes(const std::string& timestamp) {
  int confirmed = 0;
  for (size_t page_index = 0; page_index < pages.size(); ++page_index) {
    for (const auto& node : pages[page_index].nodes) {
      if (node.needs_review && confirm_node(static_cast<int>(page_index), node.id, timestamp)) {
        ++confirmed;
      }
    }
  }
  return confirmed;
}

bool Document::redo_last_action() {
  if (redo_stack_.empty()) return false;
  const EditRecord rec = redo_stack_.back();
  redo_stack_.pop_back();
  auto* node = find_node(rec.page_index, rec.node_id);
  if (!node) return false;
  if (rec.action == "edit") {
    node->text = rec.new_text;
    node->human_edited = true;
    node->confirmed = true;
    node->needs_review = false;
  } else if (rec.action == "confirm") {
    node->confirmed = true;
    node->needs_review = false;
  } else {
    return false;
  }
  edit_history.push_back(rec);
  metadata.updated_at = now_iso8601();
  refresh_confidence_info();
  return true;
}

bool Document::undo_last_action() {
  if (edit_history.empty()) return false;
  const EditRecord rec = edit_history.back();
  edit_history.pop_back();
  auto* node = find_node(rec.page_index, rec.node_id);
  if (!node) return false;
  redo_stack_.push_back(rec);
  if (rec.action == "edit") {
    node->text = rec.old_text;
  } else if (rec.action != "confirm") {
    return false;
  }
  node->confirmed = rec.old_confirmed;
  node->needs_review = rec.old_needs_review;
  node->human_edited = rec.old_human_edited;
  metadata.updated_at = now_iso8601();
  refresh_confidence_info();
  return true;
}

void Document::refresh_confidence_info() {
  ConfidenceInfo info;
  info.calibrated = confidence_info.calibrated;
  info.calibrator_id = confidence_info.calibrator_id;
  for (const auto& n : all_nodes()) {
    switch (n->confidence_level) {
      case ConfidenceLevel::High: ++info.high_count; break;
      case ConfidenceLevel::Medium: ++info.medium_count; break;
      case ConfidenceLevel::Low: ++info.low_count; break;
      case ConfidenceLevel::VeryLow: ++info.very_low_count; break;
    }
    if (n->needs_review) ++info.review_count;
  }
  // Preserve rubric flags set by the calibrator; only counters are recomputed here.
  const bool calibrated = confidence_info.calibrated;
  const std::string cid = confidence_info.calibrator_id;
  info.calibrated = calibrated;
  info.calibrator_id = cid;
  confidence_info = info;
}

// ---------------------------------------------------------------------------
// JSON helpers
// ---------------------------------------------------------------------------
namespace {

json rect_to_json(const Rect& r) { return json{{"x", r.x}, {"y", r.y}, {"w", r.w}, {"h", r.h}}; }

Rect rect_from_json(const json& j) {
  return {j.value("x", 0.0), j.value("y", 0.0), j.value("w", 0.0), j.value("h", 0.0)};
}

json affine_to_json(const Affine& m) {
  return json{{"a", m.a}, {"b", m.b}, {"c", m.c}, {"d", m.d}, {"e", m.e}, {"f", m.f}};
}

Affine affine_from_json(const json& j) {
  Affine m;
  m.a = j.value("a", 1.0);
  m.b = j.value("b", 0.0);
  m.c = j.value("c", 0.0);
  m.d = j.value("d", 1.0);
  m.e = j.value("e", 0.0);
  m.f = j.value("f", 0.0);
  return m;
}

json node_to_json(const TextNode& n) {
  json quad = json::array();
  for (const auto& p : n.quad) quad.push_back({{"x", p.x}, {"y", p.y}});
  return json{
      {"id", n.id},
      {"original_text", n.original_text},
      {"text", n.text},
      {"confidence", n.confidence},
      {"calibrated_confidence", n.calibrated_confidence},
      {"confidence_level", to_string(n.confidence_level)},
      {"kind", to_string(n.kind)},
      {"page_index", n.page_index},
      {"bbox", rect_to_json(n.bbox)},
      {"quad", quad},
      {"block_id", n.block_id},
      {"heading_level", n.heading_level},
      {"list_level", n.list_level},
      {"ordered_list", n.ordered_list},
      {"list_number", n.list_number},
      {"style",
       {{"bold", n.bold},
        {"italic", n.italic},
        {"underline", n.underline},
        {"strikethrough", n.strikethrough}}},
      {"original_highlighter", n.original_highlighter},
      {"human_edited", n.human_edited},
      {"confirmed", n.confirmed},
      {"needs_review", n.needs_review},
      {"model_id", n.model_id},
      {"backend", n.backend},
  };
}

TextNode node_from_json(const json& j) {
  TextNode n;
  n.id = j.value("id", "");
  n.original_text = j.value("original_text", "");
  n.text = j.value("text", n.original_text);
  n.confidence = j.value("confidence", 0.0);
  n.calibrated_confidence = j.value("calibrated_confidence", n.confidence);
  if (j.contains("confidence_level") && j["confidence_level"].is_string()) {
    try {
      n.confidence_level = confidence_level_from_string(j["confidence_level"].get<std::string>());
    } catch (...) {
      n.confidence_level = ConfidenceLevel::Low;
    }
  }
  if (j.contains("kind") && j["kind"].is_string()) {
    try {
      n.kind = text_kind_from_string(j["kind"].get<std::string>());
    } catch (...) {
      n.kind = TextKind::Other;
    }
  }
  n.page_index = j.value("page_index", 0);
  if (j.contains("bbox")) n.bbox = rect_from_json(j["bbox"]);
  if (j.contains("quad") && j["quad"].is_array()) {
    for (const auto& q : j["quad"]) {
      n.quad.push_back({q.value("x", 0.0), q.value("y", 0.0)});
    }
  }
  n.block_id = j.value("block_id", "");
  n.heading_level = j.value("heading_level", 0);
  n.list_level = j.value("list_level", -1);
  n.ordered_list = j.value("ordered_list", false);
  n.list_number = j.value("list_number", 0);
  if (j.contains("style") && j["style"].is_object()) {
    const auto& st = j["style"];
    n.bold = st.value("bold", false);
    n.italic = st.value("italic", false);
    n.underline = st.value("underline", false);
    n.strikethrough = st.value("strikethrough", false);
  }
  n.original_highlighter = j.value("original_highlighter", false);
  n.human_edited = j.value("human_edited", false);
  n.confirmed = j.value("confirmed", false);
  n.needs_review = j.value("needs_review", false);
  n.model_id = j.value("model_id", "");
  n.backend = j.value("backend", "");
  return n;
}

}  // namespace

std::string Document::to_json(int indent) const {
  json root;
  root["odm_version"] = odm_version;

  json meta;
  meta["title"] = metadata.title;
  meta["created_at"] = metadata.created_at;
  meta["updated_at"] = metadata.updated_at;
  meta["app_version"] = metadata.app_version;
  meta["source_type"] = metadata.source_type;
  meta["source_name"] = metadata.source_name;
  root["metadata"] = meta;

  json pages_json = json::array();
  for (const auto& p : pages) {
    json pj;
    pj["index"] = p.index;
    pj["original_image"] = p.original_image;
    pj["processed_image"] = p.processed_image;
    pj["width"] = p.width;
    pj["height"] = p.height;
    pj["coordinate_map"] = {{"original_to_processed", affine_to_json(p.coordinates.original_to_processed)},
                            {"processed_to_original", affine_to_json(p.coordinates.processed_to_original)},
                            {"original_width", p.coordinates.original_width},
                            {"original_height", p.coordinates.original_height},
                            {"processed_width", p.coordinates.processed_width},
                            {"processed_height", p.coordinates.processed_height}};
    json blocks_json = json::array();
    for (const auto& b : p.blocks) {
      json bj;
      bj["id"] = b.id;
      bj["type"] = to_string(b.type);
      bj["bbox"] = rect_to_json(b.bbox);
      bj["node_ids"] = b.node_ids;
      bj["level"] = b.level;
      bj["ordered_list"] = b.ordered_list;
      bj["formula_latex"] = b.formula_latex;
      bj["unrecognized"] = b.unrecognized;
      bj["table_cells"] = b.table_cells;
      blocks_json.push_back(bj);
    }
    pj["layout_blocks"] = blocks_json;
    json nodes_json = json::array();
    for (const auto& n : p.nodes) nodes_json.push_back(node_to_json(n));
    pj["ocr_results"] = nodes_json;
    pages_json.push_back(pj);
  }
  root["pages"] = pages_json;

  root["engine_info"] = {{"detector_id", engine_info.detector_id},
                         {"recognizer_id", engine_info.recognizer_id},
                         {"backend", engine_info.backend},
                         {"provider", engine_info.provider},
                         {"fallback_reason", engine_info.fallback_reason}};

  root["confidence_info"] = {{"calibrated", confidence_info.calibrated},
                             {"calibrator_id", confidence_info.calibrator_id},
                             {"high_count", confidence_info.high_count},
                             {"medium_count", confidence_info.medium_count},
                             {"low_count", confidence_info.low_count},
                             {"very_low_count", confidence_info.very_low_count},
                             {"review_count", confidence_info.review_count}};

  json history = json::array();
  for (const auto& e : edit_history) {
    history.push_back({{"timestamp", e.timestamp},
                       {"page_index", e.page_index},
                       {"node_id", e.node_id},
                       {"action", e.action},
                       {"old_text", e.old_text},
                       {"new_text", e.new_text},
                       {"old_confirmed", e.old_confirmed},
                       {"old_needs_review", e.old_needs_review},
                       {"old_human_edited", e.old_human_edited}});
  }
  root["edit_history"] = history;

  root["export_settings"] = {{"include_review_highlights", export_settings.include_review_highlights},
                             {"preserve_layout", export_settings.preserve_layout},
                             {"formulas_as_objects", export_settings.formulas_as_objects},
                             {"pdf_font_path", export_settings.pdf_font_path}};

  return root.dump(indent);
}

Document Document::from_json(const std::string& json_text) {
  json root;
  try {
    root = json::parse(json_text);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("ODM JSON parse error: ") + e.what());
  }
  if (!root.is_object()) throw std::runtime_error("ODM root must be an object");

  Document doc;
  doc.odm_version = root.value("odm_version", "1.0.0");

  // --- Schema version gate + migrations -----------------------------------
  int major = 0, minor = 0, patch = 0;
  {
    std::string v = doc.odm_version;
    std::stringstream ss(v);
    char dot1 = 0, dot2 = 0;
    ss >> major >> dot1 >> minor >> dot2 >> patch;
    if (ss.fail() || dot1 != '.' || dot2 != '.') {
      throw std::runtime_error("invalid odm_version: " + doc.odm_version);
    }
  }
  if (major > kOdmMajor) {
    throw std::runtime_error("unsupported ODM major version " + doc.odm_version +
                             " (this build supports " + kOdmVersion + ")");
  }
  if (major < kOdmMajor) {
    throw std::runtime_error("no migration path from ODM major version " +
                             std::to_string(major));
  }
  // 1.x is the current line; older minors are migrated forward (optional fields only).
  doc.odm_version = kOdmVersion;

  if (root.contains("metadata")) {
    const auto& m = root["metadata"];
    doc.metadata.title = m.value("title", "");
    doc.metadata.created_at = m.value("created_at", "");
    doc.metadata.updated_at = m.value("updated_at", doc.metadata.created_at);
    doc.metadata.app_version = m.value("app_version", "0.1.0");
    doc.metadata.source_type = m.value("source_type", "image");
    doc.metadata.source_name = m.value("source_name", "");
  }

  if (root.contains("engine_info") && root["engine_info"].is_object()) {
    const auto& e = root["engine_info"];
    doc.engine_info.detector_id = e.value("detector_id", "");
    doc.engine_info.recognizer_id = e.value("recognizer_id", "");
    doc.engine_info.backend = e.value("backend", "");
    doc.engine_info.provider = e.value("provider", "");
    doc.engine_info.fallback_reason = e.value("fallback_reason", "");
  }

  if (root.contains("pages") && root["pages"].is_array()) {
    for (const auto& pj : root["pages"]) {
      Page p;
      p.index = pj.value("index", static_cast<int>(doc.pages.size()));
      p.original_image = pj.value("original_image", "");
      p.processed_image = pj.value("processed_image", "");
      p.width = pj.value("width", 0.0);
      p.height = pj.value("height", 0.0);
      if (pj.contains("coordinate_map")) {
        const auto& cm = pj["coordinate_map"];
        if (cm.contains("original_to_processed"))
          p.coordinates.original_to_processed = affine_from_json(cm["original_to_processed"]);
        if (cm.contains("processed_to_original"))
          p.coordinates.processed_to_original = affine_from_json(cm["processed_to_original"]);
        p.coordinates.original_width = cm.value("original_width", 0);
        p.coordinates.original_height = cm.value("original_height", 0);
        p.coordinates.processed_width = cm.value("processed_width", 0);
        p.coordinates.processed_height = cm.value("processed_height", 0);
      }
      if (pj.contains("layout_blocks") && pj["layout_blocks"].is_array()) {
        for (const auto& bj : pj["layout_blocks"]) {
          LayoutBlock b;
          b.id = bj.value("id", "");
          try {
            b.type = block_type_from_string(bj.value("type", "paragraph"));
          } catch (...) {
            b.type = BlockType::Paragraph;
          }
          if (bj.contains("bbox")) b.bbox = rect_from_json(bj["bbox"]);
          if (bj.contains("node_ids") && bj["node_ids"].is_array())
            b.node_ids = bj["node_ids"].get<std::vector<std::string>>();
          b.level = bj.value("level", 0);
          b.ordered_list = bj.value("ordered_list", false);
          b.formula_latex = bj.value("formula_latex", "");
          b.unrecognized = bj.value("unrecognized", false);
          if (bj.contains("table_cells") && bj["table_cells"].is_array()) {
            for (const auto& row : bj["table_cells"]) {
              if (row.is_array()) b.table_cells.push_back(row.get<std::vector<std::string>>());
            }
          }
          p.blocks.push_back(std::move(b));
        }
      }
      if (pj.contains("ocr_results") && pj["ocr_results"].is_array()) {
        for (const auto& nj : pj["ocr_results"]) p.nodes.push_back(node_from_json(nj));
      }
      doc.pages.push_back(std::move(p));
    }
  }

  if (root.contains("confidence_info")) {
    const auto& c = root["confidence_info"];
    doc.confidence_info.calibrated = c.value("calibrated", false);
    doc.confidence_info.calibrator_id = c.value("calibrator_id", "");
    doc.confidence_info.high_count = c.value("high_count", 0);
    doc.confidence_info.medium_count = c.value("medium_count", 0);
    doc.confidence_info.low_count = c.value("low_count", 0);
    doc.confidence_info.very_low_count = c.value("very_low_count", 0);
    doc.confidence_info.review_count = c.value("review_count", 0);
  }

  if (root.contains("edit_history") && root["edit_history"].is_array()) {
    for (const auto& e : root["edit_history"]) {
      EditRecord r;
      r.timestamp = e.value("timestamp", "");
      r.page_index = e.value("page_index", 0);
      r.node_id = e.value("node_id", "");
      r.action = e.value("action", "");
      r.old_text = e.value("old_text", "");
      r.new_text = e.value("new_text", "");
      r.old_confirmed = e.value("old_confirmed", false);
      r.old_needs_review = e.value("old_needs_review", false);
      r.old_human_edited = e.value("old_human_edited", false);
      doc.edit_history.push_back(std::move(r));
    }
  }

  if (root.contains("export_settings")) {
    const auto& s = root["export_settings"];
    doc.export_settings.include_review_highlights = s.value("include_review_highlights", false);
    doc.export_settings.preserve_layout = s.value("preserve_layout", false);
    doc.export_settings.formulas_as_objects = s.value("formulas_as_objects", true);
    doc.export_settings.pdf_font_path = s.value("pdf_font_path", "");
  }

  return doc;
}

std::string to_json_string(const Document& doc, int indent) { return doc.to_json(indent); }

}  // namespace ocrpro::odm
