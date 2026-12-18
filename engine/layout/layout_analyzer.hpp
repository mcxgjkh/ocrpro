#pragma once

#include <string>
#include <vector>

#include "document/odm.hpp"

namespace ocrpro::layout {

struct LayoutOptions {
  /// Vertical gap above this multiple of line height starts a new paragraph.
  double paragraph_gap_ratio = 1.35;
  /// Lines wider than this fraction of the text column are never headings.
  double heading_max_width_ratio = 0.85;
  /// Minimum gap (px) considered a column separator in XY-cut.
  double column_gap_min = 24.0;
  /// Minimum gap (px) considered a section separator in XY-cut.
  double row_gap_min = 8.0;
  /// Pixels per indentation level when no list marker is present.
  double indent_unit = 28.0;
};

/// Recomputes reading order, block structure, headings, lists and indentation for a
/// page in place. Nodes must already carry text, bbox and kind (typically straight
/// from recognition). Node and block ids are assigned when empty.
void apply_layout(odm::Page& page, const LayoutOptions& options = {});

/// Classify a single line. Exposed for unit tests and platform previews.
struct LineClassification {
  odm::BlockType block_type = odm::BlockType::Paragraph;
  int heading_level = 0;
  int list_level = -1;
  bool ordered_list = false;
  int list_number = 0;
};

LineClassification classify_line(const std::string& text, TextKind kind, double width,
                                 double column_width, const LayoutOptions& options = {});

/// Compute a reading-order permutation (indices into `rects`) using recursive XY-cut.
std::vector<int> reading_order(const std::vector<Rect>& rects);

}  // namespace ocrpro::layout
