#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

#include "core/sha256.hpp"
#include "interfaces/recognition.hpp"
#include "model_manager/model_registry.hpp"
#include "model_manager/model_store.hpp"
#include "recognition/replay_backend.hpp"
#include "runtime/runtime_probe.hpp"
#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::ml;
using namespace ocrpro::recognition;

namespace {

namespace fs = std::filesystem;

std::string write_temp_file(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
  out.close();
  return path.string();
}

ModelDescriptor make_descriptor(const std::string& id, const std::string& version,
                                const std::string& file_name, const std::string& content) {
  ModelDescriptor d;
  d.id = id;
  d.name = "Test model " + id;
  d.version = version;
  d.category = "ChineseHandwriting";
  d.files.push_back({file_name, content.size(), sha256_hex(content)});
  d.languages = {"zh"};
  d.scenarios = {"handwriting"};
  d.runtime = "onnxruntime";
  d.platforms = {"windows", "android"};
  d.hardware = {"cpu"};
  d.source_url = "https://example.invalid/model";
  d.license = "Apache-2.0";
  d.license_checked = true;
  d.status = "candidate";
  return d;
}

}  // namespace

OCRPRO_TEST(sha256_matches_known_vectors) {
  CHECK_EQ(sha256_hex(std::string("")),
           std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  CHECK_EQ(sha256_hex(std::string("abc")),
           std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

  // 100000 bytes pattern, hash precomputed with Python hashlib.
  std::string data;
  data.reserve(100000);
  for (int i = 0; i < 100000; ++i) data.push_back(static_cast<char>(i % 251));
  CHECK_EQ(sha256_hex(data),
           std::string("cd2df694e424bc7968cc37f47751019e5ca0cd1bdf2e479ea537c3a1c32ee1aa"));

  const fs::path path = ::ocrpro::test::temp_path("ocrpro_test_sha_file.bin");
  write_temp_file(path, data);
  CHECK_EQ(sha256_file_hex(path.string()),
           std::string("cd2df694e424bc7968cc37f47751019e5ca0cd1bdf2e479ea537c3a1c32ee1aa"));
  fs::remove(path);
}

OCRPRO_TEST(model_registry_validates_and_serializes) {
  ModelDescriptor good = make_descriptor("ppocr-v5-ch", "1.0.0", "model.onnx", "bytes");
  good.files[0].url = "https://example.invalid/model.onnx";
  ModelDescriptor bad = make_descriptor("unlicensed-model", "0.1.0", "model.onnx", "bytes");
  bad.license_checked = false;

  CHECK(validate_descriptor(good).empty());
  CHECK(!validate_descriptor(bad).empty());
  CHECK(validate_descriptor(bad).find("license") != std::string::npos);

  ModelRegistry reg;
  reg.add(good);
  reg.add(bad);
  CHECK(reg.is_deployable("ppocr-v5-ch"));
  CHECK(!reg.is_deployable("unlicensed-model"));
  CHECK(!reg.is_deployable("missing"));
  CHECK_EQ(reg.by_category("ChineseHandwriting").size(), static_cast<size_t>(2));

  const std::string dumped = reg.to_json(2);
  ModelRegistry loaded = ModelRegistry::from_json(dumped);
  const auto* m = loaded.find("ppocr-v5-ch");
  REQUIRE(m != nullptr);
  CHECK_EQ(m->files.size(), static_cast<size_t>(1));
  CHECK_EQ(m->files[0].sha256, sha256_hex("bytes"));
  CHECK_EQ(m->files[0].url, std::string("https://example.invalid/model.onnx"));
  CHECK(m->license_checked);
  CHECK_EQ(m->total_size_bytes(), static_cast<uint64_t>(5));

  bool threw = false;
  try {
    ModelRegistry::from_json("{not json");
  } catch (const std::runtime_error&) {
    threw = true;
  }
  CHECK(threw);
}

OCRPRO_TEST(model_store_install_activate_rollback) {
  const fs::path root = ::ocrpro::test::temp_path("ocrpro_test_store");
  const fs::path src = ::ocrpro::test::temp_path("ocrpro_test_store_src");
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::remove_all(src, ec);

  const std::string content1 = "fake model bytes v1";
  const std::string content2 = "fake model bytes version two!";
  const auto d1 = make_descriptor("ppocr-v5-ch", "1.0.0", "model.onnx", content1);
  const auto d2 = make_descriptor("ppocr-v5-ch", "2.0.0", "model.onnx", content2);
  const std::string src1 = write_temp_file(src / "v1.onnx", content1);
  const std::string src2 = write_temp_file(src / "v2.onnx", content2);

  ModelStore store(root.string());
  CHECK(store.has_enough_space(1024));
  CHECK(!store.has_enough_space(std::numeric_limits<uint64_t>::max() / 2));

  const auto r1 = store.install_file(d1, "1.0.0", src1);
  CHECK_MSG(r1.ok, r1.error);
  CHECK(store.is_installed("ppocr-v5-ch", "1.0.0"));
  CHECK(store.verify_installed(d1, "1.0.0"));
  CHECK(store.activate("ppocr-v5-ch", "1.0.0"));
  CHECK_EQ(store.current_version("ppocr-v5-ch"), std::string("1.0.0"));

  const auto r2 = store.install_file(d2, "2.0.0", src2);
  CHECK_MSG(r2.ok, r2.error);
  CHECK(store.activate("ppocr-v5-ch", "2.0.0"));
  CHECK_EQ(store.current_version("ppocr-v5-ch"), std::string("2.0.0"));
  CHECK_EQ(store.installed_versions("ppocr-v5-ch").size(), static_cast<size_t>(2));

  // Rollback returns to the previous active version and pops history.
  CHECK(store.rollback("ppocr-v5-ch"));
  CHECK_EQ(store.current_version("ppocr-v5-ch"), std::string("1.0.0"));
  CHECK(!store.rollback("ppocr-v5-ch"));  // no more history

  // Active version cannot be removed; non-active can.
  std::string err;
  CHECK(!store.remove_version("ppocr-v5-ch", "1.0.0", &err));
  CHECK(!err.empty());
  CHECK(store.remove_version("ppocr-v5-ch", "2.0.0"));
  CHECK(!store.is_installed("ppocr-v5-ch", "2.0.0"));

  // Corrupted file detection.
  const std::string installed = store.version_dir("ppocr-v5-ch", "1.0.0") + "/model.onnx";
  write_temp_file(installed, "tampered contents");
  CHECK(!store.verify_installed(d1, "1.0.0"));

  // Mismatched hash refuses install and leaves no installed version.
  ModelDescriptor bad = make_descriptor("bad-model", "1.0.0", "bad.onnx", "expected");
  const std::string src_bad = write_temp_file(src / "bad.onnx", "something else");
  const auto rb = store.install_file(bad, "1.0.0", src_bad);
  CHECK(!rb.ok);
  CHECK(rb.error.find("sha256") != std::string::npos);
  CHECK(!store.is_installed("bad-model", "1.0.0"));

  // Multi-file install from directory.
  ModelDescriptor multi = make_descriptor("multi", "1.0.0", "a.onnx", "AAA");
  multi.files.push_back({"b.onnx", 4, sha256_hex("BBBB")});
  write_temp_file(src / "multi" / "a.onnx", "AAA");
  write_temp_file(src / "multi" / "b.onnx", "BBBB");
  const auto rm = store.install_from_dir(multi, "1.0.0", (src / "multi").string());
  CHECK_MSG(rm.ok, rm.error);
  CHECK(store.verify_installed(multi, "1.0.0"));

  CHECK_EQ(ModelStore::cache_key("m", "2.0.0"), std::string("m@2.0.0"));

  fs::remove_all(root, ec);
  fs::remove_all(src, ec);
}

OCRPRO_TEST(replay_backend_and_registry) {
  ReplayBackend replay = ReplayBackend::from_json(R"({
    "model_id": "fixture-1",
    "pages": {"0": [
      {"text": "一、牛顿运动定律", "confidence": 0.97, "kind": "zh"},
      {"text": "F = ma", "confidence": 0.42, "kind": "formula"}
    ]}
  })");
  RecognitionRequest req;
  req.page_index = 0;
  req.region_index = 1;
  const auto resp = replay.recognize(req);
  CHECK(resp.ok());
  REQUIRE(resp.candidates.size() == 1);
  CHECK_EQ(resp.candidates[0].text, std::string("F = ma"));
  CHECK_EQ(resp.candidates[0].kind, TextKind::Formula);
  CHECK_NEAR(resp.candidates[0].confidence, 0.42, 1e-9);
  CHECK_EQ(resp.backend, std::string("replay"));

  req.region_index = 5;
  CHECK(!replay.recognize(req).ok());

  BackendRegistry registry;
  registry.register_backend("replay", [] { return std::make_unique<ReplayBackend>(ReplayBackend::from_json("{}")); });
  CHECK(registry.contains("replay"));
  CHECK(!registry.contains("onnx"));
  CHECK(registry.create("replay") != nullptr);
  CHECK(registry.create("missing") == nullptr);
  CHECK_EQ(registry.names().size(), static_cast<size_t>(1));
}

OCRPRO_TEST(runtime_probe_reports_missing_library) {
  const auto result = probe_runtime_library({"libocrpro_missing_runtime_xyz"});
  CHECK(!result.available);
  CHECK(!result.error.empty());
}
