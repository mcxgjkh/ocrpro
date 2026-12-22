# 第三方许可证清单（LICENSES）

本项目源码以 **AGPL-3.0-only** 发布（见根目录 `LICENSE`）。以下为随项目分发的第三方组件、模型与字体及其许可证。
模型与字体**二进制不入库**，通过 `tools/fetch_models.py` / `tools/fetch_fonts.py` 按 SHA-256 校验下载。

## 1. 模型（`ml/models/model_registry.json`）

| ID | 类别 | 许可证 | 已核查 | 状态 | 文件大小 | 来源 |
| --- | --- | --- | --- | --- | --- | --- |
| `rapidocr-ppocrv4-onnx` | General | Apache-2.0 | 是 | candidate | 15.4 MiB | https://pypi.org/project/rapidocr-onnxruntime/1.4.4/ |
| `handwriting-zh-specialized` | ChineseHandwriting | TBD | 否 | candidate | 0.0 MiB |  |
| `layout-doc-v1` | Layout | TBD | 否 | candidate | 0.0 MiB |  |
| `ppocrv5-mobile-onnx` | General | Apache-2.0 | 是 | candidate | 20.5 MiB | https://pypi.org/project/rapidocr/3.10.1/ |
| `ppocrv5-server-onnx` | General | Apache-2.0 | 是 | candidate | 164.7 MiB | https://pypi.org/project/rapidocr/3.10.1/ |
| `ppocrv6-tiny-onnx` | General | Apache-2.0 | 是 | candidate | 6.0 MiB | https://pypi.org/project/rapidocr/3.10.1/ |
| `ppocrv6-small-onnx` | General | Apache-2.0 | 是 | candidate | 29.7 MiB | https://pypi.org/project/rapidocr/3.10.1/ |
| `ppocrv6-medium-onnx` | General | Apache-2.0 | 是 | candidate | 132.3 MiB | https://pypi.org/project/rapidocr/3.10.1/ |
| `rapid-latex-ocr-onnx` | Formula | MIT | 是 | candidate | 170.7 MiB | https://github.com/RapidAI/RapidLaTeXOCR/releases/tag/v0.0.0 |
| `ocrpro-ctc-crnn-synthetic` | ChineseHandwriting | AGPL-3.0-only | 是 | experimental | 9.4 MiB | training/export/export_onnx.py |
| `pp-doclayoutv3-onnx` | Layout | Apache-2.0 | 是 | candidate | 124.5 MiB | https://www.modelscope.cn/models/PaddlePaddle/PP-DocLayoutV3_onnx |

> `license_checked=false` 的条目仅为候选，未下载、未核查，**不得部署**。

## 2. 字体（`tools/fetch_fonts.py`）

| 字体 | 用途 | 许可证 | SHA-256 校验 |
| --- | --- | --- | --- |
| WenQuanYi Micro Hei（文泉驿微米黑） | PDF TrueType 子集嵌入 | Apache-2.0 | 是 |
| Noto Serif CJK | 合成数据印刷域 | SIL OFL-1.1 | 系统字体 |
| Long Cang / Ma Shan Zheng / Zhi Mang Xing | 合成数据手写风格（训练/留出） | SIL OFL-1.1 | 是 |
| Caveat / Patrick Hand / Kalam | 合成数据英文手写风格（训练/留出） | SIL OFL-1.1 | 是 |
| `testdata/fonts/wqy_microhei_subset.ttf` | 单元测试用极小子集 | Apache-2.0（源自文泉驿微米黑） | 随仓库 |

## 3. 代码依赖

| 组件 | 用途 | 许可证 |
| --- | --- | --- |
| nlohmann/json 3.11.3（vendored） | JSON | MIT |
| stb_image / stb_image_write（vendored） | 图像编解码 | MIT / Public Domain |
| ONNX Runtime C API 头文件 1.18.1（vendored） | 推理接口 | MIT |
| ONNX Runtime 动态库 | 推理（运行时加载，不随源码分发） | MIT |
| zlib | ZIP/Flate | zlib |
| onnxruntime-android 1.22.0 | Android 推理 | MIT |
| AndroidX Room / WorkManager / Compose | Android 应用 | Apache-2.0 |
| .NET 6 / WinUI 3 / Windows App SDK | Windows 应用 | MIT |
| Python：torch、onnx、onnxruntime、Pillow、pypdf、python-docx、reportlab、fonttools、rapid-latex-ocr | 训练与工具链 | 各自开源许可证（BSD/MIT/Apache-2.0/HPND） |

## 4. 归属说明

- PP-OCR 系列模型权重 © PaddlePaddle / Baidu，Apache-2.0；RapidOCR 打包与模型清单同样为 Apache-2.0。
- RapidLaTeXOCR 仓库为 MIT（PyPI 元数据标注 Apache-2.0，已在注册表 `license_notes` 中注明不一致）。
- PP-DocLayoutV3 ONNX © PaddlePaddle，Apache-2.0。
- 本项目自研模型 `ocrpro-ctc-crnn-synthetic` 为项目自有权重，按 AGPL-3.0-only 发布；训练数据由上述 OFL 字体渲染生成，字体本身不随模型分发。

## 5. 隐私

用户笔记与参考文本只保存在本地（gitignored `testdata/real/`），不上传、不进入日志、不用于云端训练。详见 `docs/PRIVACY.md`。

## 第六阶段新增第三方组件

| 组件 | 版本 | 许可证 | 用途 | 许可全文 |
| --- | --- | --- | --- | --- |
| Source Serif 4 Semibold（Adobe） | 4.005 | SIL OFL 1.1 | OCR Pro 品牌字标（Android res/font） | `third_party/fonts/SourceSerif4-OFL.txt` |

## 第七阶段新增（测试与发布工程）

| 组件 | 版本 | 许可证 | 用途 | 说明 |
| --- | --- | --- | --- | --- |
| JUnit 4 | 4.13.2 | EPL-1.0 | Android JVM 单元测试 | 仅测试期依赖，不随 APK 分发 |
| Robolectric | 4.14.1 | MIT | JVM 渲染/集成测试（`ModelsScreenRenderTest`） | 仅测试期依赖，CI 运行 |
| AndroidX Compose UI Test (`ui-test-junit4` / `ui-test-manifest`) | Compose BOM 2024.09.03 | Apache-2.0 | Compose 集成测试 | 仅测试期依赖 |
| 自研手写模型权重（stage4-hwdb2all-svtrlite 0.2.1 / stage5-iam-en-svtrlite 0.1.0） | — | 底层数据许可：CASIA-HWDB 学术协议 / IAM 非商业研究；**不随仓库/APK 分发** | Android 模型页下载或本机导入（GitHub Release `personal-models-stage7`） | 仅限作者个人研究使用，不得再分发或商用；详见 `docs/models/MODEL_LICENSE_AUDIT.md` §5 |

