#!/usr/bin/env python3
"""Character inventory audit and versioned vocabulary (stage 4 plan §4.1).

Builds a versioned character set for classroom-note recognition from:
  * the current synthetic baseline (218 chars, preserved for compatibility),
  * predefined classroom symbol groups (ASCII letters/digits/punctuation,
    CJK punctuation, Greek letters, math/arrow/subscript/superscript symbols,
    fullwidth forms),
  * characters actually observed in a corpus (e.g. converted dataset manifests).

Unknown characters are never silently dropped or replaced by spaces:
`encode_text_with_unknowns` returns the unknown characters explicitly so callers
can count `unknown_char_rate` per evaluation report.
"""

from __future__ import annotations

import argparse
import json
import string
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from training.datasets.baseline_charset import CHARS as BASELINE_CHARS  # noqa: E402

GREEK = "αβγδεζηθικλμνξοπρστυφχψωΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩ"
MATH_SYMBOLS = "=+-×÷±≠≈≤≥<>∞√∑∏∫∂∆∇∈∉⊂⊃∪∩→←↔⇒⇔°′″⋅·…%‰∠⊥∥∝≈≡"
ARROWS = "→←↑↓↔↗↘↙↖⇒⇐⇔"
SUB_SUPERSCRIPT = "₀₁₂₃₄₅₆₇₈₉⁰¹²³⁴⁵⁶⁷⁸⁹⁺⁻⁼⁽⁾ⁿⁱ"
CJK_PUNCTUATION = "，。、；：？！“”‘’（）【】《》〈〉「」『』…—–·～"
FULLWIDTH = "０１２３４５６７８９ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚ％＃＆＠"

CATEGORY_ORDER = [
    "cjk_unified", "latin_letters", "digits", "cjk_punctuation", "ascii_punctuation",
    "math_symbols", "greek_letters", "sub_superscripts", "arrows", "fullwidth",
    "other_symbols",
]


def category_of(ch: str) -> str:
    cp = ord(ch)
    if ch in string.ascii_letters:
        return "latin_letters"
    if ch in string.digits:
        return "digits"
    if ch in string.punctuation:
        return "ascii_punctuation"
    if ch in GREEK or 0x0370 <= cp <= 0x03FF:
        return "greek_letters"
    if ch in SUB_SUPERSCRIPT or 0x2070 <= cp <= 0x209F or cp in (0x00B2, 0x00B3, 0x00B9):
        return "sub_superscripts"
    if ch in ARROWS or 0x2190 <= cp <= 0x21FF:
        return "arrows"
    if ch in MATH_SYMBOLS or 0x2200 <= cp <= 0x22FF:
        return "math_symbols"
    if ch in CJK_PUNCTUATION or 0x3000 <= cp <= 0x303F or cp in (0x2018, 0x2019, 0x201C, 0x201D, 0x2014, 0x2013) \
            or 0xFF01 <= cp <= 0xFF0F or 0xFF1A <= cp <= 0xFF20 or 0xFF3B <= cp <= 0xFF40 \
            or 0xFF5B <= cp <= 0xFF65:
        return "cjk_punctuation"
    if ch in FULLWIDTH or 0xFF01 <= cp <= 0xFF5E:
        return "fullwidth"
    if 0x4E00 <= cp <= 0x9FFF:
        return "cjk_unified"
    if 0x3400 <= cp <= 0x4DBF or 0x20000 <= cp <= 0x2EBEF:
        return "cjk_unified"
    return "other_symbols"


def build_character_set(corpus_texts: list[str], version: str = "1.0") -> dict:
    observed: dict[str, int] = {}
    for text in corpus_texts:
        for ch in text or "":
            if ch.isspace():
                continue
            observed[ch] = observed.get(ch, 0) + 1
    baseline = list(BASELINE_CHARS)
    base_set = set(baseline)
    extra: list[str] = []
    predefined = "".join([string.ascii_letters, string.digits, string.punctuation, GREEK,
                          MATH_SYMBOLS, ARROWS, SUB_SUPERSCRIPT, CJK_PUNCTUATION, FULLWIDTH])
    for ch in list(predefined) + sorted(observed):
        if ch.isspace() or ch in base_set or ch in extra:
            continue
        extra.append(ch)
    extra_sorted = sorted(set(extra), key=lambda c: (CATEGORY_ORDER.index(category_of(c))
                                                     if category_of(c) in CATEGORY_ORDER else 99, ord(c)))
    characters = baseline + extra_sorted
    categories: dict[str, list[str]] = {name: [] for name in CATEGORY_ORDER}
    for ch in characters:
        categories.setdefault(category_of(ch), []).append(ch)
    baseline_missing = sorted(ch for ch in observed if ch not in base_set and ch not in extra_sorted)
    return {
        "name": "classroom_notes",
        "version": version,
        "created_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "baseline": {"name": "synthetic_handwriting_v1", "char_count": len(baseline)},
        "char_count": len(characters),
        "characters": "".join(characters),
        "categories": categories,
        "category_counts": {k: len(v) for k, v in categories.items()},
        "observed_corpus": {"distinct_non_space_chars": len(observed),
                            "total_chars": sum(observed.values())},
        "observed_not_in_baseline": sorted(ch for ch in observed if ch not in base_set),
        "baseline_missing_from_observed": sorted(ch for ch in baseline if ch not in observed),
        "unknown_policy": {
            "drop_unknown": False,
            "replace_with_space": False,
            "report_unknown_char_rate": True,
            "description": "Unknown characters are kept in text, reported via encode_text_with_unknowns "
                           "and counted in evaluation as unknown_char_rate; they are never silently "
                           "dropped or turned into spaces.",
        },
    }


