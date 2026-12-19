# Third-party components

All third-party code vendored in this repository is compatible with the project's
AGPL-3.0-only license. Each component keeps its own license text.

| Component | Version | License | Location | Usage |
| --- | --- | --- | --- | --- |
| nlohmann/json | 3.11.3 | MIT | `third_party/nlohmann/json.hpp` | JSON serialization for ODM and reports |
| stb_image | master (2025) | MIT / Public Domain | `third_party/stb/stb_image.h` | Image decoding (PNG/JPG/WEBP/BMP) |
| stb_image_write | master (2025) | MIT / Public Domain | `third_party/stb/stb_image_write.h` | Debug/processed image output |
| zlib | system package | zlib License | linked via CMake `ZLIB::ZLIB` | DEFLATE for DOCX/PDF streams |
| onnxruntime C API header | 1.18.1 | MIT | `third_party/onnxruntime/onnxruntime_c_api.h` | Header-only declarations; runtime is dynamically loaded, not vendored |

Fonts used at runtime (for example Noto Sans CJK, SIL Open Font License 1.1) are
**not** bundled in this repository; platform builds load the system or user supplied
font path. Tests use fonts installed on the build machine and do not redistribute them.
