#include "pdf_text/pdf_text_extractor.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <unordered_map>
#include <vector>

#include <zlib.h>

namespace ocrpro::pdf {

std::string TextLayer::joined() const {
  std::string out;
  for (size_t i = 0; i < pages.size(); ++i) {
    if (i > 0) out.push_back('\f');
    out += pages[i];
  }
  return out;
}

namespace {

bool inflate_bytes(const std::string& in, std::string& out) {
  z_stream zs{};
  if (inflateInit(&zs) != Z_OK) return false;
  zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
  zs.avail_in = static_cast<uInt>(in.size());
  char buffer[16384];
  out.clear();
  int rc = Z_OK;
  do {
    zs.next_out = reinterpret_cast<Bytef*>(buffer);
    zs.avail_out = sizeof(buffer);
    rc = inflate(&zs, Z_NO_FLUSH);
    if (rc != Z_OK && rc != Z_STREAM_END) {
      inflateEnd(&zs);
      return false;
    }
    out.append(buffer, sizeof(buffer) - zs.avail_out);
    if (out.size() > 64ull * 1024 * 1024) break;  // safety limit
  } while (rc != Z_STREAM_END && zs.avail_in > 0);
  inflateEnd(&zs);
  return rc == Z_STREAM_END;
}

std::string ascii85_decode(const std::string& in) {
  std::string out;
  uint32_t tuple = 0;
  int count = 0;
  size_t i = 0;
  if (in.size() >= 2 && in[0] == '<' && in[1] == '~') i = 2;
  for (; i < in.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(in[i]);
    if (std::isspace(c)) continue;
    if (c == '~') break;
    if (c == 'z' && count == 0) {
      out.append(4, '\0');
      continue;
    }
    if (c < '!' || c > 'u') continue;
    tuple = tuple * 85 + (c - '!');
    if (++count == 5) {
      for (int k = 3; k >= 0; --k) out.push_back(static_cast<char>((tuple >> (8 * k)) & 0xFF));
      tuple = 0;
      count = 0;
    }
  }
  if (count > 1) {
    for (int k = count; k < 5; ++k) tuple = tuple * 85 + 84;
    for (int k = 0; k < count - 1; ++k) out.push_back(static_cast<char>((tuple >> (8 * (3 - k))) & 0xFF));
  }
  return out;
}

std::string decode_stream_data(const std::string& dict, const std::string& raw) {
  // Collect declared filters in application order.
  std::vector<std::string> filters;
  const size_t fpos = dict.find("/Filter");
  if (fpos != std::string::npos) {
    std::string tail = dict.substr(fpos, 160);
    // Stop at the next dictionary key to avoid reading unrelated names.
    for (size_t k = 7; k < tail.size(); ++k) {
      if (tail[k] == '/' && (k == 7 || std::isspace(static_cast<unsigned char>(tail[k - 1])) || tail[k - 1] == '[')) {
        size_t e = k + 1;
        while (e < tail.size() && (std::isalnum(static_cast<unsigned char>(tail[e])) || tail[e] == '_')) ++e;
        const std::string name = tail.substr(k + 1, e - k - 1);
        if (name == "FlateDecode" || name == "ASCII85Decode" || name == "ASCIIHexDecode" || name == "ASCII85" ||
            name == "AHx" || name == "A85" || name == "Fl") {
          filters.push_back(name);
        } else if (name == "Length" || name == "DL") {
          break;
        }
        k = e - 1;
      }
    }
  }
  std::string data = raw;
  for (const auto& f : filters) {
    if (f == "ASCIIHexDecode" || f == "AHx") {
      std::string decoded;
      int hi = -1;
      for (char c : data) {
        if (c == '>') break;
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        if (v < 0) continue;
        if (hi < 0) hi = v;
        else { decoded.push_back(static_cast<char>((hi << 4) | v)); hi = -1; }
      }
      if (hi >= 0) decoded.push_back(static_cast<char>(hi << 4));
      data = std::move(decoded);
    } else if (f == "ASCII85Decode" || f == "ASCII85" || f == "A85") {
      data = ascii85_decode(data);
    } else if (f == "FlateDecode" || f == "Fl") {
      std::string inflated;
      if (!inflate_bytes(data, inflated)) return {};
      data = std::move(inflated);
    }
  }
  return data;
}

std::vector<uint8_t> parse_hex_bytes(const std::string& hex) {
  std::vector<uint8_t> bytes;
  int hi = -1;
  for (char c : hex) {
    int v = -1;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    if (v < 0) continue;
    if (hi < 0) hi = v;
    else {
      bytes.push_back(static_cast<uint8_t>((hi << 4) | v));
      hi = -1;
    }
  }
  if (hi >= 0) bytes.push_back(static_cast<uint8_t>(hi << 4));
  return bytes;
}

uint32_t parse_hex_uint(const std::string& hex) {
  uint32_t v = 0;
  for (char c : hex) {
    int d = -1;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    if (d >= 0) v = (v << 4) | static_cast<uint32_t>(d);
  }
  return v;
}

void append_utf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) out.push_back(static_cast<char>(cp));
  else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

uint32_t utf16be_from_hex(const std::string& hex, size_t& consumed_hex) {
  const auto bytes = parse_hex_bytes(hex);
  if (bytes.size() >= 4) {
    const uint32_t hi = (static_cast<uint32_t>(bytes[0]) << 8) | bytes[1];
    if (hi >= 0xD800 && hi <= 0xDBFF) {
      const uint32_t lo = (static_cast<uint32_t>(bytes[2]) << 8) | bytes[3];
      consumed_hex = 8;
      return 0x10000 + ((hi - 0xD800) << 10) + (lo - 0xDC00);
    }
  }
  consumed_hex = bytes.size() * 2;
  if (bytes.size() >= 2) return (static_cast<uint32_t>(bytes[0]) << 8) | bytes[1];
  return bytes.empty() ? 0 : bytes[0];
}

struct CMap {
  std::unordered_map<uint32_t, uint32_t> map;
  int code_bytes = 1;
};

void parse_tounicode(const std::string& data, CMap& cmap, int& cmap_count) {
  ++cmap_count;
  // Prefer two-byte codes when the CMap declares a 16-bit code space.
  if (data.find("<0000> <FFFF>") != std::string::npos || data.find("<0000><FFFF>") != std::string::npos) {
    cmap.code_bytes = 2;
  }
  size_t pos = 0;
  while ((pos = data.find("beginbfchar", pos)) != std::string::npos) {
    const size_t end = data.find("endbfchar", pos);
    if (end == std::string::npos) break;
    std::string body = data.substr(pos + 11, end - pos - 11);
    size_t p = 0;
    while ((p = body.find('<', p)) != std::string::npos) {
      const size_t q = body.find('>', p);
      if (q == std::string::npos) break;
      const std::string src = body.substr(p + 1, q - p - 1);
      const size_t p2 = body.find('<', q);
      if (p2 == std::string::npos) break;
      const size_t q2 = body.find('>', p2);
      if (q2 == std::string::npos) break;
      size_t consumed = 0;
      const uint32_t cp = utf16be_from_hex(body.substr(p2 + 1, q2 - p2 - 1), consumed);
      const uint32_t code = parse_hex_uint(src);
      if (src.size() >= 4) cmap.code_bytes = std::max(cmap.code_bytes, 2);
      cmap.map[code] = cp;
      p = q2 + 1;
    }
    pos = end + 9;
  }
  pos = 0;
  while ((pos = data.find("beginbfrange", pos)) != std::string::npos) {
    const size_t end = data.find("endbfrange", pos);
    if (end == std::string::npos) break;
    const std::string body = data.substr(pos + 12, end - pos - 12);
    size_t p = 0;
    while ((p = body.find('<', p)) != std::string::npos) {
      const size_t q1 = body.find('>', p);
      if (q1 == std::string::npos) break;
      const size_t p2 = body.find('<', q1);
      if (p2 == std::string::npos) break;
      const size_t q2 = body.find('>', p2);
      if (q2 == std::string::npos) break;
      const uint32_t lo = parse_hex_uint(body.substr(p + 1, q1 - p - 1));
      const uint32_t hi = parse_hex_uint(body.substr(p2 + 1, q2 - p2 - 1));
      if (body.substr(p + 1, q1 - p - 1).size() >= 4) cmap.code_bytes = std::max(cmap.code_bytes, 2);
      size_t next = body.find('<', q2);
      if (next != std::string::npos && body.substr(q2 + 1, next - q2 - 1).find_first_not_of(" \r\n\t") == std::string::npos) {
        const size_t q3 = body.find('>', next);
        if (q3 != std::string::npos) {
          size_t consumed = 0;
          const uint32_t base = utf16be_from_hex(body.substr(next + 1, q3 - next - 1), consumed);
          if (hi >= lo && hi - lo < 65536) {
            for (uint32_t c = lo; c <= hi; ++c) cmap.map[c] = base + (c - lo);
          }
          p = q3 + 1;
          continue;
        }
      }
      // Array form: [<d1> <d2> ...]
      const size_t bracket = body.find('[', q2);
      if (bracket != std::string::npos) {
        size_t arr_end = body.find(']', bracket);
        if (arr_end == std::string::npos) arr_end = body.size();
        std::string arr = body.substr(bracket, arr_end - bracket);
        size_t ap = 0;
        uint32_t c = lo;
        while ((ap = arr.find('<', ap)) != std::string::npos && c <= hi) {
          const size_t aq = arr.find('>', ap);
          if (aq == std::string::npos) break;
          size_t consumed = 0;
          cmap.map[c++] = utf16be_from_hex(arr.substr(ap + 1, aq - ap - 1), consumed);
          ap = aq + 1;
        }
        p = arr_end;
      } else {
        p = q2 + 1;
      }
    }
    pos = end + 9;
  }
}

std::string decode_codes(const std::vector<uint8_t>& bytes, const CMap& cmap) {
  std::string out;
  if (cmap.map.empty()) {
    for (uint8_t b : bytes) {
      if (b >= 0x20 && b < 0x7F) out.push_back(static_cast<char>(b));
    }
    return out;
  }
  if (cmap.code_bytes == 2) {
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
      const uint32_t code = (static_cast<uint32_t>(bytes[i]) << 8) | bytes[i + 1];
      const auto it = cmap.map.find(code);
      if (it != cmap.map.end() && it->second > 0) append_utf8(out, it->second);
    }
  } else {
    for (uint8_t b : bytes) {
      const auto it = cmap.map.find(b);
      if (it != cmap.map.end() && it->second > 0) append_utf8(out, it->second);
    }
  }
  return out;
}

