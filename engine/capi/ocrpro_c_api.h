#ifndef OCRPRO_C_API_H
#define OCRPRO_C_API_H

#include <stdint.h>

#if defined(_WIN32)
#ifdef OCRPRO_BUILDING_DLL
#define OCRPRO_API __declspec(dllexport)
#else
#define OCRPRO_API __declspec(dllimport)
#endif
#else
#define OCRPRO_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OcrproDocument OcrproDocument;
typedef struct OcrproEngine OcrproEngine;
typedef struct OcrproFormulaRecognizer OcrproFormulaRecognizer;

/* Engine version, e.g. "0.1.0". Static string, do not free. */
OCRPRO_API const char* ocrpro_version(void);

/* Last error message for the calling thread (UTF-8). Empty string when none. */
OCRPRO_API const char* ocrpro_last_error(void);

OCRPRO_API OcrproDocument* ocrpro_document_create(void);
OCRPRO_API void ocrpro_document_destroy(OcrproDocument* doc);

/* Parse ODM JSON. Returns NULL on error and sets last error. */
OCRPRO_API OcrproDocument* ocrpro_document_from_json(const char* json_utf8);

/* Serialize ODM JSON. Returned string is malloc'd: free with ocrpro_free. */
OCRPRO_API char* ocrpro_document_to_json(const OcrproDocument* doc, int indent);

/* Free any string returned by this library. */
OCRPRO_API void ocrpro_free(void* ptr);

/* Editing operations. Return 1 on success, 0 on failure. */
OCRPRO_API int ocrpro_document_apply_edit(OcrproDocument* doc, int page_index,
                                          const char* node_id, const char* new_text_utf8);
OCRPRO_API int ocrpro_document_confirm(OcrproDocument* doc, int page_index, const char* node_id);
OCRPRO_API int ocrpro_document_undo(OcrproDocument* doc);
/* Redo the most recently undone action (1 = applied, 0 = nothing to redo). */
OCRPRO_API int ocrpro_document_redo(OcrproDocument* doc);
/* Confirm every node flagged for review; returns the number of nodes confirmed. */
OCRPRO_API int ocrpro_document_confirm_all_review(OcrproDocument* doc);

/* Counters; return -1 on invalid arguments. */
OCRPRO_API int ocrpro_document_page_count(const OcrproDocument* doc);
OCRPRO_API int ocrpro_document_review_count(const OcrproDocument* doc);
OCRPRO_API int ocrpro_document_highlight_count(const OcrproDocument* doc);

/*
 * Export DOCX. preserve_layout: 0 = reflow, 1 = original layout frames.
 * include_review_highlights: 0 = drop confidence yellow marks (default).
 * Returns 1 on success.
 */
OCRPRO_API int ocrpro_export_docx(const OcrproDocument* doc, const char* output_path,
                                  int preserve_layout, int include_review_highlights);

/*
 * Export PDF.
 * fidelity: 0 = text PDF, 1 = original page images + invisible text layer.
 * For fidelity == 1, page_image_paths must contain page_count paths (UTF-8).
 * Returns 1 on success.
 */
OCRPRO_API int ocrpro_export_pdf(const OcrproDocument* doc, const char* output_path, int fidelity,
                                 const char* const* page_image_paths, int page_image_count);

/*
 * Native ONNX OCR engine (PP-OCRv4 det + rec). The ONNX Runtime shared library is
 * resolved dynamically (OCRPRO_ONNXRUNTIME_LIB or library search path).
 * Returns NULL on failure and sets last error.
 */
/*
 * Creates the neural OCR engine with an explicit execution provider request.
 * `provider_name` is one of cpu|cuda|tensorrt|openvino|dml|xnnpack|nnapi.
 * When the provider is unavailable and `allow_cpu_fallback` is non-zero the engine
 * runs on CPU; the provider actually used is recorded in the ODM `engine_info`.
 */
OCRPRO_API OcrproEngine* ocrpro_engine_create_onnx_ex(const char* det_model_path,
                                                      const char* rec_model_path,
                                                      int intra_op_threads,
                                                      const char* provider_name,
                                                      int allow_cpu_fallback);

OCRPRO_API OcrproEngine* ocrpro_engine_create_onnx(const char* det_model_path,
                                                   const char* rec_model_path,
                                                   int intra_op_threads);
OCRPRO_API void ocrpro_engine_destroy(OcrproEngine* engine);

/* Process one or more images (UTF-8 paths) into a new structured ODM document. */
OCRPRO_API OcrproDocument* ocrpro_engine_process_images(OcrproEngine* engine,
                                                        const char* const* image_paths,
                                                        int image_count, const char* title_utf8);

/*
 * Extract a PDF's native text layer (no rendering, no OCR). Returns a malloc'd UTF-8
 * string with pages separated by '\f' (free with ocrpro_free), or NULL when the PDF
 * has no usable text layer (scanned PDFs) or cannot be parsed.
 */
OCRPRO_API char* ocrpro_pdf_extract_text(const char* pdf_path);

/*
 * Formula recognizer (RapidLaTeXOCR ONNX: image_resizer/encoder/decoder + tokenizer).
 * `model_dir` contains image_resizer.onnx, encoder.onnx, decoder.onnx, tokenizer.json.
 * `provider_name` is one of cpu|cuda|tensorrt|openvino|dml|winml (NULL = cpu).
 * Returns NULL on failure and sets last error.
 */
OCRPRO_API OcrproFormulaRecognizer* ocrpro_formula_recognizer_create(
    const char* model_dir, const char* provider_name, int allow_cpu_fallback);
OCRPRO_API void ocrpro_formula_recognizer_destroy(OcrproFormulaRecognizer* recognizer);

/*
 * Recognize a cropped formula image (interleaved 8-bit pixels, channels 1/3/4).
 * Returns a malloc'd LaTeX UTF-8 string (free with ocrpro_free) or NULL on failure
 * (blank crop, model failure, empty output). `out_confidence` may be NULL; when a
 * formula is returned it receives the mean top-1 probability (0..1).
 */
OCRPRO_API char* ocrpro_formula_recognize_rgb(const OcrproFormulaRecognizer* recognizer,
                                              const unsigned char* pixels, int width, int height,
                                              int channels, double* out_confidence);

/*
 * Fill ODM Formula blocks that have no formula_latex yet and are not unrecognized,
 * cropping each block from the page's original_image (relative to image_root when
 * given; otherwise the stored path). Blocks without a usable image are left untouched;
 * failed recognitions set `unrecognized` (never invent a formula).
 * Returns 1 on success (counters written when non-NULL), 0 on invalid arguments.
 */
OCRPRO_API int ocrpro_document_apply_formulas(OcrproDocument* doc,
                                              const OcrproFormulaRecognizer* recognizer,
                                              const char* image_root, int* out_candidates,
                                              int* out_recognized, int* out_failed,
                                              int* out_no_image);

#ifdef __cplusplus
}
#endif

#endif /* OCRPRO_C_API_H */
