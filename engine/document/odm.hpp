#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/types.hpp"

namespace ocrpro::odm {

/// Current ODM schema version. Minor bumps add optional fields; major bumps are breaking.
/// 1.1.0 adds the optional `engine_info` block recording the real detector/recognizer
/// and execution provider that produced the page.
inline constexpr const char* kOdmVersion = "1.1.0";
inline constexpr int kOdmMajor = 1;

enum class BlockType : int {
  Heading = 0,
  Paragraph = 1,
  List = 2,
  Formula = 3,
  Table = 4,
  Image = 5,
  Annotation = 6,
};

const char* to_string(BlockType type);
BlockType block_type_from_string(std::string_view s);

/// One recognized text unit (character group, word, or line). All geometry is in
/// original-image pixel coordinates; `quad` keeps the (possibly rotated) region.
struct TextNode {
  std::string id;
  /// Text as produced by the OCR engine; never overwritten by edits.
  std::string original_text;
  /// Current text shown to the user (equals original_text until edited).
  std::string text;
  /// Raw confidence reported by the engine in [0, 1].
  double confidence = 0.0;
  /// Calibrated confidence in [0, 1] (see engine/confidence).
  double calibrated_confidence = 0.0;
  ConfidenceLevel confidence_level = ConfidenceLevel::High;
  TextKind kind = TextKind::Other;
  int page_index = 0;
  Rect bbox;
  std::vector<Point> quad;
  /// Id of the layout block (paragraph/heading/list/formula) this node belongs to.
  std::string block_id;
  /// Heading level 0 = none, 1..6 = heading depth.
  int heading_level = 0;
  /// Indentation level for list items (-1 = not a list).
  int list_level = -1;
  bool ordered_list = false;
  int list_number = 0;
  /// Style flags derived from layout analysis or user edits.
  bool bold = false;
  bool italic = false;
  bool underline = false;
  bool strikethrough = false;
  /// True when the original paper note really had a highlighter mark. Exporters must
  /// preserve this; it is completely independent from `needs_review`.
  bool original_highlighter = false;
  /// True when the value differs from the original OCR output because a human edited it.
  bool human_edited = false;
  /// True when a human confirmed the text (clears the review highlight).
  bool confirmed = false;
  /// True when calibrated confidence is below the review threshold.
  bool needs_review = false;
  std::string model_id;
  std::string backend;
};

/// A layout block groups text nodes and carries structure (heading/list/formula/table).
struct LayoutBlock {
  std::string id;
  BlockType type = BlockType::Paragraph;
  Rect bbox;
  std::vector<std::string> node_ids;
  /// Heading level (1..6) or list nesting level (0..) depending on `type`.
  int level = 0;
  bool ordered_list = false;
  /// LaTeX for Formula blocks (empty when the formula could not be recognized).
  std::string formula_latex;
  /// True when a formula/formula-like block could not be recognized and the original
  /// image region must be kept for user review instead of inventing content.
  bool unrecognized = false;
  /// Row-major cell text for table blocks.
  std::vector<std::vector<std::string>> table_cells;
};

/// Per-page coordinate mapping between original and processed images.
struct CoordinateMap {
  /// Affine transform from original image pixels to processed image pixels.
  Affine original_to_processed;
  /// Inverse transform (processed -> original). Filled by `recompute_inverse()`.
  Affine processed_to_original;
  int original_width = 0;
  int original_height = 0;
  int processed_width = 0;
  int processed_height = 0;

  void recompute_inverse();
};

struct Page {
  int index = 0;
  /// Relative paths inside the document bundle (never absolute machine paths).
  std::string original_image;
  std::string processed_image;
  double width = 0.0;
  double height = 0.0;
  CoordinateMap coordinates;
  std::vector<LayoutBlock> blocks;
  std::vector<TextNode> nodes;

  TextNode* find_node(std::string_view id);
  const TextNode* find_node(std::string_view id) const;
  LayoutBlock* find_block(std::string_view id);
  const LayoutBlock* find_block(std::string_view id) const;
};

struct Metadata {
  std::string title;
  std::string created_at;
  std::string updated_at;
  std::string app_version = "0.1.0";
  std::string source_type = "image";  // image | pdf | pdf_text
  std::string source_name;
};

struct EditRecord {
  std::string timestamp;
  int page_index = 0;
  std::string node_id;
  std::string action;  // edit | confirm | unconfirm
  std::string old_text;
  std::string new_text;
  /// State before the action, so undo can restore review flags exactly.
  bool old_confirmed = false;
  bool old_needs_review = false;
  bool old_human_edited = false;
};

struct ConfidenceInfo {
  bool calibrated = false;
  /// Calibrator identifier used for this document, empty if identity.
  std::string calibrator_id;
  int high_count = 0;
  int medium_count = 0;
  int low_count = 0;
  int very_low_count = 0;
  int review_count = 0;
};

/// Records which neural engines actually produced the document (plan 6.2 / 11).
/// Never the requested backend: the pipeline fills it from the live objects.
struct EngineInfo {
  std::string detector_id;
  std::string recognizer_id;
  /// Backend string including the execution provider, e.g. "onnxruntime:cuda".
  std::string backend;
  std::string provider;
  /// Non-empty when a requested provider was unavailable and CPU ran instead.
  std::string fallback_reason;
};

struct ExportSettings {
  /// Default false: confidence highlights never leak into exported documents.
  bool include_review_highlights = false;
  /// True keeps the original page geometry (layout-priority export).
  bool preserve_layout = false;
  /// Export formulas as editable LaTeX/OMML where possible.
  bool formulas_as_objects = true;
  std::string pdf_font_path;
};

/// Root of the OCR Document Model shared by Android and Windows.
struct Document {
  std::string odm_version = kOdmVersion;
  Metadata metadata;
  std::vector<Page> pages;
  ConfidenceInfo confidence_info;
  EngineInfo engine_info;
  std::vector<EditRecord> edit_history;
  ExportSettings export_settings;

  /// Runtime-only redo stack; never serialized.
  std::vector<EditRecord> redo_stack_;


  std::vector<TextNode*> all_nodes();
  std::vector<const TextNode*> all_nodes() const;
  TextNode* find_node(int page_index, std::string_view node_id);

  /// Apply a user edit. Keeps `original_text` untouched and appends to edit_history.
  bool apply_edit(int page_index, const std::string& node_id, const std::string& new_text,
                  std::string timestamp = {});
  /// Mark a node as confirmed by a human (clears needs_review and keeps a record).
  bool confirm_node(int page_index, const std::string& node_id, std::string timestamp = {});
  /// Undo the most recent edit/confirm action, restoring the previous state.
  bool undo_last_action();
  /// Redo the most recently undone action. Any new edit/confirm clears the redo stack.
  bool redo_last_action();
  bool can_redo() const { return !redo_stack_.empty(); }
  /// Confirms every node that is currently flagged for review (batch review, plan 10.2).
  /// Returns the number of nodes confirmed.
  int confirm_all_review_nodes(const std::string& timestamp = {});

  /// Recompute ConfidenceInfo counters from the current pages.
  void refresh_confidence_info();

  /// Serialize to JSON (UTF-8, stable field names).
  std::string to_json(int indent = 2) const;
  /// Parse from JSON, applying schema migrations when possible.
  static Document from_json(const std::string& json_text);
};

/// Lower-level helpers exposed for tests and tools.
std::string to_json_string(const Document& doc, int indent = 2);

}  // namespace ocrpro::odm
