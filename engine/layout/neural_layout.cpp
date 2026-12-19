#include "layout/neural_layout.hpp"

#include <algorithm>
#include <cmath>

namespace ocrpro::layout {

namespace {

bool contains(const Rect& outer, double x, double y) {
  return x >= outer.x && x <= outer.x + outer.w && y >= outer.y && y <= outer.y + outer.h;
}

double overlap_area(const Rect& a, const Rect& b) {
  const double x = std::max(0.0, std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x));
  const double y = std::max(0.0, std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y));
  return x * y;
}

}  // namespace

void apply_neural_layout(odm::Page& page, const std::vector<LayoutRegion>& regions) {
  if (regions.empty()) return;
  // Keep the strongest regions first; drop regions fully contained in a stronger one.
  std::vector<LayoutRegion> ordered = regions;
  std::stable_sort(ordered.begin(), ordered.end(),
                   [](const LayoutRegion& a, const LayoutRegion& b) { return a.score > b.score; });
  std::vector<LayoutRegion> kept;
  for (const auto& candidate : ordered) {
    bool redundant = false;
    for (const auto& existing : kept) {
      const double inter = overlap_area(candidate.rect, existing.rect);
      const double area = std::max(1.0, candidate.rect.w * candidate.rect.h);
      if (inter / area > 0.85) {
        redundant = true;
        break;
      }
    }
    if (!redundant) kept.push_back(candidate);
  }
  // Reading order for regions: rows first, then columns.
  std::stable_sort(kept.begin(), kept.end(), [](const LayoutRegion& a, const LayoutRegion& b) {
    const double ay = a.rect.y + a.rect.h / 2;
    const double by = b.rect.y + b.rect.h / 2;
    if (std::abs(ay - by) > 0.5 * std::min(a.rect.h, b.rect.h)) return ay < by;
    return a.rect.x < b.rect.x;
  });

  page.blocks.clear();
  std::vector<std::vector<odm::TextNode*>> assigned(kept.size());
  std::vector<odm::TextNode*> unassigned;
  for (auto& node : page.nodes) {
    const double cx = node.bbox.x + node.bbox.w / 2;
    const double cy = node.bbox.y + node.bbox.h / 2;
    int best = -1;
    double best_overlap = 0.0;
    for (size_t i = 0; i < kept.size(); ++i) {
      if (!contains(kept[i].rect, cx, cy)) continue;
      const double overlap = overlap_area(node.bbox, kept[i].rect);
      if (overlap > best_overlap) {
        best_overlap = overlap;
        best = static_cast<int>(i);
      }
    }
    if (best >= 0) {
      assigned[static_cast<size_t>(best)].push_back(&node);
    } else {
      unassigned.push_back(&node);
    }
  }

  int block_counter = 0;
  int node_counter = 0;
  auto make_block = [&](const LayoutRegion& region, std::vector<odm::TextNode*>& nodes) {
    if (nodes.empty()) return;
    std::stable_sort(nodes.begin(), nodes.end(), [](const odm::TextNode* a, const odm::TextNode* b) {
      const double ay = a->bbox.y + a->bbox.h / 2;
      const double by = b->bbox.y + b->bbox.h / 2;
      if (std::abs(ay - by) > 0.5 * std::min(a->bbox.h, b->bbox.h)) return ay < by;
      return a->bbox.x < b->bbox.x;
    });
    odm::LayoutBlock block;
    block.id = "p" + std::to_string(page.index) + "_b" + std::to_string(++block_counter);
    block.type = odm::block_type_from_string(OnnxLayoutDetector::block_type_for_label(region.label));
    block.bbox = region.rect;
    for (auto* node : nodes) {
      node->id = "p" + std::to_string(page.index) + "_n" + std::to_string(++node_counter);
      node->page_index = page.index;
      node->block_id = block.id;
      node->heading_level = block.type == odm::BlockType::Heading ? 1 : 0;
      node->list_level = -1;
      block.node_ids.push_back(node->id);
    }
    page.blocks.push_back(std::move(block));
  };

  for (size_t i = 0; i < kept.size(); ++i) make_block(kept[i], assigned[i]);
  if (!unassigned.empty()) {
    LayoutRegion fallback;
    fallback.label = "text";
    fallback.score = 0.0;
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
    for (const auto* node : unassigned) {
      x0 = std::min(x0, node->bbox.x);
      y0 = std::min(y0, node->bbox.y);
      x1 = std::max(x1, node->bbox.x + node->bbox.w);
      y1 = std::max(y1, node->bbox.y + node->bbox.h);
    }
    fallback.rect = {x0, y0, x1 - x0, y1 - y0};
    make_block(fallback, unassigned);
  }
  // Reorder nodes to match the block order so downstream exporters keep reading order.
  std::vector<odm::TextNode> reordered;
  reordered.reserve(page.nodes.size());
  for (const auto& block : page.blocks) {
    for (const auto& id : block.node_ids) {
      auto it = std::find_if(page.nodes.begin(), page.nodes.end(),
                             [&](const odm::TextNode& n) { return n.id == id; });
      if (it != page.nodes.end()) reordered.push_back(*it);
    }
  }
  if (reordered.size() == page.nodes.size()) page.nodes = std::move(reordered);
}

}  // namespace ocrpro::layout
