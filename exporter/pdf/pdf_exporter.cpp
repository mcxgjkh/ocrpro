#include "pdf/pdf_exporter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>

#include <zlib.h>

#include "pdf/ttf_font.hpp"

namespace ocrpro::exporter {

namespace {

constexpr double kA4Width = 595.28;
constexpr double kA4Height = 841.89;
constexpr double kPxToPt = 0.75;  // 96 DPI pixels -> PDF points

std::vector<uint32_t> utf8_to_codepoints(const std::string& s) {
  std::vector<uint32_t> out;
  size_t i = 0;
  while (i < s.size()) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    uint32_t cp = 0xFFFD;
    size_t len = 1;
    if (c < 0x80) {
      cp = c;
    } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
      len = 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
      len = 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) |
           (s[i + 3] & 0x3F);
      len = 4;
    }
    out.push_back(cp > 0xFFFF ? 0xFFFD : cp);
    i += len;
  }
  return out;
}

std::string utf8_of(uint32_t cp) {
  std::string ch;
  if (cp < 0x80) {
    ch.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    ch.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    ch.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    ch.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    ch.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    ch.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
  return ch;
}

std::string utf16be_hex(const std::string& text, std::set<uint32_t>* used_codepoints) {
  static const char* kHex = "0123456789ABCDEF";
  std::string out;
  for (uint32_t cp : utf8_to_codepoints(text)) {
    if (used_codepoints) used_codepoints->insert(cp);
    out.push_back(kHex[(cp >> 12) & 0xF]);
    out.push_back(kHex[(cp >> 8) & 0xF]);
    out.push_back(kHex[(cp >> 4) & 0xF]);
    out.push_back(kHex[cp & 0xF]);
  }
  return out;
}

class PdfWriter {
 public:
  PdfWriter() : objects_(2) {}  // 1 = catalog, 2 = pages

  int add_object(const std::string& body) {
    objects_.push_back(body);
    return static_cast<int>(objects_.size());
  }

  int add_stream(const std::string& dict_entries, const std::string& data) {
    const std::string body = "<< " + dict_entries + " /Length " + std::to_string(data.size()) +
                             " >>\nstream\n" + data + "\nendstream";
    return add_object(body);
  }

  void set_object(int id, const std::string& body) {
    if (id <= 0 || static_cast<size_t>(id) > objects_.size()) throw std::out_of_range("bad object id");
    objects_[static_cast<size_t>(id - 1)] = body;
  }

  std::vector<uint8_t> finish(int root_object) {
    std::string out = "%PDF-1.7\n%\xE2\xE3\xCF\xD3\n";
    std::vector<size_t> offsets(objects_.size(), 0);
    for (size_t i = 0; i < objects_.size(); ++i) {
      offsets[i] = out.size();
      out += std::to_string(i + 1) + " 0 obj\n" + objects_[i] + "\nendobj\n";
    }
    const size_t xref_offset = out.size();
    out += "xref\n0 " + std::to_string(objects_.size() + 1) + "\n";
    out += "0000000000 65535 f \n";
    for (size_t i = 0; i < objects_.size(); ++i) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%010zu 00000 n \n", offsets[i]);
      out += buf;
    }
    out += "trailer\n<< /Size " + std::to_string(objects_.size() + 1) + " /Root " +
           std::to_string(root_object) + " 0 R >>\nstartxref\n" + std::to_string(xref_offset) +
           "\n%%EOF\n";
    return std::vector<uint8_t>(out.begin(), out.end());
  }

 private:
  std::vector<std::string> objects_;
};

std::string deflate_bytes(const std::vector<uint8_t>& input) {
  uLongf bound = compressBound(static_cast<uLong>(input.size()));
  std::string out;
  out.resize(bound);
  const int rc = compress2(reinterpret_cast<Bytef*>(out.data()), &bound, input.data(),
                           static_cast<uLong>(input.size()), Z_DEFAULT_COMPRESSION);
  if (rc != Z_OK) throw std::runtime_error("zlib compress failed");
  out.resize(bound);
  return out;
}

