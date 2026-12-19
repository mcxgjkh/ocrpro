#include "formula/latex_omml.hpp"

#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace ocrpro::exporter {

namespace {

std::string xml_escape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      default: out.push_back(c); break;
    }
  }
  return out;
}

std::string run_xml(const std::string& text) {
  return "<m:r><m:t xml:space=\"preserve\">" + xml_escape(text) + "</m:t></m:r>";
}

std::string upright_run(const std::string& text) {
  return "<m:r><m:rPr><m:sty m:val=\"p\"/></m:rPr><m:t>" + xml_escape(text) + "</m:t></m:r>";
}

const std::unordered_map<std::string, std::string>& symbol_table() {
  static const std::unordered_map<std::string, std::string> kSymbols = {
      {"alpha", "\u03b1"}, {"beta", "\u03b2"}, {"gamma", "\u03b3"}, {"delta", "\u03b4"},
      {"epsilon", "\u03b5"}, {"varepsilon", "\u03b5"}, {"zeta", "\u03b6"}, {"eta", "\u03b7"},
      {"theta", "\u03b8"}, {"lambda", "\u03bb"}, {"mu", "\u03bc"}, {"nu", "\u03bd"},
      {"xi", "\u03be"}, {"pi", "\u03c0"}, {"rho", "\u03c1"}, {"sigma", "\u03c3"},
      {"tau", "\u03c4"}, {"phi", "\u03c6"}, {"varphi", "\u03c6"}, {"chi", "\u03c7"},
      {"psi", "\u03c8"}, {"omega", "\u03c9"},
      {"Gamma", "\u0393"}, {"Delta", "\u0394"}, {"Theta", "\u0398"}, {"Lambda", "\u039b"},
      {"Pi", "\u03a0"}, {"Sigma", "\u03a3"}, {"Phi", "\u03a6"}, {"Psi", "\u03a8"},
      {"Omega", "\u03a9"},
      {"cdot", "\u22c5"}, {"times", "\u00d7"}, {"div", "\u00f7"}, {"pm", "\u00b1"},
      {"mp", "\u2213"}, {"le", "\u2264"}, {"leq", "\u2264"}, {"ge", "\u2265"},
      {"geq", "\u2265"}, {"ne", "\u2260"}, {"neq", "\u2260"}, {"approx", "\u2248"},
      {"equiv", "\u2261"}, {"sim", "\u223c"}, {"propto", "\u221d"}, {"infty", "\u221e"},
      {"to", "\u2192"}, {"rightarrow", "\u2192"}, {"leftarrow", "\u2190"},
      {"Rightarrow", "\u21d2"}, {"Leftarrow", "\u21d0"}, {"leftrightarrow", "\u2194"},
      {"partial", "\u2202"}, {"nabla", "\u2207"}, {"sum", "\u2211"}, {"prod", "\u220f"},
      {"int", "\u222b"}, {"oint", "\u222e"}, {"ldots", "\u2026"}, {"dots", "\u2026"},
      {"in", "\u2208"}, {"notin", "\u2209"}, {"subset", "\u2282"}, {"subseteq", "\u2286"},
      {"cup", "\u222a"}, {"cap", "\u2229"}, {"forall", "\u2200"}, {"exists", "\u2203"},
      {"angle", "\u2220"}, {"degree", "\u00b0"}, {"circ", "\u2218"}, {"prime", "\u2032"},
      {"perp", "\u22a5"}, {"parallel", "\u2225"}, {"therefore", "\u2234"},
      {"because", "\u2235"}, {"ll", "\u226a"}, {"gg", "\u226b"}, {"mid", "|"},
      {"ell", "\u2113"}, {"varrho", "\u03f1"}, {"vartheta", "\u03d1"}, {"varsigma", "\u03c2"},
      {"implies", "\u21d2"}, {"iff", "\u21d4"}, {"mapsto", "\u21a6"}, {"cdots", "\u22ef"},
      {"vdots", "\u22ee"}, {"ddots", "\u22f1"}, {"setminus", "\u2216"}, {"emptyset", "\u2205"},
      {"subseteq", "\u2286"}, {"supseteq", "\u2287"}, {"langle", "\u27e8"}, {"rangle", "\u27e9"},
      {"quad", ""}, {"qquad", ""}, {"limits", ""}, {"nolimits", ""},
  };
  return kSymbols;
}

