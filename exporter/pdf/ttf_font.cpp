#include "pdf/ttf_font.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <queue>
#include <stdexcept>

namespace ocrpro::exporter {

namespace {

uint16_t rd16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
int16_t rds16(const uint8_t* p) { return static_cast<int16_t>(rd16(p)); }
uint32_t rd32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
void wr16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v >> 8));
  out.push_back(static_cast<uint8_t>(v & 0xFF));
}
void wr32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v >> 24));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  out.push_back(static_cast<uint8_t>(v & 0xFF));
}
void set16(std::vector<uint8_t>& v, size_t off, uint16_t x) {
  v[off] = static_cast<uint8_t>(x >> 8);
  v[off + 1] = static_cast<uint8_t>(x & 0xFF);
}
void set32(std::vector<uint8_t>& v, size_t off, uint32_t x) {
  v[off] = static_cast<uint8_t>(x >> 24);
  v[off + 1] = static_cast<uint8_t>((x >> 16) & 0xFF);
  v[off + 2] = static_cast<uint8_t>((x >> 8) & 0xFF);
  v[off + 3] = static_cast<uint8_t>(x & 0xFF);
}
uint32_t checksum_bytes(const uint8_t* data, size_t size) {
  uint32_t sum = 0;
  for (size_t i = 0; i < size; i += 4) {
    uint32_t word = 0;
    for (size_t j = 0; j < 4; ++j) {
      word = (word << 8) | (i + j < size ? data[i + j] : 0);
    }
    sum += word;
  }
  return sum;
}

std::vector<uint32_t> decode_utf8(const std::string& s) {
  std::vector<uint32_t> out;
  size_t i = 0;
  while (i < s.size()) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    uint32_t cp = 0xFFFD;
    size_t len = 1;
    if (c < 0x80) cp = c;
    else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
      len = 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
      len = 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
      len = 4;
    }
    out.push_back(cp);
    i += len;
  }
  return out;
}

std::string utf16be_hex(uint32_t cp) {
  static const char* kHex = "0123456789ABCDEF";
  auto hex4 = [&](uint16_t v) {
    std::string s(4, '0');
    s[0] = kHex[(v >> 12) & 0xF];
    s[1] = kHex[(v >> 8) & 0xF];
    s[2] = kHex[(v >> 4) & 0xF];
    s[3] = kHex[v & 0xF];
    return s;
  };
  if (cp <= 0xFFFF) return hex4(static_cast<uint16_t>(cp));
  cp -= 0x10000;
  return hex4(static_cast<uint16_t>(0xD800 + (cp >> 10))) + hex4(static_cast<uint16_t>(0xDC00 + (cp & 0x3FF)));
}

bool parse_composite_components(const uint8_t* data, size_t size,
                                const std::function<void(size_t, uint16_t)>& on_component) {
  if (size < 10 || rds16(data) >= 0) return false;
  size_t pos = 10;
  while (pos + 4 <= size) {
    const uint16_t flags = rd16(data + pos);
    const uint16_t glyph_index = rd16(data + pos + 2);
    on_component(pos + 2, glyph_index);
    pos += 4;
    pos += (flags & 0x0001) ? 4 : 2;  // ARG_1_AND_2_ARE_WORDS
    if (flags & 0x0008) pos += 2;      // WE_HAVE_A_SCALE
    else if (flags & 0x0040) pos += 4; // WE_HAVE_AN_X_AND_Y_SCALE
    else if (flags & 0x0080) pos += 8; // WE_HAVE_A_TWO_BY_TWO
    if (!(flags & 0x0020)) break;      // MORE_COMPONENTS
  }
  return true;
}

}  // namespace