std::string deflate_string(const std::string& input) {
  return deflate_bytes(std::vector<uint8_t>(input.begin(), input.end()));
}

std::vector<uint8_t> image_to_rgb_bytes(const image::Image& img) {
  const size_t pixels = static_cast<size_t>(img.width) * img.height;
  if (img.channels == 3) return img.data;
  std::vector<uint8_t> rgb(pixels * 3);
  if (img.channels == 1) {
    for (size_t i = 0; i < pixels; ++i) {
      rgb[i * 3] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = img.data[i];
    }
  } else {
    for (size_t i = 0; i < pixels; ++i) {
      rgb[i * 3] = img.data[i * 4];
      rgb[i * 3 + 1] = img.data[i * 4 + 1];
      rgb[i * 3 + 2] = img.data[i * 4 + 2];
    }
  }
  return rgb;
}

std::string block_text(const odm::Page& page, const odm::LayoutBlock& block) {
  std::string out;
  bool first = true;
  for (const auto& nid : block.node_ids) {
    const auto* n = page.find_node(nid);
    if (!n) continue;
    if (!first) out += " ";
    out += n->text;
    first = false;
  }
  return out;
}

struct TextEncoder {
  const TtfSubset* subset = nullptr;   // non-null -> embedded TrueType glyph IDs
  std::set<uint32_t>* used = nullptr;  // used only for fallback CID/Unicode fonts

  std::string hex(const std::string& text) const {
    return subset ? subset->encode_hex(text) : utf16be_hex(text, used);
  }
  double char_width(uint32_t cp, double size) const {
    if (!subset) return (cp < 0x80 ? (cp == ' ' ? 0.28 : 0.52) : 1.0) * size;
    const auto it = subset->codepoint_to_gid.find(cp);
    if (it != subset->codepoint_to_gid.end()) {
      const auto adv = subset->gid_advance_1000.find(it->second);
      return (adv == subset->gid_advance_1000.end() ? 1000.0 : adv->second) / 1000.0 * size;
    }
    return (cp < 0x80 ? (cp == ' ' ? 0.28 : 0.52) : 1.0) * size;
  }
};

struct FlowImage {
  std::string name;  // PDF XObject name on the page, e.g. /Im1
  image::Image image;
};

struct TextFlow {
  double page_width = kA4Width;
  double page_height = kA4Height;
  double margin = 50.0;
  double y = 0.0;
  std::string content;
  TextEncoder encoder;
  std::vector<FlowImage> images;
  bool text_open = false;

  void begin() {
    content += "BT\n";
    y = page_height - margin;
    text_open = true;
  }
  void new_page() {
    if (text_open) {
      content += "ET\n";
      text_open = false;
    }
    begin();
  }
  void end() {
    if (text_open) {
      content += "ET\n";
      text_open = false;
    }
  }
  /// Places an image block in the flow (cropped page region); returns false when the
  /// image is unusable. XObject names are local to the page.
  bool add_image(const image::Image& img) {
    if (img.empty() || img.width <= 0 || img.height <= 0) return false;
    const double usable = page_width - 2 * margin;
    double w = img.width * kPxToPt;
    double h = img.height * kPxToPt;
    if (w > usable) {
      h *= usable / w;
      w = usable;
    }
    const double max_h = page_height - 2 * margin;
    if (h > max_h) {
      w *= max_h / h;
      h = max_h;
    }
    if (w <= 0 || h <= 0) return false;
    if (y - h < margin) new_page();
    if (text_open) {
      content += "ET\n";
      text_open = false;
    }
    const std::string name = "/Im" + std::to_string(images.size() + 1);
    images.push_back({name, img});
    char buf[160];
    const double y0 = y - h;
    std::snprintf(buf, sizeof(buf), "q\n%.2f 0 0 %.2f %.2f %.2f cm\n%s Do\nQ\n", w, h,
                  margin, y0, name.c_str());
    content += buf;
    y = y0 - 6.0;
    content += "BT\n";
    text_open = true;
    return true;
  }
  void line(const std::string& text, double size, double x) {
    if (y - size * 1.25 < margin) new_page();
    y -= size * 1.25;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "/F1 %.1f Tf\n1 0 0 1 %.2f %.2f Tm\n", size, x, y);
    content += buf;
    content += "<" + encoder.hex(text) + "> Tj\n";
  }
  void paragraph(const std::string& text, double size, double indent) {
    const double usable = page_width - 2 * margin - indent;
    std::string line_text;
    double width = 0.0;
    for (uint32_t cp : utf8_to_codepoints(text)) {
      const double cw = encoder.char_width(cp, size);
      if (width + cw > usable && !line_text.empty()) {
        line(line_text, size, margin + indent);
        line_text.clear();
        width = 0.0;
      }
      line_text += utf8_of(cp);
      width += cw;
    }
    if (!line_text.empty()) line(line_text, size, margin + indent);
  }
};