bool is_function_name(const std::string& name) {
  static const std::unordered_map<std::string, bool> kFunctions = {
      {"sin", true}, {"cos", true}, {"tan", true}, {"cot", true}, {"sec", true},
      {"csc", true}, {"arcsin", true}, {"arccos", true}, {"arctan", true},
      {"sinh", true}, {"cosh", true}, {"tanh", true}, {"log", true}, {"ln", true},
      {"lg", true}, {"exp", true}, {"lim", true}, {"max", true}, {"min", true},
      {"det", true}, {"gcd", true}, {"deg", true},
  };
  return kFunctions.count(name) > 0;
}

class LatexParser {
 public:
  explicit LatexParser(const std::string& input) : s_(input) {}

  bool parse_all(std::string& body) {
    if (!parse_sequence(body, '\0')) return false;
    skip_space();
    if (pos_ != s_.size()) return false;
    merge_runs(body);
    return true;
  }

  bool parse(std::string& out) {
    std::string body;
    if (!parse_sequence(body, '\0')) return false;
    skip_space();
    if (pos_ != s_.size() || body.empty()) return false;
    merge_runs(body);
    out = "<m:oMath>" + body + "</m:oMath>";
    return true;
  }

 private:
  static constexpr int kMaxDepth = 48;
  static void merge_runs(std::string& body) {
    // Merge adjacent plain-text runs so "a+b" stays one run instead of three.
    const std::string kRunJoin = "</m:t></m:r><m:r><m:t xml:space=\"preserve\">";
    size_t at = 0;
    while ((at = body.find(kRunJoin, at)) != std::string::npos) {
      body.erase(at, kRunJoin.size());
    }
  }

  const std::string& s_;
  size_t pos_ = 0;
  int depth_ = 0;

  bool eof() const { return pos_ >= s_.size(); }
  char peek() const { return eof() ? '\0' : s_[pos_]; }

  void skip_space() {
    while (!eof() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) {
      ++pos_;
    }
  }

  // Parses a sequence until end (stop=='\0') or the given closing delimiter.
  bool parse_sequence(std::string& out, char stop) {
    if (++depth_ > kMaxDepth) return false;
    while (true) {
      skip_space();
      if (eof()) break;
      const char c = peek();
      if (stop != '\0' && c == stop) break;
      if (c == '}') return false;  // unbalanced brace
      if (c == '^' || c == '_') return false;  // script without base
      if (c == '&') return false;              // alignment environments unsupported
      std::string atom;
      if (!parse_atom(atom)) return false;
      skip_space();
      std::string sub, sup;
      bool has_sub = false, has_sup = false;
      while (!eof() && (peek() == '^' || peek() == '_')) {
        const char kind = s_[pos_++];
        std::string arg;
        if (!parse_argument(arg)) return false;
        if (arg.empty()) return false;
        if (kind == '^') {
          if (has_sup) return false;
          sup = arg;
          has_sup = true;
        } else {
          if (has_sub) return false;
          sub = arg;
          has_sub = true;
        }
        skip_space();
      }
      if (has_sub && has_sup) {
        out += "<m:sSubSup><m:e>" + atom + "</m:e><m:sub>" + sub + "</m:sub><m:sup>" + sup +
               "</m:sup></m:sSubSup>";
      } else if (has_sup) {
        out += "<m:sSup><m:e>" + atom + "</m:e><m:sup>" + sup + "</m:sup></m:sSup>";
      } else if (has_sub) {
        out += "<m:sSub><m:e>" + atom + "</m:e><m:sub>" + sub + "</m:sub></m:sSub>";
      } else {
        out += atom;
      }
    }
    --depth_;
    return true;
  }

  bool parse_argument(std::string& out) {
    skip_space();
    if (eof()) return false;
    if (peek() == '{') {
      ++pos_;
      if (!parse_sequence(out, '}')) return false;
      if (eof() || peek() != '}') return false;
      ++pos_;
      return true;
    }
    return parse_atom(out);
  }

  bool parse_raw_group(std::string& out) {
    skip_space();
    if (eof() || peek() != '{') return false;
    ++pos_;
    int level = 1;
    const size_t start = pos_;
    while (!eof()) {
      const char c = s_[pos_];
      if (c == '\\' && pos_ + 1 < s_.size()) {
        // Escaped brace inside raw text: keep the escaped character.
        pos_ += 2;
        continue;
      }
      if (c == '{') ++level;
      if (c == '}') {
        --level;
        if (level == 0) break;
      }
      ++pos_;
    }
    if (eof() || level != 0) return false;
    out = s_.substr(start, pos_ - start);
    ++pos_;  // consume closing '}'
    return true;
  }

