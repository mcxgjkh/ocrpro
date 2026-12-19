#include "formula/formula_recognizer.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::formula;

namespace {

class FakeFormulaRecognizer : public IFormulaRecognizer {
 public:
  explicit FakeFormulaRecognizer(std::string latex) : latex_(std::move(latex)) {}
  std::string id() const override { return "fake-formula"; }
  bool available() const override { return true; }
  FormulaResult recognize(const image::Image& crop) const override {
    FormulaResult result;
    if (crop.empty()) {
      result.error = "empty";
      return result;
    }
    if (latex_.empty()) {
      result.error = "unrecognized";
      return result;
    }
    result.latex = latex_;
    result.confidence = 0.9;
    result.ok = true;
    return result;
  }

 private:
  std::string latex_;
};

image::Image tiny_image() {
  image::Image img(8, 8, 1, 255);
  img.pixel(2, 2)[0] = 0;
  return img;
}

}  // namespace

OCRPRO_TEST(formula_latex_whitespace_matches_reference_post_process) {
  // Ground truth produced by rapid_latex_ocr.LaTeXOCR.post_process.
  CHECK_EQ(normalize_latex_whitespace("F = m c^{2}"), std::string("F=m c^{2}"));
  CHECK_EQ(normalize_latex_whitespace("\\operatorname*{ma} x"), std::string("\\operatorname*{ma}x"));
  CHECK_EQ(normalize_latex_whitespace("a + b = c"), std::string("a+b=c"));
  CHECK_EQ(normalize_latex_whitespace("\\frac{1}{2} x"), std::string("\\frac{1}{2}x"));
  CHECK_EQ(normalize_latex_whitespace("\\text {hello world} + 1"), std::string("\\text{helloworld}+1"));
  CHECK_EQ(normalize_latex_whitespace("x y"), std::string("x y"));
  CHECK_EQ(normalize_latex_whitespace("a \\ b"), std::string("a\\ b"));
  CHECK_EQ(normalize_latex_whitespace("{a = b}"), std::string("{a=b}"));
}

OCRPRO_TEST(formula_apply_fills_latex_and_never_invents_formulas) {
  odm::Document doc;
  odm::Page page;
  page.index = 0;
  odm::LayoutBlock block;
  block.id = "b1";
  block.type = odm::BlockType::Formula;
  page.blocks.push_back(block);  // eligible, has image
  block.id = "b2";
  page.blocks.push_back(block);  // eligible, no image
  block.id = "b3";
  block.formula_latex = "x";  // already recognized -> skipped
  page.blocks.push_back(block);
  block.id = "b4";
  block.formula_latex.clear();
  block.unrecognized = true;  // previously failed -> skipped
  page.blocks.push_back(block);
  block.id = "b5";
  block.unrecognized = false;
  block.type = odm::BlockType::Paragraph;  // not a formula -> skipped
  page.blocks.push_back(block);
  doc.pages.push_back(page);

  FakeFormulaRecognizer recognizer("x^{2}");
  FormulaApplyCounters counters = apply_formula_recognizer(
      doc, recognizer, [](const odm::Page&, const odm::LayoutBlock& b) {
        if (b.id == "b2") return image::Image{};
        return tiny_image();
      });
  CHECK_EQ(counters.candidates, 2);
  CHECK_EQ(counters.recognized, 1);
  CHECK_EQ(counters.no_image, 1);
  CHECK_EQ(counters.failed, 0);
  CHECK_EQ(doc.pages[0].blocks[0].formula_latex, std::string("x^{2}"));
  CHECK(!doc.pages[0].blocks[0].unrecognized);
  CHECK(doc.pages[0].blocks[1].formula_latex.empty());
  // Missing image is left untouched (not marked unrecognized) so a later run can retry.
  CHECK(!doc.pages[0].blocks[1].unrecognized);
  CHECK_EQ(doc.pages[0].blocks[2].formula_latex, std::string("x"));
  CHECK(doc.pages[0].blocks[3].unrecognized);
  CHECK(doc.pages[0].blocks[4].formula_latex.empty());
}

OCRPRO_TEST(formula_apply_marks_failed_recognition_unrecognized) {
  odm::Document doc;
  odm::Page page;
  page.index = 0;
  odm::LayoutBlock block;
  block.id = "f1";
  block.type = odm::BlockType::Formula;
  page.blocks.push_back(block);
  doc.pages.push_back(page);

  FakeFormulaRecognizer failing("");
  const FormulaApplyCounters counters = apply_formula_recognizer(
      doc, failing, [](const odm::Page&, const odm::LayoutBlock&) { return tiny_image(); });
  CHECK_EQ(counters.candidates, 1);
  CHECK_EQ(counters.failed, 1);
  CHECK(doc.pages[0].blocks[0].formula_latex.empty());
  CHECK(doc.pages[0].blocks[0].unrecognized);
}

OCRPRO_TEST(onnx_formula_recognizer_reads_synthetic_formula_page_when_available) {
  const char* lib_path = std::getenv("OCRPRO_ONNXRUNTIME_LIB");
  const char* dir = std::getenv("OCRPRO_TEST_FORMULA_DIR");
  if (!lib_path || !*lib_path || !dir || !*dir) {
    std::cout << "  SKIP: set OCRPRO_ONNXRUNTIME_LIB and OCRPRO_TEST_FORMULA_DIR to run\n";
    return;
  }
  const std::string image_path =
      test::repo_path("testdata/original/formula/formula_notes_01.png");
  if (!std::filesystem::exists(image_path)) {
    std::cout << "  SKIP: formula test image missing\n";
    return;
  }
  FormulaRecognizerConfig config;
  const std::string base(dir);
  config.image_resizer_path = base + "/image_resizer.onnx";
  config.encoder_path = base + "/encoder.onnx";
  config.decoder_path = base + "/decoder.onnx";
  config.tokenizer_path = base + "/tokenizer.json";
  config.threads = 1;
  std::string error;
  auto recognizer = OnnxFormulaRecognizer::create(config, &error);
  REQUIRE(recognizer != nullptr);
  CHECK(recognizer->available());
  CHECK(recognizer->vocab_size() >= 1175);

  const image::Image page = image::load(image_path);
  const FormulaResult result = recognizer->recognize(page);
  CHECK_MSG(result.ok, result.error);
  CHECK(!result.latex.empty());
  CHECK(result.confidence > 0.0 && result.confidence <= 1.0);
  // Reference output from the Python rapid_latex_ocr implementation on the same page
  // (verified_synthetic formula page, deterministic greedy decode).
  CHECK_EQ(result.latex, std::string(
      "\\begin{array}{r}{\\mathbf{F}=\\operatorname*{ma}}\\\\ "
      "{\\mathbf{E}=\\mathbf{mc}\\times2}\\\\ {\\mathbf{w}=\\mathbf{s}\\ /\\mathbf{t}}\\\\ "
      "{\\mathbf{a}=\\left(\\mathbf{v}2\\cdot\\mathbf{v}1\\right)/\\mathbf{t}}\\end{array}"));

  // A blank crop must fail explicitly, never produce a formula.
  image::Image blank(64, 64, 3, 255);
  const FormulaResult empty = recognizer->recognize(blank);
  CHECK(!empty.ok);
  CHECK(!empty.error.empty());
}