std::string build_tounicode(const std::set<uint32_t>& used) {
  std::ostringstream out;
  out << "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
         "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
         "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
         "1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n";
  const std::vector<uint32_t> cps(used.begin(), used.end());
  for (size_t start = 0; start < cps.size(); start += 100) {
    const size_t count = std::min<size_t>(100, cps.size() - start);
    out << count << " beginbfchar\n";
    for (size_t i = 0; i < count; ++i) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "<%04X> <%04X>\n", cps[start + i], cps[start + i]);
      out << buf;
    }
    out << "endbfchar\n";
  }
  out << "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n";
  return out.str();
}

struct BuiltPage {
  std::string content;
  double width = kA4Width;
  double height = kA4Height;
  bool has_image = false;
  int image_obj = 0;
  std::vector<FlowImage> images;  // Image blocks embedded in text mode
};

void collect_text_codepoints(const odm::Document& doc, std::set<uint32_t>& out) {
  auto add = [&](const std::string& s) {
    for (uint32_t cp : utf8_to_codepoints(s)) out.insert(cp);
  };
  for (const auto& page : doc.pages) {
    for (const auto& n : page.nodes) add(n.text);
    for (const auto& b : page.blocks) {
      if (!b.formula_latex.empty()) add(b.formula_latex);
      for (const auto& row : b.table_cells) {
        for (const auto& cell : row) add(cell);
      }
    }
  }
  out.insert(' ');
}

std::optional<image::Image> load_pdf_page_image(const odm::Page& page,
                                                const PdfExportOptions& options,
                                                size_t page_index) {
  if (page_index < options.page_images.size() && !options.page_images[page_index].empty()) {
    return options.page_images[page_index];
  }
  if (!options.embed_images || page.original_image.empty()) return std::nullopt;
  std::vector<std::string> candidates{page.original_image};
  if (!options.image_root.empty()) {
    const char last = options.image_root.back();
    candidates.insert(candidates.begin(),
                      last == '/' || last == '\\' ? options.image_root + page.original_image
                                                    : options.image_root + "/" + page.original_image);
  }
  for (const auto& candidate : candidates) {
    try {
      image::Image img = image::load(candidate);
      if (!img.empty()) return img;
    } catch (...) {
    }
  }
  return std::nullopt;
}