  bool parse_atom(std::string& out) {
    skip_space();
    if (eof()) return false;
    const char c = peek();
    if (c == '{') {
      ++pos_;
      if (!parse_sequence(out, '}')) return false;
      if (eof() || peek() != '}') return false;
      ++pos_;
      return true;
    }
    if (c == '\\') return parse_command(out);
    if (c == '}' || c == '^' || c == '_' || c == '&') return false;
    if (c == '~') {
      ++pos_;
      out = run_xml(" ");
      return true;
    }
    // Copy one UTF-8 codepoint as a math run.
    size_t len = 1;
    const unsigned char lead = static_cast<unsigned char>(c);
    if ((lead & 0xE0) == 0xC0) len = 2;
    else if ((lead & 0xF0) == 0xE0) len = 3;
    else if ((lead & 0xF8) == 0xF0) len = 4;
    if (pos_ + len > s_.size()) return false;
    out = run_xml(s_.substr(pos_, len));
    pos_ += len;
    return true;
  }

  bool parse_delimiter(std::string& out) {
    skip_space();
    if (eof()) return false;
    if (peek() == '\\') {
      const size_t save = pos_;
      ++pos_;
      if (eof()) return false;
      const char c = s_[pos_];
      if (c == '{') { ++pos_; out = run_xml("{"); return true; }
      if (c == '}') { ++pos_; out = run_xml("}"); return true; }
      if (c == '|') { ++pos_; out = run_xml("\u2016"); return true; }
      // \langle / \rangle or other named delimiters: only accept rangle/langle.
      size_t start = pos_;
      while (!eof() && std::isalpha(static_cast<unsigned char>(s_[pos_]))) ++pos_;
      const std::string name = s_.substr(start, pos_ - start);
      if (name == "langle") { out = run_xml("\u27e8"); return true; }
      if (name == "rangle") { out = run_xml("\u27e9"); return true; }
      pos_ = save;
      return false;
    }
    const char c = s_[pos_++];
    if (c == '.') { out.clear(); return true; }  // invisible delimiter
    out = run_xml(std::string(1, c));
    return true;
  }

