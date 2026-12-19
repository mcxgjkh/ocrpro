#include "language/language_router.hpp"

#include <algorithm>
#include <cctype>

namespace ocrpro::language {

namespace {

/// Decodes one UTF-8 code point starting at `i`; advances `i` past it.
/// Invalid bytes are consumed one at a time and counted as "other".
uint32_t next_code_point(const std::string& text, size_t& i) {
  const unsigned char c = static_cast<unsigned char>(text[i]);
  size_t extra = 0;
  uint32_t cp = c;
  if (c < 0x80) {
    ++i;
    return cp;
  } else if ((c & 0xE0) == 0xC0) {
    extra = 1;
    cp = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    extra = 2;
    cp = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    extra = 3;
    cp = c & 0x07;
  } else {
    ++i;
    return 0xFFFD;  // invalid lead byte
  }
  if (i + extra >= text.size()) {
    ++i;
    return 0xFFFD;  // truncated sequence
  }
  for (size_t k = 1; k <= extra; ++k) {
    const unsigned char cc = static_cast<unsigned char>(text[i + k]);
    if ((cc & 0xC0) != 0x80) {
      ++i;
      return 0xFFFD;
    }
    cp = (cp << 6) | (cc & 0x3F);
  }
  i += extra + 1;
  return cp;
}

bool is_cjk(uint32_t cp) {
  return (cp >= 0x4E00 && cp <= 0x9FFF) ||    // CJK Unified Ideographs
         (cp >= 0x3400 && cp <= 0x4DBF) ||    // Extension A
         (cp >= 0x3000 && cp <= 0x303F) ||    // CJK punctuation
         (cp >= 0xFF00 && cp <= 0xFFEF);      // Fullwidth forms
}

bool is_math_symbol(uint32_t cp) {
  return (cp >= 0x2200 && cp <= 0x22FF) ||    // Mathematical operators
         (cp >= 0x0370 && cp <= 0x03FF) ||    // Greek
         (cp >= 0x2190 && cp <= 0x21FF);      // Arrows
}

std::string strip_whitespace(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (!std::isspace(static_cast<unsigned char>(c))) out.push_back(c);
  }
  return out;
}

}  // namespace

ScriptProfile analyze_script(const std::string& text) {
  ScriptProfile profile;
  size_t i = 0;
  while (i < text.size()) {
    const uint32_t cp = next_code_point(text, i);
    if (cp == 0xFFFD) {
      ++profile.other;
      ++profile.total;
      continue;
    }
    if (cp < 0x80) {
      const char c = static_cast<char>(cp);
      if (std::isspace(static_cast<unsigned char>(c))) continue;
      ++profile.total;
      if (std::isalpha(static_cast<unsigned char>(c))) {
        ++profile.latin;
      } else if (std::isdigit(static_cast<unsigned char>(c))) {
        ++profile.digit;
      } else {
        ++profile.punctuation;
      }
      continue;
    }
    if (is_cjk(cp)) {
      ++profile.cjk;
      ++profile.total;
      continue;
    }
    ++profile.other;
    ++profile.total;
  }
  return profile;
}

RouteDecision route_text(const std::string& text, const std::string& hint) {
  RouteDecision decision;
  const ScriptProfile p = analyze_script(text);
  if (p.total == 0) {
    decision.kind = TextKind::Other;
    decision.language = "unknown";
    decision.reason = "empty text";
    return decision;
  }
  const bool has_cjk = p.cjk > 0;
  const bool has_latin = p.latin > 0;
  const bool has_digit = p.digit > 0;
  decision.multilingual = has_cjk && (has_latin || has_digit);

  if (decision.multilingual) {
    decision.kind = TextKind::Mixed;
    decision.language = "mixed";
    decision.confident = p.cjk >= 2 && (p.latin + p.digit) >= 1;
    decision.reason = "CJK and Latin/digit content in one region";
  } else if (has_cjk) {
    decision.kind = TextKind::Chinese;
    decision.language = "zh";
    decision.confident = p.cjk >= 2;
    decision.reason = "CJK only";
  } else if (has_latin) {
    decision.kind = TextKind::English;
    decision.language = "en";
    decision.confident = p.latin >= 3;
    decision.reason = "Latin letters only";
  } else if (has_digit) {
    decision.kind = TextKind::Number;
    decision.language = "number";
    decision.confident = false;
    decision.reason = "digits only";
  } else {
    decision.kind = TextKind::Other;
    decision.language = "unknown";
    decision.confident = false;
    decision.reason = "no CJK/Latin/digit characters";
  }

  // An explicit hint is honoured only when it does not contradict the text, so a
  // wrong hint can never force a specialized model onto the wrong script.
  if (!hint.empty()) {
    if (hint == "mixed" && decision.multilingual) {
      decision.confident = true;
      decision.reason += "; confirmed by hint";
    } else if (hint == "zh" && decision.kind == TextKind::Chinese) {
      decision.confident = true;
      decision.reason += "; confirmed by hint";
    } else if (hint == "en" && decision.kind == TextKind::English) {
      decision.confident = true;
      decision.reason += "; confirmed by hint";
    } else {
      decision.reason += "; hint '" + hint + "' ignored (contradicts text)";
    }
  }
  return decision;
}

bool texts_disagree(const std::string& a, const std::string& b) {
  return strip_whitespace(a) != strip_whitespace(b);
}

double disagreement_factor() { return 0.6; }

}  // namespace ocrpro::language
