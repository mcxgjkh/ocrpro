# 测试字体

`wqy_microhei_subset.ttf` 是由文泉驿微米黑（WenQuanYi Micro Hei，Apache License 2.0）抽取的极小测试子集，仅包含 ASCII 与测试用常用汉字（约几十 KB），用于 C++ / Python 单元测试验证 PDF TrueType 子集嵌入。生产导出请通过 `tools/fetch_fonts.py` 获取完整字体并用 `pdf_font_path` / `--font` 指定。