TtfFont TtfFont::load(const std::string& path, int face_index) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot open font: " + path);
  TtfFont font;
  font.data_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  const auto& d = font.data_;
  if (d.size() < 12) throw std::runtime_error("font file too small: " + path);

  size_t base = 0;
  if (rd32(d.data()) == 0x74746366) {  // 'ttcf'
    const uint32_t num_fonts = rd32(d.data() + 8);
    if (face_index < 0 || static_cast<uint32_t>(face_index) >= num_fonts || d.size() < 12 + 4 * num_fonts) {
      throw std::runtime_error("invalid TTC face index");
    }
    base = rd32(d.data() + 12 + 4 * face_index);
  }
  if (base + 12 > d.size()) throw std::runtime_error("invalid font offset table");
  const uint32_t sfnt = rd32(d.data() + base);
  if (sfnt == 0x4F54544F) throw std::runtime_error("CFF/OpenType fonts are not supported; supply a TrueType font");
  const uint16_t num_tables = rd16(d.data() + base + 4);
  if (base + 12 + 16ull * num_tables > d.size()) throw std::runtime_error("truncated font directory");
  for (uint16_t i = 0; i < num_tables; ++i) {
    const uint8_t* rec = d.data() + base + 12 + 16 * i;
    const std::string tag(reinterpret_cast<const char*>(rec), 4);
    const uint32_t offset = rd32(rec + 8);
    const uint32_t length = rd32(rec + 12);
    if (static_cast<uint64_t>(offset) + length > d.size()) throw std::runtime_error("font table out of range: " + tag);
    font.tables_[tag].assign(d.begin() + offset, d.begin() + offset + length);
    font.table_offsets_[tag] = offset;
  }
  for (const char* required : {"head", "hhea", "maxp", "hmtx", "cmap", "loca", "glyf"}) {
    if (!font.tables_.count(required)) throw std::runtime_error(std::string("font missing table: ") + required);
  }
  const auto& head = font.tables_["head"];
  const auto& maxp = font.tables_["maxp"];
  const auto& hhea = font.tables_["hhea"];
  if (head.size() < 54 || maxp.size() < 6 || hhea.size() < 36) throw std::runtime_error("malformed font tables");
  font.units_per_em_ = rd16(head.data() + 18);
  if (font.units_per_em_ <= 0) font.units_per_em_ = 1000;
  font.bbox_[0] = rds16(head.data() + 36);
  font.bbox_[1] = rds16(head.data() + 38);
  font.bbox_[2] = rds16(head.data() + 40);
  font.bbox_[3] = rds16(head.data() + 42);
  const int16_t loca_format = rds16(head.data() + 50);
  font.num_glyphs_ = rd16(maxp.data() + 4);
  font.ascender_ = rds16(hhea.data() + 4);
  font.descender_ = rds16(hhea.data() + 6);
  font.cap_height_ = static_cast<int>(font.ascender_ * 0.8);
  if (font.tables_.count("OS/2")) {
    const auto& os2 = font.tables_["OS/2"];
    if (os2.size() >= 90 && rd16(os2.data()) >= 2) font.cap_height_ = static_cast<int>(rds16(os2.data() + 88));
  }

  // hmtx
  const auto& hmtx = font.tables_["hmtx"];
  const uint16_t num_hmetrics = rd16(hhea.data() + 34);
  if (num_hmetrics == 0 || hmtx.size() < 4ull * num_hmetrics) throw std::runtime_error("malformed hmtx");
  uint16_t last_advance = 0;
  for (uint16_t gid = 0; gid < font.num_glyphs_; ++gid) {
    if (gid < num_hmetrics) {
      last_advance = rd16(hmtx.data() + 4 * gid);
    }
    font.advances_[gid] = last_advance;
  }
  font.lsb_.assign(font.num_glyphs_, 0);
  for (uint16_t gid = 0; gid < num_hmetrics; ++gid) font.lsb_[gid] = rd16(hmtx.data() + 4 * gid + 2);

  // loca
  const auto& loca = font.tables_["loca"];
  const size_t loca_entries = static_cast<size_t>(font.num_glyphs_) + 1;
  font.loca_.resize(loca_entries);
  if (loca_format == 0) {
    if (loca.size() < 2 * loca_entries) throw std::runtime_error("malformed short loca");
    for (size_t i = 0; i < loca_entries; ++i) font.loca_[i] = 2u * rd16(loca.data() + 2 * i);
  } else {
    if (loca.size() < 4 * loca_entries) throw std::runtime_error("malformed long loca");
    for (size_t i = 0; i < loca_entries; ++i) font.loca_[i] = rd32(loca.data() + 4 * i);
  }

  // cmap: prefer format 12, fill from format 4 when present.
  const auto& cmap = font.tables_["cmap"];
  if (cmap.size() < 4) throw std::runtime_error("malformed cmap");
  const uint16_t cmap_tables = rd16(cmap.data() + 2);
  struct Record { uint16_t platform, encoding; uint32_t offset; };
  std::vector<Record> records;
  for (uint16_t i = 0; i < cmap_tables; ++i) {
    if (4 + 8ull * (i + 1) > cmap.size()) break;
    const uint8_t* rec = cmap.data() + 4 + 8 * i;
    records.push_back({rd16(rec), rd16(rec + 2), rd32(rec + 4)});
  }
  auto load_format4 = [&](uint32_t off) {
    if (off + 14 > cmap.size() || rd16(cmap.data() + off) != 4) return;
    const uint8_t* p = cmap.data() + off;
    const uint16_t seg_x2 = rd16(p + 6);
    const uint16_t seg = seg_x2 / 2;
    const size_t end_off = 14;
    const size_t start_off = end_off + seg_x2 + 2;
    const size_t delta_off = start_off + seg_x2;
    const size_t range_off = delta_off + seg_x2;
    if (range_off + seg_x2 > cmap.size() - off) return;
    for (uint16_t s = 0; s < seg; ++s) {
      const uint16_t end = rd16(p + end_off + 2 * s);
      const uint16_t start = rd16(p + start_off + 2 * s);
      const int16_t delta = rds16(p + delta_off + 2 * s);
      const uint16_t range = rd16(p + range_off + 2 * s);
      if (start == 0xFFFF || end < start) continue;
      for (uint32_t cp = start; cp <= end && cp < 0x10000; ++cp) {
        if (font.cmap_.count(cp)) continue;
        uint16_t gid = 0;
        if (range == 0) {
          gid = static_cast<uint16_t>((cp + delta) & 0xFFFF);
        } else {
          const size_t addr = range_off + 2 * s + range + 2 * (cp - start);
          if (addr + 2 <= cmap.size() - off) {
            gid = rd16(p + addr);
            if (gid != 0) gid = static_cast<uint16_t>((gid + delta) & 0xFFFF);
          }
        }
        if (gid != 0 && gid < font.num_glyphs_) font.cmap_[cp] = gid;
      }
    }
  };
  auto load_format12 = [&](uint32_t off) {
    if (off + 16 > cmap.size() || rd16(cmap.data() + off) != 12) return;
    const uint8_t* p = cmap.data() + off;
    const uint32_t n_groups = rd32(p + 12);
    if (off + 16 + 12ull * n_groups > cmap.size()) return;
    for (uint32_t g = 0; g < n_groups; ++g) {
      const uint8_t* grp = p + 16 + 12 * g;
      uint32_t start = rd32(grp), end = rd32(grp + 4), gid = rd32(grp + 8);
      if (end < start || end - start > 0x200000) continue;
      for (uint32_t cp = start; cp <= end; ++cp) {
        const uint32_t cur = gid + (cp - start);
        if (cur > 0 && cur < font.num_glyphs_) font.cmap_[cp] = static_cast<uint16_t>(cur);
      }
    }
  };
  for (const auto& r : records) {
    if (r.platform == 3 && r.encoding == 10) load_format12(r.offset);
    else if (r.platform == 0 && r.encoding == 4) load_format12(r.offset);
  }
  for (const auto& r : records) {
    if (r.platform == 3 && r.encoding == 1) load_format4(r.offset);
    else if (r.platform == 0) load_format4(r.offset);
  }
  font.valid_ = true;
  return font;
}