struct StreamObject {
  std::string dict;
  std::string data;
};

std::vector<StreamObject> collect_streams(const std::string& pdf) {
  std::vector<StreamObject> streams;
  size_t pos = 0;
  while ((pos = pdf.find("stream", pos)) != std::string::npos) {
    // Must be a stream keyword (followed by CR/LF), not "endstream".
    if (pos >= 3 && pdf.compare(pos - 3, 3, "end") == 0) {
      pos += 6;
      continue;
    }
    const size_t dict_start = pdf.rfind("<<", pos);
    if (dict_start == std::string::npos) {
      pos += 6;
      continue;
    }
    size_t data_start = pos + 6;
    if (data_start < pdf.size() && pdf[data_start] == '\r') ++data_start;
    if (data_start < pdf.size() && pdf[data_start] == '\n') ++data_start;
    const size_t end_pos = pdf.find("endstream", data_start);
    if (end_pos == std::string::npos) break;
    std::string dict = pdf.substr(dict_start, pos - dict_start);
    std::string raw = pdf.substr(data_start, end_pos - data_start);
    StreamObject obj;
    obj.dict = dict;
    obj.data = decode_stream_data(dict, raw);
    if (obj.data.empty()) obj.data = raw;
    if (!obj.data.empty()) streams.push_back(std::move(obj));
    pos = end_pos + 9;
  }
  return streams;
}

