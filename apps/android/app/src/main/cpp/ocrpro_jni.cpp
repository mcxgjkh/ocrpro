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

}  // extern "C"