bool TtfFont::has_table(const std::string& tag) const { return tables_.count(tag) > 0; }

const std::vector<uint8_t>& TtfFont::table(const std::string& tag) const {
  static const std::vector<uint8_t> kEmpty;
  const auto it = tables_.find(tag);
  return it == tables_.end() ? kEmpty : it->second;
}

uint16_t TtfFont::glyph_for(uint32_t codepoint) const {
  const auto it = cmap_.find(codepoint);
  return it == cmap_.end() ? 0 : it->second;
}

uint16_t TtfFont::advance_width(uint16_t gid) const {
  const auto it = advances_.find(gid);
  return it == advances_.end() ? 0 : it->second;
}

uint16_t TtfFont::glyph_lsb(uint16_t gid) const {
  return gid < lsb_.size() ? lsb_[gid] : 0;
}

bool TtfFont::glyph_data(uint16_t gid, const uint8_t*& data, size_t& size) const {
  data = nullptr;
  size = 0;
  if (gid >= num_glyphs_ || gid + 1 >= loca_.size()) return false;
  const uint32_t start = loca_[gid], end = loca_[gid + 1];
  const auto& glyf = table("glyf");
  if (start >= end || end > glyf.size()) return false;
  data = glyf.data() + start;
  size = end - start;
  return true;
}

