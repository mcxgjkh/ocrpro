#pragma once

#include <string>
#include <vector>

#include "core/types.hpp"

namespace ocrpro::language {

/// Character-level script statistics of a text string. Counting is done on decoded
/// UTF-8 code points; nothing is translated, normalized or reordered.
struct ScriptProfile {
  int total = 0;        // counted characters (excluding whitespace)
  int cjk = 0;          // Han ideographs + CJK punctuation
  int latin = 0;        // ASCII letters
  int digit = 0;        // ASCII digits
  int punctuation = 0;  // ASCII punctuation / symbols
  int other = 0;        // everything else (Greek, math symbols, emoji, ...)

  double cjk_ratio() const { return total > 0 ? static_cast<double>(cjk) / total : 0.0; }
  double latin_ratio() const { return total > 0 ? static_cast<double>(latin) / total : 0.0; }
};

/// Computes script statistics without modifying the text.
ScriptProfile analyze_script(const std::string& text);

/// Routing decision for one region (plan 3.4). `hint` is an optional caller
/// supplied language tag ("zh" | "en" | "mixed"); an explicit hint wins only when
/// the recognized text does not contradict it.
struct RouteDecision {
  TextKind kind = TextKind::Other;
  /// "zh" | "en" | "mixed" | "formula" | "number" | "unknown"
  std::string language;
  /// True when the text contains both CJK and Latin/digit content, i.e. the region
  /// must be handled by a multilingual model and never split or translated.
  bool multilingual = false;
  /// True when the decision is confident enough to select a specialized model.
  bool confident = false;
  std::string reason;
};

RouteDecision route_text(const std::string& text, const std::string& hint = {});

/// True when two candidate texts disagree in a way that must lower confidence
/// (different characters, not merely different spacing).
bool texts_disagree(const std::string& a, const std::string& b);

/// Confidence multiplier applied when models disagree (plan 3.4: lower confidence
/// and keep the original image region; never silently pick a winner).
double disagreement_factor();

}  // namespace ocrpro::language