std::string extract_content_text(const std::string& data, const CMap& cmap) {
  std::string out;
  bool in_bt = false;
  bool pending_newline = false;
  // Simple operand stack: strings are stored as byte sequences, arrays as flattened
  // string lists (numbers in TJ are kept as spacing hints).
  struct Operand {
    bool is_string = false;
    bool is_array = false;
    bool is_number = false;
    std::vector<uint8_t> bytes;
    std::vector<Operand> items;
    double number = 0.0;
  };
  std::vector<Operand> stack;
  size_t i = 0;
  auto read_literal = [&](size_t& p) -> Operand {
    Operand op;
    op.is_string = true;
    int depth = 1;
    ++p;  // '('
    while (p < data.size()) {
      char c = data[p++];
      if (c == '\\' && p < data.size()) {
        const char e = data[p++];
        switch (e) {
          case 'n': op.bytes.push_back('\n'); break;
          case 'r': op.bytes.push_back('\r'); break;
          case 't': op.bytes.push_back('\t'); break;
          case 'b': op.bytes.push_back('\b'); break;
          case 'f': op.bytes.push_back('\f'); break;
          case '(': case ')': case '\\': op.bytes.push_back(static_cast<uint8_t>(e)); break;
          default:
            if (e >= '0' && e <= '7') {
              int v = e - '0';
              for (int k = 0; k < 2 && p < data.size() && data[p] >= '0' && data[p] <= '7'; ++k) {
                v = v * 8 + (data[p++] - '0');
              }
              op.bytes.push_back(static_cast<uint8_t>(v));
            } else {
              op.bytes.push_back(static_cast<uint8_t>(e));
            }
        }
      } else if (c == '(') {
        ++depth;
        op.bytes.push_back('(');
      } else if (c == ')') {
        if (--depth == 0) break;
        op.bytes.push_back(')');
      } else {
        op.bytes.push_back(static_cast<uint8_t>(c));
      }
    }
    return op;
  };
  while (i < data.size()) {
    const char c = data[i];
    if (std::isspace(static_cast<unsigned char>(c))) {
      ++i;
      continue;
    }
    if (c == '%') {
      while (i < data.size() && data[i] != '\n' && data[i] != '\r') ++i;
      continue;
    }
    if (c == '<' && i + 1 < data.size() && data[i + 1] == '<') {  // dictionary; skip
      int depth = 1;
      i += 2;
      while (i < data.size() && depth > 0) {
        if (data.compare(i, 2, "<<") == 0) { ++depth; i += 2; }
        else if (data.compare(i, 2, ">>") == 0) { --depth; i += 2; }
        else ++i;
      }
      continue;
    }
    if (c == '<') {
      const size_t q = data.find('>', i);
      if (q == std::string::npos) break;
      Operand op;
      op.is_string = true;
      op.bytes = parse_hex_bytes(data.substr(i + 1, q - i - 1));
      stack.push_back(std::move(op));
      i = q + 1;
      continue;
    }
    if (c == '(') {
      stack.push_back(read_literal(i));
      continue;
    }
    if (c == '[') {
      ++i;
      Operand arr;
      arr.is_array = true;
      std::vector<Operand> nested;
      while (i < data.size()) {
        while (i < data.size() && std::isspace(static_cast<unsigned char>(data[i]))) ++i;
        if (i >= data.size()) break;
        if (data[i] == ']') { ++i; break; }
        if (data[i] == '<') {
          const size_t q = data.find('>', i);
          if (q == std::string::npos) break;
          Operand op;
          op.is_string = true;
          op.bytes = parse_hex_bytes(data.substr(i + 1, q - i - 1));
          arr.items.push_back(std::move(op));
          i = q + 1;
        } else if (data[i] == '(') {
          arr.items.push_back(read_literal(i));
        } else if (data[i] == '-' || data[i] == '+' || data[i] == '.' || std::isdigit(static_cast<unsigned char>(data[i]))) {
          size_t start = i;
          while (i < data.size() && (std::isdigit(static_cast<unsigned char>(data[i])) || data[i] == '.' ||
                                     data[i] == '-' || data[i] == '+')) ++i;
          Operand num;
          num.is_number = true;
          try { num.number = std::stod(data.substr(start, i - start)); } catch (...) {}
          arr.items.push_back(num);
        } else {
          ++i;
        }
      }
      stack.push_back(std::move(arr));
      continue;
    }
    if (c == '/') {
      ++i;
      while (i < data.size() && !std::isspace(static_cast<unsigned char>(data[i])) &&
             data[i] != '/' && data[i] != '[' && data[i] != ']' && data[i] != '<' && data[i] != '(' &&
             data[i] != ')' && data[i] != '>') ++i;
      continue;
    }
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '\'' || c == '"' || c == '*') {
      size_t start = i;
      if (c == '\'' || c == '"') {
        ++i;
        if (c == '"' && i < data.size() && data[i] == '\'') ++i;
      } else {
        while (i < data.size() && (std::isalpha(static_cast<unsigned char>(data[i])) || data[i] == '*')) ++i;
      }
      const std::string op = data.substr(start, i - start);
      if (op == "BT") {
        in_bt = true;
        pending_newline = !out.empty();
      } else if (op == "ET") {
        in_bt = false;
      } else if (op == "Td" || op == "TD") {
        if (stack.size() >= 2 && (stack.back().is_number || stack[stack.size() - 2].is_number)) pending_newline = true;
      } else if (op == "T*") {
        pending_newline = true;
      } else if (op == "Tm") {
        pending_newline = true;
      } else if (in_bt && (op == "Tj" || op == "'" || op == "\"")) {
        if (!stack.empty()) {
          const Operand& s = stack.back();
          if (s.is_string) {
            const std::string decoded = decode_codes(s.bytes, cmap);
            if (!decoded.empty()) {
              if (pending_newline && !out.empty() && out.back() != '\n') out.push_back('\n');
              pending_newline = false;
              out += decoded;
            }
          }
        }
      } else if (in_bt && op == "TJ") {
        if (!stack.empty() && stack.back().is_array) {
          std::string line;
          for (const auto& item : stack.back().items) {
            if (item.is_string) {
              line += decode_codes(item.bytes, cmap);
            } else if (item.is_number && item.number < -180.0 && !line.empty() && line.back() != ' ') {
              line.push_back(' ');
            }
          }
          if (!line.empty()) {
            if (pending_newline && !out.empty() && out.back() != '\n') out.push_back('\n');
            pending_newline = false;
            out += line;
          }
        }
      }
      stack.clear();
      continue;
    }
    ++i;
  }
  return out;
}