def encode_text_with_unknowns(text: str, characters: str) -> tuple[list[int], list[str]]:
    """CTC indices: 0=blank, 1..len(chars) chars, len(chars)+1 = space."""
    mapping = {ch: i + 1 for i, ch in enumerate(characters)}
    space_index = len(characters) + 1
    indices: list[int] = []
    unknown: list[str] = []
    for ch in text:
        if ch == " ":
            indices.append(space_index)
        elif ch in mapping:
            indices.append(mapping[ch])
        else:
            unknown.append(ch)
    return indices, unknown


def build_report(data: dict) -> str:
    lines = [
        "# 字符表审计与词表版本（CHARACTER_INVENTORY）",
        "",
        f"生成时间：{data['created_at']}；词表 `{data['name']}` 版本 `{data['version']}`。",
        "",
        "## 1. 词表规模",
        "",
        f"- 基线（合成数据集 `synthetic_handwriting_v1`）：{data['baseline']['char_count']} 个字符（保留在词表最前）。",
        f"- 新词表 `{data['name']}@{data['version']}`：**{data['char_count']}** 个字符（不含 blank 与空格：CTC 类别数 = {data['char_count']} + 2）。",
        f"- 语料观察：{data['observed_corpus']['distinct_non_space_chars']} 个不同非空白字符，共 {data['observed_corpus']['total_chars']} 字符（语料：合成数据集 manifest 文本 + 已转换的 CASIA-HWDB 清单文本）。",
        "",
        "## 2. 分类统计",
        "",
        "| 类别 | 数量 | 示例 |",
        "| --- | ---: | --- |",
    ]
    examples = {"cjk_unified": "中文汉字（GB2312/常用/生僻）", "latin_letters": "a-zA-Z",
                "digits": "0-9", "cjk_punctuation": "，。、；：？！“”（）【】《》",
                "ascii_punctuation": "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~",
                "math_symbols": "=+-×÷±≠≈√∑∫∂∈→≤≥", "greek_letters": "αβγ…Ω",
                "sub_superscripts": "₀₁²₃⁺⁻ⁿ", "arrows": "→←↑↓↔⇒⇔",
                "fullwidth": "０-９Ａ-Ｚ％＃", "other_symbols": "其他"}
    for name in CATEGORY_ORDER:
        lines.append(f"| {name} | {len(data['categories'].get(name, []))} | {examples.get(name, '')} |")
    lines += [
        "",
        "## 3. 语料覆盖（本轮）",
        "",
        "- 基线 218 字符在语料中未出现：" + (", ".join(data["baseline_missing_from_observed"][:80]) or "无")
        + (f" …（共 {len(data['baseline_missing_from_observed'])} 个）" if len(data["baseline_missing_from_observed"]) > 80 else ""),
        "- 语料出现但不在基线的字符：" + (", ".join(data["observed_not_in_baseline"][:80]) or "无")
        + (f" …（共 {len(data['observed_not_in_baseline'])} 个，完整列表见词表 JSON）" if len(data["observed_not_in_baseline"]) > 80 else ""),
        "",
        "## 4. 未知字符策略（§4.1）",
        "",
        "- 编码函数 `encode_text_with_unknowns(text, characters)` 返回 `(indices, unknown_chars)`。",
        "- **不静默丢弃**未知字符、**不替换为空格**；未知字符留在原始文本中并显式返回，评估报告记录 `unknown_char_rate = 未知字符数 / 参考字符总数`。",
        "- 训练时若样本含未知字符，必须计入统计并显式处理（跳过/截断需记录原因，默认报错/跳过并计数），不得无记录丢弃。",
        "",
        "## 5. 词表文件",
        "",
        f"- 版本化 JSON 文件由 `python3 tools/char_inventory.py build` 生成；本轮文件需结合 CASIA 转换语料后重建。",
        "- 后续词表变更必须升版本号（`version`），训练配置记录词表版本与 SHA-256。",
        "",
    ]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build versioned character set and inventory report")
    parser.add_argument("--version", default="1.0")
    parser.add_argument("--synthetic-manifest", default=str(ROOT / "training" / "datasets" / "manifests" / "synthetic_handwriting_v1.manifest.json"))
    parser.add_argument("--converted-manifests", nargs="*", default=[],
                        help="converted JSONL manifests (lines/chars) whose text fields join the corpus")
    parser.add_argument("--out", default=str(ROOT / "training" / "datasets" / "char_sets" / "classroom_notes_v1.json"))
    parser.add_argument("--report", default=str(ROOT / "docs" / "datasets" / "CHARACTER_INVENTORY.md"))
    args = parser.parse_args(argv)

    texts: list[str] = []
    manifest_path = Path(args.synthetic_manifest)
    if manifest_path.is_file():
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        texts.extend(str(s.get("text", "")) for s in manifest.get("samples", []))
    for conv in args.converted_manifests:
        path = Path(conv)
        if not path.is_file():
            continue
        for line in path.read_text(encoding="utf-8").splitlines():
            if line.strip():
                texts.append(str(json.loads(line).get("text", "")))
    data = build_character_set(texts, args.version)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(data, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    Path(args.report).write_text(build_report(data), encoding="utf-8")
    print(json.dumps({"char_count": data["char_count"],
                      "categories": data["category_counts"],
                      "observed_distinct": data["observed_corpus"]["distinct_non_space_chars"]},
                     ensure_ascii=False))
    print(f"wrote {out} and {args.report}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
