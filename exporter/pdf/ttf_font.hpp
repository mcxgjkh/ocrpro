#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace ocrpro::exporter {

/// Parsed TrueType font (supports standalone .ttf and face 0 of a .ttc collection).
/// Only tables needed for CJK text PDF embedding/subsetting are exposed.
class TtfFont {
 public:
  static TtfFont load(const std::string& path, int face_index = 0);

  bool valid() const { return valid_; }
  uint16_t glyph_for(uint32_t codepoint) const;  // 0 when not mapped
  uint16_t advance_width(uint16_t gid) const;     // font units
  int units_per_em() const { return units_per_em_; }
  int ascender() const { return ascender_; }
  int descender() const { return descender_; }
  int cap_height() const { return cap_height_; }
  int bbox(int i) const { return bbox_[i]; }

  // Raw table access (public for the subsetter).
  const std::vector<uint8_t>& bytes() const { return data_; }
  bool has_table(const std::string& tag) const;
  const std::vector<uint8_t>& table(const std::string& tag) const;
  bool glyph_data(uint16_t gid, const uint8_t*& data, size_t& size) const;
  uint16_t num_glyphs() const { return num_glyphs_; }
  uint16_t glyph_lsb(uint16_t gid) const;
  bool is_composite(uint16_t gid) const;

 private:
  std::vector<uint8_t> data_;
  std::unordered_map<std::string, std::vector<uint8_t>> tables_;
  std::unordered_map<std::string, size_t> table_offsets_;
  std::unordered_map<uint32_t, uint16_t> cmap_;
  std::unordered_map<uint16_t, uint16_t> advances_;  // gid -> advance width (font units)
  std::vector<uint32_t> loca_;
  std::vector<uint16_t> lsb_;
  uint16_t num_glyphs_ = 0;
  int units_per_em_ = 1000;
  int ascender_ = 800;
  int descender_ = -200;
  int cap_height_ = 700;
  int bbox_[4] = {0, 0, 1000, 1000};
  bool valid_ = false;

  friend class TtfSubsetter;
};

struct TtfSubset {
  std::vector<uint8_t> font_bytes;
  std::unordered_map<uint32_t, uint16_t> codepoint_to_gid;
  std::unordered_map<uint16_t, uint32_t> gid_to_codepoint;
  std::unordered_map<uint16_t, uint16_t> gid_advance_1000;  // advance in 1/1000 em
  std::string base_font = "OCRProCJK";
  int ascender_1000 = 880;
  int descender_1000 = -120;
  int cap_height_1000 = 700;
  int bbox_1000[4] = {-100, -250, 1100, 900};

  /// Encodes text as Identity-H 4-hex-digit glyph IDs; unmapped chars use gid 0.
  std::string encode_hex(const std::string& utf8) const;
  /// Width of the encoded text at `size` points.
  double text_width(const std::string& utf8, double size) const;
  /// Build a ToUnicode CMap stream covering the subset.
  std::string tounicode_cmap() const;
};

/// Builds a minimal valid TrueType subset containing the given Unicode codepoints and
/// all composite-glyph dependencies. Glyph IDs are reassigned starting at 1.
TtfSubset subset_truetype(const TtfFont& font, const std::set<uint32_t>& codepoints);

}  // namespace ocrpro::exporter