bool looks_like_text(const std::string& s, size_t& meaningful) {
  meaningful = 0;
  for (unsigned char c : s) {
    if (c >= 0x20 || c == '\n' || c == '\t') ++meaningful;
  }
  return meaningful > 0;
}

}  // namespace

TextLayer extract_text_layer(const std::string& pdf_bytes) {
  TextLayer result;
  if (pdf_bytes.compare(0, 5, "%PDF-") != 0) return result;
  const auto streams = collect_streams(pdf_bytes);
  if (streams.empty()) return result;

  CMap cmap;
  int cmap_count = 0;
  for (const auto& s : streams) {
    if (s.data.find("begincmap") != std::string::npos) {
      parse_tounicode(s.data, cmap, cmap_count);
    }
  }
  for (const auto& s : streams) {
    if (s.data.find("begincmap") != std::string::npos) continue;
    if (s.data.find("BT") == std::string::npos) continue;
    if (s.data.find("Tj") == std::string::npos && s.data.find("TJ") == std::string::npos) continue;
    std::string text = extract_content_text(s.data, cmap);
    size_t meaningful = 0;
    if (!text.empty() && looks_like_text(text, meaningful)) {
      result.pages.push_back(std::move(text));
      result.char_count += meaningful;
    }
  }
  result.ok = !result.pages.empty() && result.char_count > 0;
  return result;
}

TextLayer extract_text_layer_from_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return extract_text_layer(bytes);
}

}  // namespace ocrpro::pdf