  bool parse_command(std::string& out) {
    if (peek() != '\\') return false;
    ++pos_;
    if (eof()) return false;
    const char c = s_[pos_];
    if (!std::isalpha(static_cast<unsigned char>(c))) {
      ++pos_;
      switch (c) {
        case ',': case ';': case '!': case ' ': case ':': out.clear(); return true;
        case '{': out = run_xml("{"); return true;
        case '}': out = run_xml("}"); return true;
        case '%': out = run_xml("%"); return true;
        case '_': out = run_xml("_"); return true;
        case '&': out = run_xml("&"); return true;
        case '\\': return false;  // line breaks in aligned environments unsupported
        default: return false;
      }
    }
    const size_t start = pos_;
    while (!eof() && std::isalpha(static_cast<unsigned char>(s_[pos_]))) ++pos_;
    const std::string name = s_.substr(start, pos_ - start);
    if (name == "frac" || name == "dfrac" || name == "tfrac") {
      std::string num, den;
      if (!parse_argument(num) || !parse_argument(den)) return false;
      if (num.empty() || den.empty()) return false;
      out = "<m:f><m:num>" + num + "</m:num><m:den>" + den + "</m:den></m:f>";
      return true;
    }
    if (name == "sqrt") {
      skip_space();
      bool has_deg = false;
      std::string deg;
      if (!eof() && peek() == '[') {
        ++pos_;
        if (!parse_sequence(deg, ']')) return false;
        skip_space();
        if (eof() || peek() != ']') return false;
        ++pos_;
        has_deg = true;
        if (deg.empty()) return false;
      }
      std::string radicand;
      if (!parse_argument(radicand) || radicand.empty()) return false;
      out = has_deg ? "<m:rad><m:radPr/><m:deg>" + deg + "</m:deg><m:e>" + radicand + "</m:e></m:rad>"
                    : "<m:rad><m:radPr><m:degHide m:val=\"1\"/></m:radPr><m:deg/><m:e>" +
                          radicand + "</m:e></m:rad>";
      return true;
    }
    if (name == "displaystyle" || name == "textstyle" || name == "scriptstyle" ||
        name == "scriptscriptstyle" || name == "quad" || name == "qquad" ||
        name == "limits" || name == "nolimits") {
      out.clear();
      return true;
    }
    if (name == "dot" || name == "ddot" || name == "hat" || name == "widehat" || name == "bar" ||
        name == "overline" || name == "vec" || name == "tilde" || name == "widetilde") {
      std::string arg;
      if (!parse_argument(arg) || arg.empty()) return false;
      const char* mark = "\u0305";
      if (name == "dot") mark = "\u02d9";
      else if (name == "ddot") mark = "\u0308";
      else if (name == "hat" || name == "widehat") mark = "\u0302";
      else if (name == "vec") mark = "\u20d7";
      else if (name == "tilde" || name == "widetilde") mark = "\u0303";
      out = "<m:acc><m:accPr><m:chr m:val=\"" + std::string(mark) + "\"/></m:accPr><m:e>" +
            arg + "</m:e></m:acc>";
      return true;
    }
    if (name == "text" || name == "mathrm" || name == "mathbf" || name == "mathit" ||
        name == "operatorname" || name == "mathbb" || name == "mathcal" ||
        name == "mathfrak" || name == "mathsf" || name == "mathtt") {
      std::string raw;
      if (!parse_raw_group(raw) || raw.empty()) return false;
      if (name == "text") {
        out = "<m:r><m:rPr><m:nor/></m:rPr><m:t>" + xml_escape(raw) + "</m:t></m:r>";
      } else if (name == "mathcal" || name == "mathbb" || name == "mathfrak" || name == "mathsf" ||
                 name == "mathtt") {
        out = run_xml(raw);
      } else {
        out = "<m:r><m:rPr><m:sty m:val=\"p\"/></m:rPr><m:t>" + xml_escape(raw) + "</m:t></m:r>";
      }
      return true;
    }
    if (name == "left" || name == "right") {
      return parse_delimiter(out);
    }
    if (name == "sin" || name == "cos" || name == "tan" || name == "cot" || name == "sec" ||
        name == "csc" || name == "arcsin" || name == "arccos" || name == "arctan" ||
        name == "sinh" || name == "cosh" || name == "tanh" || name == "log" || name == "ln" ||
        name == "lg" || name == "exp" || name == "lim" || name == "max" || name == "min" ||
        name == "det" || name == "gcd" || name == "deg" || is_function_name(name)) {
      out = upright_run(name);
      return true;
    }
    const auto& symbols = symbol_table();
    const auto it = symbols.find(name);
    if (it != symbols.end()) {
      out = run_xml(it->second);
      return true;
    }
    return false;
  }
};

}  // namespace