std::optional<image::Image> crop_pdf_image(const image::Image& source, const Rect& region) {
  if (source.empty()) return std::nullopt;
  const int x0 = std::clamp(static_cast<int>(std::floor(region.x)), 0, source.width - 1);
  const int y0 = std::clamp(static_cast<int>(std::floor(region.y)), 0, source.height - 1);
  const int x1 = std::clamp(static_cast<int>(std::ceil(region.x + region.w)), x0 + 1, source.width);
  const int y1 = std::clamp(static_cast<int>(std::ceil(region.y + region.h)), y0 + 1, source.height);
  const int w = x1 - x0;
  const int h = y1 - y0;
  if (w < 4 || h < 4) return std::nullopt;
  image::Image out(w, h, source.channels);
  const size_t row_bytes = static_cast<size_t>(w) * source.channels;
  for (int row = 0; row < h; ++row) {
    const uint8_t* src = source.pixel(x0, y0 + row);
    std::copy(src, src + row_bytes, out.data.data() + static_cast<size_t>(row) * row_bytes);
  }
  return out;
}

}  // namespace

std::vector<uint8_t> build_pdf(const odm::Document& doc, const PdfExportOptions& options) {
  if (doc.pages.empty()) throw std::invalid_argument("document has no pages");
  if (options.fidelity && options.page_images.size() < doc.pages.size()) {
    throw std::invalid_argument("fidelity PDF requires one page image per page");
  }

  // Optional TrueType CJK subset. Loading failure is not fatal: fall back to CID font.
  TtfSubset embedded_subset;
  bool embedded = false;
  if (!options.font_path.empty()) {
    try {
      const TtfFont font = TtfFont::load(options.font_path, 0);
      std::set<uint32_t> wanted;
      collect_text_codepoints(doc, wanted);
      embedded_subset = subset_truetype(font, wanted);
      embedded = true;
    } catch (const std::exception&) {
      embedded = false;
    }
  }

  std::set<uint32_t> used_codepoints;
  TextEncoder encoder;
  encoder.subset = embedded ? &embedded_subset : nullptr;
  encoder.used = &used_codepoints;
  std::vector<BuiltPage> built_pages;

  if (!options.fidelity) {
    for (size_t pi = 0; pi < doc.pages.size(); ++pi) {
      const auto& page = doc.pages[pi];
      const std::optional<image::Image> page_image = load_pdf_page_image(page, options, pi);
      TextFlow flow;
      flow.encoder = encoder;
      flow.begin();
      for (const auto& block : page.blocks) {
        const std::string text = block_text(page, block);
        switch (block.type) {
          case odm::BlockType::Heading: {
            const int level = std::clamp(block.level <= 0 ? 1 : block.level, 1, 6);
            const double sizes[] = {20.0, 17.0, 15.0, 13.5, 12.5, 12.5};
            flow.paragraph(text, sizes[level - 1], 0.0);
            break;
          }
          case odm::BlockType::List: {
            for (const auto& nid : block.node_ids) {
              const auto* n = page.find_node(nid);
              if (!n) continue;
              const std::string prefix =
                  n->ordered_list ? (std::to_string(n->list_number) + ". ") : std::string("\u2022 ");
              const double indent = 12.0 + std::max(0, n->list_level) * 14.0;
              flow.paragraph(prefix + n->text, 11.5, indent);
            }
            break;
          }
          case odm::BlockType::Formula: {
            std::string formula = block.formula_latex.empty() ? text : block.formula_latex;
            if (block.unrecognized) {
              formula = "[\u516c\u5f0f\u672a\u8bc6\u522b\uff0c\u8bf7\u6838\u5bf9\u539f\u56fe]";
            }
            flow.paragraph(formula, 12.0, 24.0);
            break;
          }
          case odm::BlockType::Table: {
            for (const auto& row : block.table_cells) {
              std::string line_text;
              for (size_t i = 0; i < row.size(); ++i) {
                if (i > 0) line_text += " | ";
                line_text += row[i];
              }
              flow.paragraph(line_text, 11.0, 12.0);
            }
            break;
          }
          case odm::BlockType::Image: {
            bool placed = false;
            if (options.embed_images && page_image) {
              const auto crop = crop_pdf_image(*page_image, block.bbox);
              if (crop) placed = flow.add_image(*crop);
            }
            if (!placed) flow.paragraph("[\u56fe\u50cf\u533a\u57df]", 11.0, 0.0);
            break;
          }
          default:
            flow.paragraph(text, 11.5, 0.0);
            break;
        }
      }
      flow.end();
      BuiltPage bp;
      bp.content = flow.content;
      bp.width = flow.page_width;
      bp.height = flow.page_height;
      bp.images = std::move(flow.images);
      built_pages.push_back(std::move(bp));
    }
  } else {
    for (size_t pi = 0; pi < doc.pages.size(); ++pi) {
      const auto& page = doc.pages[pi];
      const image::Image& img = options.page_images[pi];
      if (img.empty()) throw std::invalid_argument("fidelity PDF page image is empty");
      const double pw = img.width * kPxToPt;
      const double ph = img.height * kPxToPt;
      std::string content = "q\n";
      {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%.2f 0 0 %.2f 0 0 cm\n", pw, ph);
        content += buf;
      }
      content += "/Im0 Do\nQ\nBT\n3 Tr\n";
      for (const auto& n : page.nodes) {
        const double size = std::max(6.0, n.bbox.h * kPxToPt * 0.8);
        const double x = n.bbox.x * kPxToPt;
        const double y = ph - n.bbox.bottom() * kPxToPt + 0.2 * size;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "/F1 %.1f Tf\n1 0 0 1 %.2f %.2f Tm\n", size, x, y);
        content += buf;
        content += "<" + encoder.hex(n.text) + "> Tj\n";
      }
      content += "ET\n";
      BuiltPage bp;
      bp.content = content;
      bp.width = pw;
      bp.height = ph;
      bp.has_image = true;
      built_pages.push_back(std::move(bp));
    }
  }

  PdfWriter pdf;
  int font_id = 0;
  if (embedded) {
    const TtfSubset& s = embedded_subset;
    const int font_file = pdf.add_stream(
        "/Length1 " + std::to_string(s.font_bytes.size()) + " /Filter /FlateDecode",
        deflate_bytes(s.font_bytes));
    const int tounicode = pdf.add_stream("", s.tounicode_cmap());
    std::string desc = "<< /Type /FontDescriptor /FontName /OCRProCJK /Flags 4 /FontBBox [" +
                       std::to_string(s.bbox_1000[0]) + " " + std::to_string(s.bbox_1000[1]) + " " +
                       std::to_string(s.bbox_1000[2]) + " " + std::to_string(s.bbox_1000[3]) +
                       "] /ItalicAngle 0 /Ascent " + std::to_string(s.ascender_1000) +
                       " /Descent " + std::to_string(s.descender_1000) + " /CapHeight " +
                       std::to_string(s.cap_height_1000) + " /StemV 80 /FontFile2 " +
                       std::to_string(font_file) + " 0 R >>";
    const int descriptor = pdf.add_object(desc);
    std::string widths = "[1 [";
    uint16_t max_gid = 0;
    for (const auto& kv : s.gid_advance_1000) max_gid = std::max(max_gid, kv.first);
    for (uint16_t gid = 1; gid <= max_gid; ++gid) {
      const auto it = s.gid_advance_1000.find(gid);
      widths += std::to_string(it == s.gid_advance_1000.end() ? 0 : it->second);
      if (gid != max_gid) widths += " ";
    }
    widths += "]]";
    std::string cid = "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /OCRProCJK "
                      "/CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> "
                      "/FontDescriptor " +
                      std::to_string(descriptor) + " 0 R /CIDToGIDMap /Identity /DW 1000 /W " +
                      widths + " >>";
    const int cid_id = pdf.add_object(cid);
    font_id = pdf.add_object("<< /Type /Font /Subtype /Type0 /BaseFont /OCRProCJK /Encoding /Identity-H "
                             "/DescendantFonts [" + std::to_string(cid_id) + " 0 R] /ToUnicode " +
                             std::to_string(tounicode) + " 0 R >>");
  } else {
    // Built-in CID font fallback (readers supply STSong-Light).
    const int cid_id = pdf.add_object(
        "<< /Type /Font /Subtype /CIDFontType0 /BaseFont /STSong-Light "
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (GB1) /Supplement 4 >> "
        "/FontDescriptor " + std::to_string(pdf.add_object("")) + " 0 R /DW 1000 >>");
    // Fill the descriptor object deterministically (object ids are allocated in order).
    pdf.set_object(cid_id - 1,
                   "<< /Type /FontDescriptor /FontName /STSong-Light /Flags 6 "
                   "/FontBBox [-25 -254 1000 880] /ItalicAngle 0 /Ascent 880 /Descent -120 "
                   "/CapHeight 880 /StemV 93 >>");
    const int tounicode = pdf.add_stream("", build_tounicode(used_codepoints));
    font_id = pdf.add_object(
        "<< /Type /Font /Subtype /Type0 /BaseFont /STSong-Light /Encoding /UniGB-UTF16-H "
        "/DescendantFonts [" + std::to_string(cid_id) + " 0 R] /ToUnicode " +
        std::to_string(tounicode) + " 0 R >>");
  }

  std::vector<int> page_object_ids;
  for (auto& bp : built_pages) {
    std::string resources = "<< /Font << /F1 " + std::to_string(font_id) + " 0 R >>";
    std::string xobjects;
    if (bp.has_image) {
      const image::Image& img = options.page_images[&bp - built_pages.data()];
      const std::string compressed = deflate_bytes(image_to_rgb_bytes(img));
      bp.image_obj = pdf.add_stream(
          "/Type /XObject /Subtype /Image /Width " + std::to_string(img.width) + " /Height " +
              std::to_string(img.height) + " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode",
          compressed);
      xobjects += " /Im0 " + std::to_string(bp.image_obj) + " 0 R";
    }
    for (const auto& fi : bp.images) {
      const std::string compressed = deflate_bytes(image_to_rgb_bytes(fi.image));
      const int obj = pdf.add_stream(
          "/Type /XObject /Subtype /Image /Width " + std::to_string(fi.image.width) + " /Height " +
              std::to_string(fi.image.height) + " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode",
          compressed);
      xobjects += " " + fi.name + " " + std::to_string(obj) + " 0 R";
    }
    if (!xobjects.empty()) resources += " /XObject <<" + xobjects + " >>";
    resources += " >>";
    const int content_id = pdf.add_stream("", bp.content);
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.2f %.2f] /Resources %s "
                  "/Contents %d 0 R >>",
                  bp.width, bp.height, resources.c_str(), content_id);
    page_object_ids.push_back(pdf.add_object(buf));
  }

  std::string kids;
  for (size_t i = 0; i < page_object_ids.size(); ++i) {
    if (i > 0) kids += " ";
    kids += std::to_string(page_object_ids[i]) + " 0 R";
  }
  pdf.set_object(1, "<< /Type /Catalog /Pages 2 0 R >>");
  pdf.set_object(2, "<< /Type /Pages /Kids [" + kids + "] /Count " +
                        std::to_string(page_object_ids.size()) + " >>");
  return pdf.finish(1);
}

PdfExportResult export_pdf(const odm::Document& doc, const std::string& output_path,
                           const PdfExportOptions& options) {
  PdfExportResult result;
  result.output_path = output_path;
  try {
    const auto bytes = build_pdf(doc, options);
    std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
    if (!out) {
      result.error = "cannot open output file: " + output_path;
      return result;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
      result.error = "failed writing PDF";
      return result;
    }
    result.bytes_written = bytes.size();
    result.ok = true;
  } catch (const std::exception& e) {
    result.error = e.what();
  }
  return result;
}

}  // namespace ocrpro::exporter
