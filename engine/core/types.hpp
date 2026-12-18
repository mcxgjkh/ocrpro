#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ocrpro {

/// Integer pixel size.
struct Size {
  int width = 0;
  int height = 0;
};

/// Axis-aligned bounding box in image pixel coordinates (origin top-left, y down).
struct Rect {
  double x = 0.0;
  double y = 0.0;
  double w = 0.0;
  double h = 0.0;

  constexpr double left() const { return x; }
  constexpr double top() const { return y; }
  constexpr double right() const { return x + w; }
  constexpr double bottom() const { return y + h; }
  constexpr double area() const { return w > 0 && h > 0 ? w * h : 0.0; }
  constexpr double center_x() const { return x + w / 2.0; }
  constexpr double center_y() const { return y + h / 2.0; }

  constexpr bool empty() const { return w <= 0.0 || h <= 0.0; }

  constexpr Rect intersection(const Rect& o) const {
    const double x0 = x > o.x ? x : o.x;
    const double y0 = y > o.y ? y : o.y;
    const double x1 = right() < o.right() ? right() : o.right();
    const double y1 = bottom() < o.bottom() ? bottom() : o.bottom();
    if (x1 <= x0 || y1 <= y0) return {};
    return {x0, y0, x1 - x0, y1 - y0};
  }

  constexpr Rect united(const Rect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    const double x0 = x < o.x ? x : o.x;
    const double y0 = y < o.y ? y : o.y;
    const double x1 = right() > o.right() ? right() : o.right();
    const double y1 = bottom() > o.bottom() ? bottom() : o.bottom();
    return {x0, y0, x1 - x0, y1 - y0};
  }

  constexpr bool contains(double px, double py) const {
    return px >= x && py >= y && px <= right() && py <= bottom();
  }

  constexpr double iou(const Rect& o) const {
    const double inter = intersection(o).area();
    const double uni = area() + o.area() - inter;
    return uni > 0.0 ? inter / uni : 0.0;
  }
};

/// A point in image pixel coordinates.
struct Point {
  double x = 0.0;
  double y = 0.0;
};

/// 2D affine transform: [a c e; b d f; 0 0 1] (same convention as PDF / SVG matrices).
struct Affine {
  double a = 1.0, b = 0.0, c = 0.0, d = 1.0, e = 0.0, f = 0.0;

  Point apply(const Point& p) const { return {a * p.x + c * p.y + e, b * p.x + d * p.y + f}; }
  Rect apply(const Rect& r) const {
    const Point p1 = apply(Point{r.left(), r.top()});
    const Point p2 = apply(Point{r.right(), r.top()});
    const Point p3 = apply(Point{r.left(), r.bottom()});
    const Point p4 = apply(Point{r.right(), r.bottom()});
    const double x0 = std::min({p1.x, p2.x, p3.x, p4.x});
    const double y0 = std::min({p1.y, p2.y, p3.y, p4.y});
    const double x1 = std::max({p1.x, p2.x, p3.x, p4.x});
    const double y1 = std::max({p1.y, p2.y, p3.y, p4.y});
    return {x0, y0, x1 - x0, y1 - y0};
  }
};

/// Confidence bucket after calibration.
enum class ConfidenceLevel : int {
  High = 0,
  Medium = 1,
  Low = 2,
  VeryLow = 3,
};

const char* to_string(ConfidenceLevel level);
ConfidenceLevel confidence_level_from_string(std::string_view s);

/// Language / content type tag carried by each node.
enum class TextKind : int {
  Chinese = 0,
  English = 1,
  Mixed = 2,
  Formula = 3,
  Number = 4,
  Other = 5,
};

const char* to_string(TextKind kind);
TextKind text_kind_from_string(std::string_view s);

/// Severity for diagnostics and errors.
enum class ErrorCode : int {
  Ok = 0,
  InvalidArgument,
  NotFound,
  IoError,
  ParseError,
  UnsupportedVersion,
  NotAvailable,
  Cancelled,
  Internal,
};

const char* to_string(ErrorCode code);

}  // namespace ocrpro