bool TtfFont::is_composite(uint16_t gid) const {
  const uint8_t* data = nullptr;
  size_t size = 0;
  return glyph_data(gid, data, size) && size >= 2 && rds16(data) < 0;
}

TtfSubset subset_truetype(const TtfFont& font, const std::set<uint32_t>& codepoints) {
  if (!font.valid()) throw std::runtime_error("invalid font for subsetting");
  // 1. Resolve requested codepoints and composite-glyph dependencies.
  std::map<uint16_t, bool> used_gids;
  for (uint32_t cp : codepoints) {
    const uint16_t gid = font.glyph_for(cp);
    if (gid != 0) used_gids[gid] = true;
  }
  std::queue<uint16_t> pending;
  for (const auto& kv : used_gids) pending.push(kv.first);
  while (!pending.empty()) {
    const uint16_t gid = pending.front();
    pending.pop();
    const uint8_t* data = nullptr;
    size_t size = 0;
    if (!font.glyph_data(gid, data, size)) continue;
    if (size < 10 || rds16(data) >= 0) continue;
    parse_composite_components(data, size, [&](size_t, uint16_t component) {
      if (component != 0 && component < font.num_glyphs() && !used_gids.count(component)) {
        used_gids[component] = true;
        pending.push(component);
      }
    });
  }
  // 2. Assign new glyph ids (0 = .notdef, then old gids ascending).
  std::map<uint16_t, uint16_t> old_to_new;
  std::map<uint16_t, uint16_t> new_to_old;
  uint16_t next_gid = 1;
  for (const auto& kv : used_gids) {
    old_to_new[kv.first] = next_gid;
    new_to_old[next_gid] = kv.first;
    ++next_gid;
  }
  const uint16_t new_num_glyphs = next_gid;

  // 3. glyf + loca (long format, 4-byte aligned glyphs).
  std::vector<uint8_t> glyf;
  std::vector<uint32_t> loca(new_num_glyphs + 1, 0);
  for (uint16_t ng = 1; ng < new_num_glyphs; ++ng) {
    loca[ng] = static_cast<uint32_t>(glyf.size());
    const uint16_t og = new_to_old[ng];
    const uint8_t* data = nullptr;
    size_t size = 0;
    if (font.glyph_data(og, data, size)) {
      std::vector<uint8_t> copy(data, data + size);
      if (size >= 10 && rds16(data) < 0) {
        parse_composite_components(data, size, [&](size_t patch_offset, uint16_t component) {
          const auto it = old_to_new.find(component);
          const uint16_t mapped = it == old_to_new.end() ? 0 : it->second;
          set16(copy, patch_offset, mapped);
        });
      }
      glyf.insert(glyf.end(), copy.begin(), copy.end());
      while (glyf.size() % 4 != 0) glyf.push_back(0);
    }
  }
  loca[new_num_glyphs] = static_cast<uint32_t>(glyf.size());
  std::vector<uint8_t> loca_bytes;
  loca_bytes.reserve(4 * (new_num_glyphs + 1));
  for (uint32_t off : loca) wr32(loca_bytes, off);

  // 4. hmtx + hhea + maxp + head.
  std::vector<uint8_t> hmtx;
  for (uint16_t ng = 0; ng < new_num_glyphs; ++ng) {
    const uint16_t og = ng == 0 ? 0 : new_to_old[ng];
    wr16(hmtx, font.advance_width(og));
    int16_t lsb = 0;
    const uint8_t* gdata = nullptr;
    size_t gsize = 0;
    if (font.glyph_data(og, gdata, gsize) && gsize >= 4) lsb = rds16(gdata + 2);
    wr16(hmtx, static_cast<uint16_t>(lsb));
  }
  std::vector<uint8_t> hhea = font.table("hhea");
  hhea.resize(36);
  set16(hhea, 34, new_num_glyphs);
  std::vector<uint8_t> maxp = font.table("maxp");
  maxp.resize(32, 0);
  set16(maxp, 4, new_num_glyphs);
  std::vector<uint8_t> head = font.table("head");
  set32(head, 8, 0);      // checkSumAdjustment placeholder
  set16(head, 50, 1);     // long loca

  // 5. cmap: format 12 (full Unicode) + format 4 (BMP).
  struct MapEntry { uint32_t cp; uint16_t gid; };
  std::vector<MapEntry> mapped;
  for (uint32_t cp : codepoints) {
    const uint16_t og = font.glyph_for(cp);
    if (og == 0) continue;
    mapped.push_back({cp, old_to_new[og]});
  }
  std::sort(mapped.begin(), mapped.end(), [](const MapEntry& a, const MapEntry& b) { return a.cp < b.cp; });
  std::vector<uint8_t> fmt12;
  wr16(fmt12, 12);
  wr16(fmt12, 0);
  wr32(fmt12, 0);  // length patched later
  wr32(fmt12, 0);  // language
  struct Group { uint32_t start, end, gid; };
  std::vector<Group> groups;
  for (const auto& e : mapped) {
    if (!groups.empty() && e.cp == groups.back().end + 1 && e.gid == groups.back().gid + (e.cp - groups.back().start)) {
      groups.back().end = e.cp;
    } else {
      groups.push_back({e.cp, e.cp, e.gid});
    }
  }
  wr32(fmt12, static_cast<uint32_t>(groups.size()));
  for (const auto& g : groups) {
    wr32(fmt12, g.start);
    wr32(fmt12, g.end);
    wr32(fmt12, g.gid);
  }
  set32(fmt12, 4, static_cast<uint32_t>(fmt12.size()));

  std::vector<uint8_t> fmt4;
  {
    struct Seg { uint16_t start, end, delta; };
    std::vector<Seg> segs;
    for (const auto& e : mapped) {
      if (e.cp > 0xFFFE) continue;
      const uint16_t cp = static_cast<uint16_t>(e.cp);
      const uint16_t delta = static_cast<uint16_t>(e.gid - cp);
      if (!segs.empty() && cp == segs.back().end + 1 && delta == segs.back().delta) {
        segs.back().end = cp;
      } else {
        segs.push_back({cp, cp, delta});
      }
    }
    segs.push_back({0xFFFF, 0xFFFF, 1});
    const uint16_t seg_count = static_cast<uint16_t>(segs.size());
    uint16_t entry_selector = 0;
    while ((1u << (entry_selector + 1)) <= seg_count) ++entry_selector;
    const uint16_t search_range = static_cast<uint16_t>(2u * (1u << entry_selector));
    wr16(fmt4, 4);
    wr16(fmt4, static_cast<uint16_t>(16 + 8 * seg_count));
    wr16(fmt4, 0);
    wr16(fmt4, static_cast<uint16_t>(seg_count * 2));
    wr16(fmt4, search_range);
    wr16(fmt4, entry_selector);
    wr16(fmt4, static_cast<uint16_t>(seg_count * 2 - search_range));
    for (const auto& s : segs) wr16(fmt4, s.end);
    wr16(fmt4, 0);  // reservedPad
    for (const auto& s : segs) wr16(fmt4, s.start);
    for (const auto& s : segs) wr16(fmt4, s.delta);
    for (size_t i = 0; i < segs.size(); ++i) wr16(fmt4, 0);  // idRangeOffset
  }
  std::vector<uint8_t> cmap;
  wr16(cmap, 0);
  wr16(cmap, 2);
  const size_t rec_size = 8;
  const size_t fmt4_off = 4 + 2 * rec_size;
  const size_t fmt12_off = (fmt4_off + fmt4.size() + 3) & ~static_cast<size_t>(3);
  wr16(cmap, 3);
  wr16(cmap, 1);
  wr32(cmap, static_cast<uint32_t>(fmt4_off));
  wr16(cmap, 3);
  wr16(cmap, 10);
  wr32(cmap, static_cast<uint32_t>(fmt12_off));
  cmap.insert(cmap.end(), fmt4.begin(), fmt4.end());
  while (cmap.size() < fmt12_off) cmap.push_back(0);
  cmap.insert(cmap.end(), fmt12.begin(), fmt12.end());

  // 6. post v3.0
  std::vector<uint8_t> post;
  wr32(post, 0x00030000);
  wr32(post, 0);
  wr16(post, static_cast<uint16_t>(-100));
  wr16(post, 50);
  wr32(post, 1);
  for (int i = 0; i < 4; ++i) wr32(post, 0);

  // 7. Assemble sfnt.
  std::vector<std::pair<std::string, std::vector<uint8_t>>> tables = {
      {"cmap", std::move(cmap)}, {"glyf", std::move(glyf)}, {"head", std::move(head)},
      {"hhea", std::move(hhea)}, {"hmtx", std::move(hmtx)}, {"loca", std::move(loca_bytes)},
      {"maxp", std::move(maxp)}, {"post", std::move(post)},
  };
  if (font.has_table("OS/2")) tables.emplace_back("OS/2", font.table("OS/2"));
  if (font.has_table("name")) tables.emplace_back("name", font.table("name"));
  for (const char* optional : {"cvt ", "fpgm", "prep"}) {
    if (font.has_table(optional)) tables.emplace_back(optional, font.table(optional));
  }
  std::sort(tables.begin(), tables.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  const uint16_t n = static_cast<uint16_t>(tables.size());
  std::vector<uint8_t> out;
  wr32(out, 0x00010000);
  wr16(out, n);
  uint16_t entry_selector = 0;
  while ((1u << (entry_selector + 1)) <= n) ++entry_selector;
  const uint16_t search_range = static_cast<uint16_t>(16u * (1u << entry_selector));
  wr16(out, search_range);
  wr16(out, entry_selector);
  wr16(out, static_cast<uint16_t>(16u * n - search_range));
  std::vector<uint8_t> directory(16 * n, 0);
  std::vector<uint8_t> body;
  size_t head_out_offset = 0;
  for (uint16_t i = 0; i < n; ++i) {
    const size_t table_offset = 12 + 16 * n + body.size();
    const auto& bytes = tables[i].second;
    uint8_t* rec = directory.data() + 16 * i;
    std::memcpy(rec, tables[i].first.data(), 4);
    const uint32_t csum = checksum_bytes(bytes.data(), bytes.size());
    rec[4] = static_cast<uint8_t>(csum >> 24);
    rec[5] = static_cast<uint8_t>(csum >> 16);
    rec[6] = static_cast<uint8_t>(csum >> 8);
    rec[7] = static_cast<uint8_t>(csum);
    const uint32_t off32 = static_cast<uint32_t>(table_offset);
    rec[8] = static_cast<uint8_t>(off32 >> 24);
    rec[9] = static_cast<uint8_t>(off32 >> 16);
    rec[10] = static_cast<uint8_t>(off32 >> 8);
    rec[11] = static_cast<uint8_t>(off32);
    const uint32_t len32 = static_cast<uint32_t>(bytes.size());
    rec[12] = static_cast<uint8_t>(len32 >> 24);
    rec[13] = static_cast<uint8_t>(len32 >> 16);
    rec[14] = static_cast<uint8_t>(len32 >> 8);
    rec[15] = static_cast<uint8_t>(len32);
    if (tables[i].first == "head") head_out_offset = table_offset;
    body.insert(body.end(), bytes.begin(), bytes.end());
    while (body.size() % 4 != 0) body.push_back(0);
  }
  out.insert(out.end(), directory.begin(), directory.end());
  out.insert(out.end(), body.begin(), body.end());
  const uint32_t whole = checksum_bytes(out.data(), out.size());
  if (head_out_offset + 12 <= out.size()) set32(out, head_out_offset + 8, 0xB1B0AFBAu - whole);
  if (!head_out_offset) throw std::runtime_error("subsetter failed to place head table");

  // 8. Result metadata.
  TtfSubset subset;
  subset.font_bytes = std::move(out);
  const double scale = 1000.0 / font.units_per_em();
  subset.ascender_1000 = static_cast<int>(std::lround(font.ascender() * scale));
  subset.descender_1000 = static_cast<int>(std::lround(font.descender() * scale));
  subset.cap_height_1000 = static_cast<int>(std::lround(font.cap_height() * scale));
  for (int i = 0; i < 4; ++i) subset.bbox_1000[i] = static_cast<int>(std::lround(font.bbox(i) * scale));
  for (const auto& e : mapped) {
    const uint16_t ng = e.gid;
    subset.codepoint_to_gid[e.cp] = ng;
    if (!subset.gid_to_codepoint.count(ng)) subset.gid_to_codepoint[ng] = e.cp;
    const uint16_t og = font.glyph_for(e.cp);
    subset.gid_advance_1000[ng] = static_cast<uint16_t>(std::lround(font.advance_width(og) * scale));
  }
  return subset;
}

std::string TtfSubset::encode_hex(const std::string& utf8) const {
  static const char* kHex = "0123456789ABCDEF";
  std::string out;
  for (uint32_t cp : decode_utf8(utf8)) {
    uint16_t gid = 0;
    const auto it = codepoint_to_gid.find(cp);
    if (it != codepoint_to_gid.end()) gid = it->second;
    out.push_back(kHex[(gid >> 12) & 0xF]);
    out.push_back(kHex[(gid >> 8) & 0xF]);
    out.push_back(kHex[(gid >> 4) & 0xF]);
    out.push_back(kHex[gid & 0xF]);
  }
  return out;
}

double TtfSubset::text_width(const std::string& utf8, double size) const {
  double width = 0.0;
  for (uint32_t cp : decode_utf8(utf8)) {
    const auto it = codepoint_to_gid.find(cp);
    if (it != codepoint_to_gid.end()) {
      const auto adv = gid_advance_1000.find(it->second);
      width += (adv == gid_advance_1000.end() ? 1000.0 : adv->second) / 1000.0 * size;
    } else {
      width += (cp < 0x80 ? (cp == ' ' ? 0.28 : 0.52) : 1.0) * size;
    }
  }
  return width;
}

std::string TtfSubset::tounicode_cmap() const {
  std::string out =
      "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
      "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
      "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
      "1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n";
  std::vector<std::pair<uint16_t, uint32_t>> items;
  for (const auto& kv : gid_to_codepoint) items.push_back(kv);
  std::sort(items.begin(), items.end());
  for (size_t start = 0; start < items.size(); start += 100) {
    const size_t count = std::min<size_t>(100, items.size() - start);
    out += std::to_string(count) + " beginbfchar\n";
    for (size_t i = 0; i < count; ++i) {
      const uint16_t gid = items[start + i].first;
      char src[8];
      std::snprintf(src, sizeof(src), "<%04X> ", gid);
      out += src;
      out += "<" + utf16be_hex(items[start + i].second) + ">\n";
    }
    out += "endbfchar\n";
  }
  out += "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n";
  return out;
}

}  // namespace ocrpro::exporter
