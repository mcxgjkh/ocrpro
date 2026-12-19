#pragma once

#include <vector>

#include "document/odm.hpp"
#include "layout/onnx_layout_detector.hpp"

namespace ocrpro::layout {

/// Rebuilds page blocks from neural layout regions (plan 4.1).
///
/// Nodes are assigned to the region that contains their centre; unassigned nodes keep
/// a paragraph block so nothing is silently dropped. Reading order follows the regions
/// (top-to-bottom, left-to-right) and the node order inside each block.
void apply_neural_layout(odm::Page& page, const std::vector<LayoutRegion>& regions);

}  // namespace ocrpro::layout
