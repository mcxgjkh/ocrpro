#include "layout/layout_analyzer.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <cmath>
#include <numeric>
#include <regex>

namespace ocrpro::layout {

namespace {

std::string trim(const std::string& s) {
  const auto first = s.find_first_not_of(" \t\r\n\u3000");
  if (first == std::string::npos) return {};
  const auto last = s.find_last_not_of(" \t\r\n\u3000");
  return s.substr(first, last - first + 1);
}

bool has_cjk(const std::string& s) {
  for (unsigned char c : s) {
    if (c >= 0xE0) return true;  // coarse UTF-8 CJK leading byte check
  }
  return false;
}

bool looks_like_formula(const std::string& text, TextKind kind) {
  if (kind == TextKind::Formula) return true;
  const std::string t = trim(text);
  if (t.empty() || t.size() > 80) return false;
  // Explicit LaTeX signals are always formulas.
  if (t.find("\\frac") != std::string::npos || t.find("\\sqrt") != std::string::npos) return true;

  if (t.find('=') != std::string::npos) {
    // Real vocabulary notes use "=" as synonym separator ("despair = hopelessness").
    // Treat a line with CJK as prose/notes, not a standalone formula.
    if (has_cjk(t)) return false;
    // Tokenize on whitespace and common separators; require short math-like tokens.
    std::vector<std::string> tokens;
    std::string cur;
    auto flush = [&]() {
      if (!cur.empty()) {
        tokens.push_back(cur);
        cur.clear();
      }
    };
    for (unsigned char c : t) {
      if (std::isalnum(c)) {
        cur.push_back(static_cast<char>(c));
      } else {
        flush();
      }
    }
    flush();
    if (tokens.empty() || tokens.size() > 10) return false;
    for (const auto& tok : tokens) {
      if (tok.size() > 4) return false;  // English words/synonyms are longer
    }
    // Must contain a digit or a math operator (not just "a = b" words is still allowed
    // when both sides are single-letter symbols).
    bool has_digit = false;
    bool has_operator = false;
    for (unsigned char c : t) {
      if (std::isdigit(c)) has_digit = true;
      if (c == '^' || c == '/' || c == '*' || c == '+' || c == '(' || c == ')') has_operator = true;
    }
    if (has_digit || has_operator) return true;
    return tokens.size() <= 4;  // e.g. "F = ma", "v = s"
  }

  if (t.find("\xE2\x86\x92") != std::string::npos) return false;  // arrow note
  if (t.find('^') != std::string::npos && !has_cjk(t)) return true;
  // Short symbolic line made only of math-ish characters.
  bool has_symbol = false;
  bool only_symbols = true;
  for (unsigned char c : t) {
    if (c == ' ') continue;
    if (std::isdigit(c) || std::isalpha(c)) continue;
    if (c >= 0x80) {
      only_symbols = false;
      continue;
    }
    if (c == '=' || c == '+' || c == '-' || c == '*' || c == '/' || c == '^' || c == '(' ||
        c == ')' || c == '<' || c == '>' || c == '%' || c == '[' || c == ']' || c == '{' ||
        c == '}') {
      has_symbol = true;
    } else {
      only_symbols = false;
    }
  }
  return has_symbol && only_symbols && std::count(t.begin(), t.end(), ' ') >= 1 && t.size() <= 24;
}

}  // namespace

namespace {

bool starts_with_any(const std::string& text, std::initializer_list<std::string_view> prefixes) {
  for (const auto p : prefixes) {
    if (text.size() >= p.size() && text.compare(0, p.size(), p.data(), p.size()) == 0) return true;
  }
  return false;
}

bool is_ascii_digit(char c) { return c >= '0' && c <= '9'; }

/// Parse leading ASCII digits; returns count and value.
size_t parse_leading_digits(const std::string& s, int* value) {
  size_t i = 0;
  int v = 0;
  while (i < s.size() && is_ascii_digit(s[i]) && i < 4) {
    v = v * 10 + (s[i] - '0');
    ++i;
  }
  if (value) *value = v;
  return i;
}

}  // namespace

LineClassification classify_line(const std::string& raw_text, TextKind kind, double width,
                                 double column_width, const LayoutOptions& options) {
  LineClassification c;
  const std::string text = trim(raw_text);
  if (text.empty()) return c;

  if (looks_like_formula(text, kind)) {
    c.block_type = odm::BlockType::Formula;
    return c;
  }

  const bool short_line =
      options.heading_max_width_ratio <= 0.0 || width <= 0.0 || column_width <= 0.0 ||
      width <= column_width * options.heading_max_width_ratio;
  // UTF-8 multibyte-aware check for sentence-ending punctuation. Using string
  // suffixes avoids multi-byte character literals, which clang/NDK rejects.
  auto ends_with = [&](std::string_view suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
  };
  const bool ends_sentence = !text.empty() &&
                             (ends_with(".") || ends_with(",") || ends_with(";") ||
                              ends_with("\u3002") || ends_with("\uFF0C") ||
                              ends_with("\uFF1B") || ends_with("\uFF1A"));

  // ----- Headings ---------------------------------------------------------
  if (short_line && !ends_sentence && text.size() <= 120) {
    static const std::initializer_list<std::string_view> kCnNums = {
        "一", "二", "三", "四", "五", "六", "七", "八", "九", "十", "十一", "十二"};
    // Chinese numbered headings "一、" "二." etc.
    for (const auto num : kCnNums) {
      const std::string prefix(num);
      if (text.rfind(prefix, 0) == 0) {
        const size_t after = prefix.size();
        if (text.compare(after, 3, "、") == 0 || text.compare(after, 1, ".") == 0 ||
            text.compare(after, 3, "．") == 0) {
          c.block_type = odm::BlockType::Heading;
          c.heading_level = 1;
          return c;
        }
      }
    }
    // "第一章/节/课/讲/篇 ..."
    if (text.rfind("第", 0) == 0) {
      const size_t limit = std::min<size_t>(text.size(), 30);
      if (text.find("章", 0) < limit || text.find("节", 0) < limit ||
          text.find("课", 0) < limit || text.find("讲", 0) < limit ||
          text.find("篇", 0) < limit) {
        c.block_type = odm::BlockType::Heading;
        c.heading_level = 1;
        return c;
      }
    }
    // "（一）..." or "(一)..."
    if (text.rfind("（", 0) == 0 || text.rfind("(", 0) == 0) {
      const size_t open_len = text.rfind("（", 0) == 0 ? 3 : 1;
      for (const auto num : kCnNums) {
        const std::string body = std::string(num);
        const size_t pos = open_len;
        if (text.compare(pos, body.size(), body) == 0) {
          const size_t close_pos = pos + body.size();
          if (text.compare(close_pos, 3, "）") == 0 || text.compare(close_pos, 1, ")") == 0) {
            c.block_type = odm::BlockType::Heading;
            c.heading_level = 2;
            return c;
          }
        }
      }
    }
    // "1.2 ..." / "1.2.3 ..."
    {
      int major = 0;
      const size_t d1 = parse_leading_digits(text, &major);
      if (d1 > 0 && d1 + 1 < text.size() && text[d1] == '.' &&
          is_ascii_digit(text[d1 + 1])) {
        size_t p = d1 + 1;
        while (p < text.size() && (is_ascii_digit(text[p]) || text[p] == '.')) ++p;
        if (p < text.size() && (text[p] == ' ' || text[p] == '\t')) {
          c.block_type = odm::BlockType::Heading;
          c.heading_level = 3;
          return c;
        }
      }
    }
  }

  // ----- Lists ------------------------------------------------------------
  // Bullets (ASCII and common CJK bullet glyphs, literal prefix match).
  if (starts_with_any(text, {"- ", "* ", "\t- ", "\t* ", "• ", "· ", "● ", "○ ", "▪ ", "■ "}) ||
      (text.size() >= 2 && (text[0] == '-' || text[0] == '*') &&
       (text[1] == ' ' || text[1] == '\t'))) {
    c.block_type = odm::BlockType::List;
    c.ordered_list = false;
    c.list_level = 0;
    return c;
  }
  // 1. / 1) / 1、 numbered items.
  {
    int number = 0;
    const size_t d = parse_leading_digits(text, &number);
    if (d > 0 && number > 0 && d < text.size()) {
      if ((text[d] == '.' || text[d] == ')') && d + 1 < text.size() &&
          (text[d + 1] == ' ' || text[d + 1] == '\t')) {
        c.block_type = odm::BlockType::List;
        c.ordered_list = true;
        c.list_number = number;
        c.list_level = 0;
        return c;
      }
      if (text.compare(d, 3, "、") == 0) {
        c.block_type = odm::BlockType::List;
        c.ordered_list = true;
        c.list_number = number;
        c.list_level = 0;
        return c;
      }
    }
  }
  // （1） / (1) numbered items.
  if (!text.empty() && (text.rfind("（", 0) == 0 || text.rfind("(", 0) == 0)) {
    const size_t open_len = text.rfind("（", 0) == 0 ? 3 : 1;
    int number = 0;
    const size_t d = parse_leading_digits(text.substr(open_len), &number);
    if (d > 0 && number > 0) {
      const size_t close_pos = open_len + d;
      if (text.compare(close_pos, 3, "）") == 0 || text.compare(close_pos, 1, ")") == 0) {
        c.block_type = odm::BlockType::List;
        c.ordered_list = true;
        c.list_number = number;
        c.list_level = 0;
        return c;
      }
    }
  }
  // Circled numbers ①..⑩.
  if (starts_with_any(text, {"①", "②", "③", "④", "⑤", "⑥", "⑦", "⑧", "⑨", "⑩"})) {
    c.block_type = odm::BlockType::List;
    c.ordered_list = true;
    c.list_number = 1;
    c.list_level = 0;
    return c;
  }
  return c;
}

std::vector<int> reading_order(const std::vector<Rect>& rects) {
  const int n = static_cast<int>(rects.size());
  std::vector<int> result;
  result.reserve(static_cast<size_t>(n));
  if (n == 0) return result;

  std::function<void(std::vector<int>)> recurse = [&](std::vector<int> ids) {
    if (ids.empty()) return;
    if (ids.size() == 1) {
      result.push_back(ids[0]);
      return;
    }
    // 1. Horizontal gap (sections stacked vertically) via y-interval sweep.
    std::vector<int> by_y = ids;
    std::sort(by_y.begin(), by_y.end(), [&](int a, int b) {
      return rects[static_cast<size_t>(a)].y < rects[static_cast<size_t>(b)].y;
    });
    double best_gap = 0.0;
    size_t best_split = 0;  // number of ids in top group
    double max_bottom = rects[static_cast<size_t>(by_y[0])].bottom();
    for (size_t i = 1; i < by_y.size(); ++i) {
      const Rect& r = rects[static_cast<size_t>(by_y[i])];
      const double gap = r.y - max_bottom;
      if (gap > best_gap) {
        best_gap = gap;
        best_split = i;
      }
      max_bottom = std::max(max_bottom, r.bottom());
    }
    std::vector<double> heights;
    heights.reserve(ids.size());
    for (int id : ids) heights.push_back(rects[static_cast<size_t>(id)].h);
    std::sort(heights.begin(), heights.end());
    const double median_h = heights[heights.size() / 2];
    if (best_gap >= std::max(8.0, median_h * 1.1) && best_split > 0) {
      std::vector<int> top(by_y.begin(), by_y.begin() + static_cast<long>(best_split));
      std::vector<int> bottom(by_y.begin() + static_cast<long>(best_split), by_y.end());
      recurse(std::move(top));
      recurse(std::move(bottom));
      return;
    }

    // 2. Vertical gap (columns side by side) via x-interval sweep.
    std::vector<int> by_x = ids;
    std::sort(by_x.begin(), by_x.end(), [&](int a, int b) {
      return rects[static_cast<size_t>(a)].x < rects[static_cast<size_t>(b)].x;
    });
    double best_vgap = 0.0;
    size_t best_vsplit = 0;
    double max_right = rects[static_cast<size_t>(by_x[0])].right();
    for (size_t i = 1; i < by_x.size(); ++i) {
      const Rect& r = rects[static_cast<size_t>(by_x[i])];
      const double gap = r.x - max_right;
      if (gap > best_vgap) {
        best_vgap = gap;
        best_vsplit = i;
      }
      max_right = std::max(max_right, r.right());
    }
    const double min_col_gap = std::max(24.0, median_h * 1.7);
    if (best_vgap >= min_col_gap && best_vsplit > 0) {
      std::vector<int> left(by_x.begin(), by_x.begin() + static_cast<long>(best_vsplit));
      std::vector<int> right(by_x.begin() + static_cast<long>(best_vsplit), by_x.end());
      recurse(std::move(left));
      recurse(std::move(right));
      return;
    }

    // 3. Fallback: top-to-bottom, left-to-right within overlapping rows.
    std::sort(ids.begin(), ids.end(), [&](int a, int b) {
      const Rect& ra = rects[static_cast<size_t>(a)];
      const Rect& rb = rects[static_cast<size_t>(b)];
      const double overlap = std::min(ra.bottom(), rb.bottom()) - std::max(ra.y, rb.y);
      if (overlap > std::min(ra.h, rb.h) * 0.5) return ra.x < rb.x;
      return ra.y < rb.y;
    });
    for (int id : ids) result.push_back(id);
  };

  std::vector<int> all(static_cast<size_t>(n));
  std::iota(all.begin(), all.end(), 0);
  recurse(std::move(all));
  return result;
}

void apply_layout(odm::Page& page, const LayoutOptions& options) {
  if (page.nodes.empty()) {
    page.blocks.clear();
    return;
  }
  // 1. Reading order.
  std::vector<Rect> rects;
  rects.reserve(page.nodes.size());
  for (const auto& n : page.nodes) rects.push_back(n.bbox);
  const auto order = reading_order(rects);
  std::vector<odm::TextNode> ordered;
  ordered.reserve(page.nodes.size());
  for (int idx : order) ordered.push_back(page.nodes[static_cast<size_t>(idx)]);
  page.nodes = std::move(ordered);

  // 2. Assign ids and estimate body column geometry.
  for (size_t i = 0; i < page.nodes.size(); ++i) {
    auto& n = page.nodes[i];
    n.page_index = page.index;
    if (n.id.empty()) n.id = "p" + std::to_string(page.index) + "_n" + std::to_string(i + 1);
  }
  std::vector<double> lefts;
  double max_right = 0.0;
  for (const auto& n : page.nodes) {
    lefts.push_back(n.bbox.x);
    max_right = std::max(max_right, n.bbox.right());
  }
  std::sort(lefts.begin(), lefts.end());
  const double body_left = lefts[lefts.size() / 4];  // first quartile resists headings/indents
  const double column_width = std::max(1.0, max_right - body_left);

  // 3. Classify lines.
  std::vector<LineClassification> classes;
  classes.reserve(page.nodes.size());
  for (auto& n : page.nodes) {
    n.heading_level = 0;
    n.list_level = -1;
    n.ordered_list = false;
    n.list_number = 0;
    LineClassification c = classify_line(n.text, n.kind, n.bbox.w, column_width, options);
    if (c.block_type == odm::BlockType::List) {
      // Indentation adds nested list levels.
      const double indent = std::max(0.0, n.bbox.x - body_left);
      const int extra = std::min(3, static_cast<int>(std::lround(indent / std::max(12.0, options.indent_unit))));
      c.list_level += std::max(0, extra - 1);
      if (c.list_level < 0) c.list_level = 0;
    }
    n.heading_level = c.heading_level;
    n.list_level = c.list_level;
    n.ordered_list = c.ordered_list;
    n.list_number = c.list_number;
    classes.push_back(c);
  }

  // 4. Group into layout blocks.
  page.blocks.clear();
  auto new_block = [&](odm::BlockType type) -> odm::LayoutBlock& {
    odm::LayoutBlock b;
    b.id = "b" + std::to_string(page.blocks.size() + 1);
    b.type = type;
    page.blocks.push_back(b);
    return page.blocks.back();
  };

  size_t i = 0;
  while (i < page.nodes.size()) {
    const auto& n = page.nodes[i];
    const auto& c = classes[i];
    if (c.block_type == odm::BlockType::Heading) {
      auto& b = new_block(odm::BlockType::Heading);
      b.level = c.heading_level;
      b.bbox = n.bbox;
      b.node_ids.push_back(n.id);
      page.nodes[i].block_id = b.id;
      ++i;
    } else if (c.block_type == odm::BlockType::Formula) {
      auto& b = new_block(odm::BlockType::Formula);
      b.bbox = n.bbox;
      b.node_ids.push_back(n.id);
      page.nodes[i].block_id = b.id;
      ++i;
    } else if (c.block_type == odm::BlockType::List) {
      auto& b = new_block(odm::BlockType::List);
      b.ordered_list = c.ordered_list;
      b.level = c.list_level;
      b.bbox = Rect{};
      const bool ordered = c.ordered_list;
      size_t j = i;
      while (j < page.nodes.size() && classes[j].block_type == odm::BlockType::List &&
             classes[j].ordered_list == ordered) {
        const auto& item = page.nodes[j];
        if (j > i) {
          const auto& prev = page.nodes[j - 1];
          const double gap = item.bbox.y - prev.bbox.bottom();
          if (gap > std::max(10.0, prev.bbox.h * 2.5)) break;
        }
        b.bbox = b.bbox.united(item.bbox);
        b.node_ids.push_back(item.id);
        page.nodes[j].block_id = b.id;
        ++j;
      }
      i = j;
    } else {
      auto& b = new_block(odm::BlockType::Paragraph);
      b.bbox = n.bbox;
      b.node_ids.push_back(n.id);
      page.nodes[i].block_id = b.id;
      size_t j = i + 1;
      double prev_bottom = n.bbox.bottom();
      double prev_height = n.bbox.h;
      double prev_left = n.bbox.x;
      while (j < page.nodes.size() && classes[j].block_type == odm::BlockType::Paragraph) {
        const auto& next = page.nodes[j];
        const double gap = next.bbox.y - prev_bottom;
        const double max_gap = std::max(6.0, prev_height * options.paragraph_gap_ratio);
        const double indent_delta = std::abs(next.bbox.x - prev_left);
        // Indent jump or large gap breaks the paragraph.
        if (gap > max_gap || indent_delta > std::max(24.0, options.indent_unit)) break;
        b.bbox = b.bbox.united(next.bbox);
        b.node_ids.push_back(next.id);
        page.nodes[j].block_id = b.id;
        prev_bottom = next.bbox.bottom();
        prev_height = std::max(1.0, 0.5 * (prev_height + next.bbox.h));
        prev_left = next.bbox.x;
        ++j;
      }
      i = j;
    }
  }
}

}  // namespace ocrpro::layout
