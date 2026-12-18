# OCR Pro

多平台智能手写笔记识别软件（Android + Windows），面向中文手写、英文手写、中英混合、公式与图片/PDF 文档识别。

> **项目状态**：早期开发中（`0.1.x`）。共享 C++20 核心引擎与 ODM 文档模型已可构建并通过单元测试；平台端与模型推理后端正在按迭代推进。详细状态见 [PROJECT_STATUS.md](PROJECT_STATUS.md) 与 [KNOWN_ISSUES.md](KNOWN_ISSUES.md)。

## 目标

- 离线 OCR：中文 / 英文 / 中英混合手写、公式、印刷体、图片与 PDF。
- 版面还原：标题、段落、列表、缩进、公式、表格与阅读顺序。
- 可编辑文档：统一 ODM（OCR Document Model），原图坐标双向映射。
- 置信度提示：低置信度内容黄色标记，极低置信度进入待复核列表；导出时自动清除提示高亮、保留真实荧光笔标记。
- 导出：可编辑 DOCX、文字版 PDF、原稿保真 PDF（可搜索文字层）。
- 双平台：Android（Kotlin + Jetpack Compose）与 Windows（C# + WinUI 3），共享 C++20 核心与 ODM。

## 仓库结构

```
OCRPro/
├── engine/        共享 C++20 核心（ODM、图像、检测、识别接口、版面、公式、置信度）
├── ml/            推理运行时适配、模型注册表与模型管理
├── exporter/      DOCX / PDF 导出
├── apps/
│   ├── android/   Android 客户端（Kotlin + Compose）
│   └── windows/   Windows 客户端（C# + WinUI 3）
├── training/      评估、标注与实验脚本
├── tools/         样本生成、评估与导出校验工具（Python）
├── testdata/      样本库（original / references / provisional_labels / reports）
├── benchmarks/    性能基准
├── scripts/       构建、测试与回归脚本
├── docs/          架构与设计文档
└── .github/       CI 工作流
```

## 快速开始（核心引擎）

依赖：CMake ≥ 3.20、C++20 编译器、zlib。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## 文档

- [架构说明](ARCHITECTURE.md)
- [项目状态](PROJECT_STATUS.md)
- [任务清单](TODO.md)
- [已知问题](KNOWN_ISSUES.md)
- [测试报告](TEST_REPORT.md)
- [AI 迭代日志](AI_ITERATION_LOG.md)
- [模型注册表](MODEL_REGISTRY.md)

## 许可证

本项目采用 [GNU Affero General Public License v3.0](LICENSE)（AGPL-3.0-only）许可。第三方组件许可见 [third_party/README.md](third_party/README.md)。