namespace {

bool convert_inner(const std::string& latex, std::string& out);

/// Splits environment rows on top-level `\\` and cells on top-level `&`.
std::vector<std::string> split_top_level(const std::string& body, const std::string& sep) {
  std::vector<std::string> parts;
  std::string cur;
  int brace = 0;
  for (size_t i = 0; i < body.size();) {
    const char c = body[i];
    if (c == '\\' && i + 1 < body.size() && body[i + 1] == '\\') {
      if (brace > 0) { cur += "\\"; i += 2; continue; }
    }
    if (!body.compare(i, sep.size(), sep) && brace == 0) {
      // Only split when the command name is not a prefix of a longer command.
      const bool sep_is_cr = (sep == "\\\\");
      const size_t after = i + sep.size();
      const bool cmd_continues = !sep_is_cr && after < body.size() &&
                                 std::isalpha(static_cast<unsigned char>(body[after]));
      if (!cmd_continues) {
        parts.push_back(cur);
        cur.clear();
        i += sep.size();
        continue;
      }
    }
    if (c == '{') ++brace;
    else if (c == '}') --brace;
    cur.push_back(c);
    ++i;
  }
  parts.push_back(cur);
  return parts;
}

bool convert_env(const std::string& env, const std::string& raw_body, std::string& out) {
  static const std::unordered_map<std::string, bool> kSupported = {
      {"aligned", true}, {"align", true}, {"align*", true}, {"split", true},
      {"gathered", true}, {"gather", true}, {"gather*", true}, {"eqnarray", true},
      {"eqnarray*", true}, {"array", true}, {"cases", true}, {"matrix", true},
      {"pmatrix", true}, {"bmatrix", true}, {"vmatrix", true},
  };
  if (!kSupported.count(env)) return false;
  std::string body = raw_body;
  // array/cases take a column preamble: e.g. \begin{array}{cc}
  if (env == "array" || env == "cases") {
    size_t i = 0;
    while (i < body.size() && std::isspace(static_cast<unsigned char>(body[i]))) ++i;
    if (i < body.size() && body[i] == '{') {
      int level = 1;
      ++i;
      while (i < body.size() && level > 0) {
        if (body[i] == '{') ++level;
        else if (body[i] == '}') --level;
        ++i;
      }
      body = body.substr(i);
    }
  }
  const auto rows = split_top_level(body, "\\\\");
  if (rows.empty()) return false;
  std::string arr = "<m:eqArr>";
  int non_empty_rows = 0;
  for (const auto& row : rows) {
    const auto cells = split_top_level(row, "&");
    std::string row_xml;
    bool first_cell = true;
    for (const auto& cell : cells) {
      std::string cell_xml;
      if (!convert_inner(cell, cell_xml)) return false;
      if (cell_xml.empty()) continue;
      if (!first_cell) row_xml += "<m:r><m:t xml:space=\"preserve\"> </m:t></m:r>";
      row_xml += cell_xml;
      first_cell = false;
    }
    if (!row_xml.empty()) {
      arr += "<m:e>" + row_xml + "</m:e>";
      ++non_empty_rows;
    }
  }
  if (non_empty_rows == 0) return false;
  arr += "</m:eqArr>";
  const bool delimited = env == "cases" || env == "pmatrix" || env == "bmatrix" || env == "vmatrix";
  if (delimited) {
    const char* beg = "{";
    const char* end = "";
    if (env == "pmatrix") { beg = "("; end = ")"; }
    else if (env == "bmatrix") { beg = "["; end = "]"; }
    else if (env == "vmatrix") { beg = "|"; end = "|"; }
    out = "<m:d><m:dPr><m:begChr m:val=\"" + std::string(beg) + "\"/><m:endChr m:val=\"" +
          std::string(end) + "\"/></m:dPr><m:e>" + arr + "</m:e></m:d>";
  } else {
    out = arr;
  }
  return true;
}

/// Converts a sequence that may contain `\begin{env}...\end{env}` blocks.
bool convert_with_envs(const std::string& latex, std::string& out) {
  out.clear();
  size_t pos = 0;
  while (pos < latex.size()) {
    const size_t begin = latex.find("\\begin{", pos);
    if (begin == std::string::npos) {
      if (latex.find("\\end{", pos) != std::string::npos) return false;
      std::string part;
      if (!convert_inner(latex.substr(pos), part)) return false;
      out += part;
      break;
    }
    if (begin > pos) {
      std::string part;
      if (!convert_inner(latex.substr(pos, begin - pos), part)) return false;
      out += part;
    }
    const size_t name_start = begin + 7;
    const size_t name_end = latex.find('}', name_start);
    if (name_end == std::string::npos) return false;
    const std::string env = latex.substr(name_start, name_end - name_start);
    const std::string end_tag = "\\end{" + env + "}";
    // Find matching \end{env} accounting for nested identical environments.
    size_t scan = name_end + 1;
    int depth = 1;
    size_t block_end = std::string::npos;
    while (scan < latex.size()) {
      const size_t next_begin = latex.find("\\begin{" + env + "}", scan);
      const size_t next_end = latex.find(end_tag, scan);
      if (next_end == std::string::npos) break;
      if (next_begin != std::string::npos && next_begin < next_end) {
        ++depth;
        scan = next_begin + 7 + env.size() + 1;
        continue;
      }
      if (--depth == 0) { block_end = next_end; break; }
      scan = next_end + end_tag.size();
    }
    if (block_end == std::string::npos) return false;
    const std::string body = latex.substr(name_end + 1, block_end - (name_end + 1));
    std::string env_xml;
    if (!convert_env(env, body, env_xml)) return false;
    out += env_xml;
    pos = block_end + end_tag.size();
  }
  return true;
}

bool convert_inner(const std::string& latex, std::string& out) {
  bool only_space = true;
  for (char c : latex) {
    if (!std::isspace(static_cast<unsigned char>(c))) { only_space = false; break; }
  }
  if (only_space) { out.clear(); return true; }
  LatexParser parser(latex);
  return parser.parse_all(out);
}

}  // namespace

std::string latex_to_omml(const std::string& latex) {
  if (latex.empty()) return {};
  std::string body;
  if (!convert_with_envs(latex, body) || body.empty()) return {};
  return "<m:oMath>" + body + "</m:oMath>";
}

bool can_convert_latex_to_omml(const std::string& latex) {
  return !latex_to_omml(latex).empty();
}

}  // namespace ocrpro::exporter
