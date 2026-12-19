#include <jni.h>

#include <string>
#include <vector>

#include "capi/ocrpro_c_api.h"

namespace {

std::string to_string(JNIEnv* env, jstring value) {
  if (!value) return {};
  const char* chars = env->GetStringUTFChars(value, nullptr);
  if (!chars) return {};
  std::string out(chars);
  env->ReleaseStringUTFChars(value, chars);
  return out;
}

jstring to_jstring(JNIEnv* env, const std::string& value) {
  return env->NewStringUTF(value.c_str());
}

}  // namespace

extern "C" {

JNIEXPORT jstring JNICALL Java_com_ocrpro_app_native_NativeBridge_nativeVersion(JNIEnv* env, jobject) {
  return to_jstring(env, ocrpro_version());
}

JNIEXPORT jlong JNICALL Java_com_ocrpro_app_native_NativeBridge_documentFromJson(JNIEnv* env, jobject,
                                                                                  jstring json) {
  const std::string text = to_string(env, json);
  OcrproDocument* doc = ocrpro_document_from_json(text.c_str());
  return reinterpret_cast<jlong>(doc);
}

JNIEXPORT jstring JNICALL Java_com_ocrpro_app_native_NativeBridge_documentToJson(JNIEnv* env, jobject,
                                                                                  jlong handle,
                                                                                  jint indent) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  char* json = ocrpro_document_to_json(doc, indent);
  if (!json) return nullptr;
  jstring result = env->NewStringUTF(json);
  ocrpro_free(json);
  return result;
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_applyEdit(
    JNIEnv* env, jobject, jlong handle, jint page_index, jstring node_id, jstring new_text) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  const std::string id = to_string(env, node_id);
  const std::string text = to_string(env, new_text);
  return ocrpro_document_apply_edit(doc, page_index, id.c_str(), text.c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_confirmNode(
    JNIEnv* env, jobject, jlong handle, jint page_index, jstring node_id) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  const std::string id = to_string(env, node_id);
  return ocrpro_document_confirm(doc, page_index, id.c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_undo(JNIEnv* env, jobject,
                                                                         jlong handle) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  return ocrpro_document_undo(doc) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_redo(JNIEnv*, jobject,
                                                                        jlong handle) {
  return ocrpro_document_redo(reinterpret_cast<OcrproDocument*>(handle)) != 0;
}

JNIEXPORT jint JNICALL Java_com_ocrpro_app_native_NativeBridge_confirmAllReview(JNIEnv*, jobject,
                                                                                jlong handle) {
  return ocrpro_document_confirm_all_review(reinterpret_cast<OcrproDocument*>(handle));
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_exportDocx(
    JNIEnv* env, jobject, jlong handle, jstring output_path, jboolean preserve_layout,
    jboolean include_review) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  const std::string path = to_string(env, output_path);
  const int ok = ocrpro_export_docx(doc, path.c_str(), preserve_layout ? 1 : 0,
                                    include_review ? 1 : 0);
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ocrpro_app_native_NativeBridge_exportPdf(
    JNIEnv* env, jobject, jlong handle, jstring output_path, jboolean fidelity,
    jobjectArray page_image_paths) {
  auto* doc = reinterpret_cast<OcrproDocument*>(handle);
  const std::string path = to_string(env, output_path);
  std::vector<std::string> storage;
  std::vector<const char*> pointers;
  const jsize count = page_image_paths ? env->GetArrayLength(page_image_paths) : 0;
  storage.reserve(static_cast<size_t>(count));
  for (jsize i = 0; i < count; ++i) {
    auto element = static_cast<jstring>(env->GetObjectArrayElement(page_image_paths, i));
    storage.push_back(to_string(env, element));
    if (element) env->DeleteLocalRef(element);
  }
  for (const auto& s : storage) pointers.push_back(s.c_str());
  const int ok = ocrpro_export_pdf(doc, path.c_str(), fidelity ? 1 : 0, pointers.data(), count);
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ocrpro_app_native_NativeBridge_destroy(JNIEnv*, jobject,
                                                                        jlong handle) {
  ocrpro_document_destroy(reinterpret_cast<OcrproDocument*>(handle));
}

JNIEXPORT jstring JNICALL Java_com_ocrpro_app_native_NativeBridge_lastError(JNIEnv* env, jobject) {
  return to_jstring(env, ocrpro_last_error());
}

JNIEXPORT jlong JNICALL Java_com_ocrpro_app_native_NativeBridge_engineCreateOnnx(
    JNIEnv* env, jobject, jstring det_path, jstring rec_path, jint threads) {
  const std::string det = to_string(env, det_path);
  const std::string rec = to_string(env, rec_path);
  OcrproEngine* engine = ocrpro_engine_create_onnx(det.c_str(), rec.c_str(), threads);
  return reinterpret_cast<jlong>(engine);
}

JNIEXPORT jlong JNICALL Java_com_ocrpro_app_native_NativeBridge_engineCreateOnnxEx(
    JNIEnv* env, jobject, jstring det_path, jstring rec_path, jint threads, jstring provider,
    jboolean allow_cpu_fallback) {
  const std::string det = to_string(env, det_path);
  const std::string rec = to_string(env, rec_path);
  const std::string prov = to_string(env, provider);
  OcrproEngine* engine = ocrpro_engine_create_onnx_ex(det.c_str(), rec.c_str(), threads,
                                                     prov.c_str(), allow_cpu_fallback ? 1 : 0);
  return reinterpret_cast<jlong>(engine);
}

JNIEXPORT void JNICALL Java_com_ocrpro_app_native_NativeBridge_engineDestroy(
    JNIEnv*, jobject, jlong engine) {
  ocrpro_engine_destroy(reinterpret_cast<OcrproEngine*>(engine));
}

JNIEXPORT jlong JNICALL Java_com_ocrpro_app_native_NativeBridge_engineProcessImages(
    JNIEnv* env, jobject, jlong engine_handle, jobjectArray image_paths, jstring title) {
  auto* engine = reinterpret_cast<OcrproEngine*>(engine_handle);
  const jsize count = image_paths ? env->GetArrayLength(image_paths) : 0;
  std::vector<std::string> storage;
  std::vector<const char*> pointers;
  storage.reserve(static_cast<size_t>(count));
  for (jsize i = 0; i < count; ++i) {
    auto element = static_cast<jstring>(env->GetObjectArrayElement(image_paths, i));
    storage.push_back(to_string(env, element));
    if (element) env->DeleteLocalRef(element);
  }
  for (const auto& item : storage) pointers.push_back(item.c_str());
  const std::string title_text = to_string(env, title);
  OcrproDocument* doc = ocrpro_engine_process_images(
      engine, pointers.data(), count, title_text.c_str());
  return reinterpret_cast<jlong>(doc);
}

JNIEXPORT jstring JNICALL Java_com_ocrpro_app_native_NativeBridge_pdfExtractText(
    JNIEnv* env, jobject, jstring pdf_path) {
  const std::string path = to_string(env, pdf_path);
  char* text = ocrpro_pdf_extract_text(path.c_str());
  if (!text) return nullptr;
  std::string result(text);
  ocrpro_free(text);
  return to_jstring(env, result);
}

JNIEXPORT jlong JNICALL Java_com_ocrpro_app_native_NativeBridge_formulaCreate(
    JNIEnv* env, jobject, jstring model_dir, jstring provider, jboolean allow_cpu_fallback) {
  const std::string dir = to_string(env, model_dir);
  const std::string prov = to_string(env, provider);
  OcrproFormulaRecognizer* recognizer = ocrpro_formula_recognizer_create(
      dir.c_str(), prov.c_str(), allow_cpu_fallback ? 1 : 0);
  return reinterpret_cast<jlong>(recognizer);
}

JNIEXPORT void JNICALL Java_com_ocrpro_app_native_NativeBridge_formulaDestroy(
    JNIEnv*, jobject, jlong handle) {
  ocrpro_formula_recognizer_destroy(reinterpret_cast<OcrproFormulaRecognizer*>(handle));
}

JNIEXPORT jstring JNICALL Java_com_ocrpro_app_native_NativeBridge_formulaRecognizeRgb(
    JNIEnv* env, jobject, jlong handle, jbyteArray pixels, jint width, jint height,
    jint channels) {
  auto* recognizer = reinterpret_cast<OcrproFormulaRecognizer*>(handle);
  if (!recognizer || !pixels) return nullptr;
  const jsize length = env->GetArrayLength(pixels);
  std::vector<unsigned char> buffer(static_cast<size_t>(length));
  if (length > 0) {
    env->GetByteArrayRegion(pixels, 0, length, reinterpret_cast<jbyte*>(buffer.data()));
  }
  double confidence = 0.0;
  char* latex = ocrpro_formula_recognize_rgb(recognizer, buffer.data(), width, height, channels,
                                             &confidence);
  if (!latex) return nullptr;
  std::string result(latex);
  ocrpro_free(latex);
  return to_jstring(env, result);
}

JNIEXPORT jintArray JNICALL Java_com_ocrpro_app_native_NativeBridge_documentApplyFormulas(
    JNIEnv* env, jobject, jlong doc_handle, jlong formula_handle, jstring image_root) {
  auto* doc = reinterpret_cast<OcrproDocument*>(doc_handle);
  auto* recognizer = reinterpret_cast<OcrproFormulaRecognizer*>(formula_handle);
  const std::string root = to_string(env, image_root);
  int candidates = 0, recognized = 0, failed = 0, no_image = 0;
  if (!ocrpro_document_apply_formulas(doc, recognizer, root.c_str(), &candidates, &recognized,
                                      &failed, &no_image)) {
    return nullptr;
  }
  jint values[4] = {static_cast<jint>(candidates), static_cast<jint>(recognized),
                    static_cast<jint>(failed), static_cast<jint>(no_image)};
  jintArray result = env->NewIntArray(4);
  if (!result) return nullptr;
  env->SetIntArrayRegion(result, 0, 4, values);
  return result;
}

}  // extern "C"
