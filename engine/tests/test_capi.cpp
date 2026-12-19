#include "capi/ocrpro_c_api.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "test_framework.hpp"
#include "test_paths.hpp"

OCRPRO_TEST(capi_version_and_error_handling) {
  CHECK(ocrpro_version() != nullptr);
  CHECK(std::strlen(ocrpro_version()) > 0);
  CHECK(std::strlen(ocrpro_last_error()) == 0);

  OcrproDocument* bad = ocrpro_document_from_json("{not json");
  CHECK(bad == nullptr);
  CHECK(std::strlen(ocrpro_last_error()) > 0);
}

OCRPRO_TEST(capi_document_edit_roundtrip_and_exports) {
  const char* json = R"({
    "odm_version": "1.0.0",
    "metadata": {"title": "C API note"},
    "pages": [{
      "index": 0,
      "width": 600, "height": 800,
      "layout_blocks": [
        {"id": "b1", "type": "paragraph", "bbox": {"x":50,"y":50,"w":400,"h":30}, "node_ids": ["n1"]}
      ],
      "ocr_results": [{
        "id": "n1",
        "original_text": "原始文本",
        "text": "原始文本",
        "confidence": 0.5,
        "confidence_level": "low",
        "kind": "zh",
        "bbox": {"x":50,"y":50,"w":400,"h":30},
        "block_id": "b1",
        "needs_review": true
      }]
    }],
    "confidence_info": {"review_count": 1}
  })";
  OcrproDocument* doc = ocrpro_document_from_json(json);
  REQUIRE(doc != nullptr);
  CHECK_EQ(ocrpro_document_page_count(doc), 1);
  CHECK_EQ(ocrpro_document_review_count(doc), 1);

  char* out_json = ocrpro_document_to_json(doc, 2);
  REQUIRE(out_json != nullptr);
  CHECK(std::string(out_json).find("原始文本") != std::string::npos);
  ocrpro_free(out_json);

  CHECK(ocrpro_document_apply_edit(doc, 0, "n1", "修改后的文本"));
  CHECK_EQ(ocrpro_document_review_count(doc), 0);
  out_json = ocrpro_document_to_json(doc, 0);
  REQUIRE(out_json != nullptr);
  const std::string edited(out_json);
  CHECK(edited.find("修改后的文本") != std::string::npos);
  CHECK(edited.find("original_text") != std::string::npos);
  CHECK(edited.find("原始文本") != std::string::npos);
  ocrpro_free(out_json);

  CHECK(ocrpro_document_undo(doc));
  CHECK_EQ(ocrpro_document_review_count(doc), 1);
  CHECK(ocrpro_document_confirm(doc, 0, "n1"));
  CHECK_EQ(ocrpro_document_review_count(doc), 0);

  CHECK_EQ(ocrpro_export_docx(doc, ::ocrpro::test::temp_path("ocrpro_test_capi.docx").c_str(), 0, 0), 1);
  CHECK_EQ(ocrpro_export_pdf(doc, ::ocrpro::test::temp_path("ocrpro_test_capi.pdf").c_str(), 0, nullptr, 0), 1);
  CHECK_EQ(ocrpro_export_pdf(doc, ::ocrpro::test::temp_path("ocrpro_test_capi_fidelity.pdf").c_str(), 1, nullptr, 0), 0);
  CHECK(std::strlen(ocrpro_last_error()) > 0);

  // Missing node id is an error but does not corrupt the document.
  CHECK_EQ(ocrpro_document_apply_edit(doc, 0, "missing", "x"), 0);
  ocrpro_document_destroy(doc);

  // Simple C ABI smoke test for NULL arguments.
  CHECK_EQ(ocrpro_document_page_count(nullptr), -1);
  CHECK_EQ(ocrpro_document_confirm(nullptr, 0, "x"), 0);
}

OCRPRO_TEST(capi_onnx_engine_end_to_end_when_available) {
  const char* det = std::getenv("OCRPRO_TEST_DET_MODEL");
  const char* rec = std::getenv("OCRPRO_TEST_REC_MODEL");
  if (!det || !*det || !rec || !*rec) {
    return;  // env-gated optional runtime/model test
  }
  OcrproEngine* engine = ocrpro_engine_create_onnx(det, rec, 1);
  REQUIRE(engine != nullptr);
  const char* images[] = {"testdata/original/english/en_notes_01.png"};
  OcrproDocument* doc = ocrpro_engine_process_images(engine, images, 1, "capi native ocr");
  REQUIRE(doc != nullptr);
  CHECK(ocrpro_document_page_count(doc) == 1);
  char* json = ocrpro_document_to_json(doc, 0);
  REQUIRE(json != nullptr);
  const std::string text(json);
  CHECK(text.find("\"ocr_results\"") != std::string::npos);
  CHECK(text.find("Newton") != std::string::npos || text.find("Force") != std::string::npos);
  ocrpro_free(json);
  CHECK(ocrpro_export_docx(doc, ::ocrpro::test::temp_path("ocrpro_capi_native.docx").c_str(), 0, 0) == 1);
  ocrpro_document_destroy(doc);
  ocrpro_engine_destroy(engine);

  // Invalid arguments fail cleanly.
  CHECK(ocrpro_engine_create_onnx(nullptr, rec, 1) == nullptr);
  CHECK(std::strlen(ocrpro_last_error()) > 0);
}

OCRPRO_TEST(capi_engine_records_real_backend_and_rejects_unknown_provider) {
  // Unknown provider names must fail loudly instead of silently running on CPU.
  OcrproEngine* bad = ocrpro_engine_create_onnx_ex("det.onnx", "rec.onnx", 1, "not-a-provider", 1);
  CHECK(bad == nullptr);
  CHECK(std::string(ocrpro_last_error()).find("unknown execution provider") != std::string::npos);

  const char* det = std::getenv("OCRPRO_TEST_DET_MODEL");
  const char* rec = std::getenv("OCRPRO_TEST_REC_MODEL");
  const char* img = std::getenv("OCRPRO_TEST_REAL_IMAGE");
  if (!det || !rec || !img) return;  // env-gated: needs real models
  OcrproEngine* engine = ocrpro_engine_create_onnx_ex(det, rec, 2, "cuda", 1);
  REQUIRE(engine != nullptr);
  const char* paths[1] = {img};
  OcrproDocument* doc = ocrpro_engine_process_images(engine, paths, 1, "provider test");
  REQUIRE(doc != nullptr);
  const std::string json = ocrpro_document_to_json(doc, 0);
  // The recorded provider must be the one that really ran (CPU here: no CUDA build).
  CHECK(json.find("\"engine_info\"") != std::string::npos);
  CHECK(json.find("\"provider\": \"cpu\"") != std::string::npos);
  ocrpro_document_destroy(doc);
  ocrpro_engine_destroy(engine);
}
