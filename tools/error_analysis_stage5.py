#!/usr/bin/env python3
"""Character-level error analysis for recognition predictions (stage 5 §5).

Input: predictions JSONL rows {sample_index, reference, prediction, edits, ref_len,
language} from `evaluate_recognition --predictions-out`, optionally joined with
manifest JSONL rows (writer_id/dataset_id by row order).

Distinct from the stage-4 tools/error_analysis.py (ODM page-level grouping):
this one works on line-level recognition predictions and produces confusion
statistics, per-class/per-writer/per-length metrics and a hardest-samples list.
"""

from __future__ import annotations

import argparse
import json
from collections import Counter, defaultdict
from pathlib import Path


def char_class(ch: str) -> str:
    if "\u4e00" <= ch <= "\u9fff" or "\u3400" <= ch <= "\u4dbf":
        return "cjk"
    if ch.isascii() and ch.isalpha():
        return "latin"
    if ch.isascii() and ch.isdigit():
        return "digit"
    if ch.isspace():
        return "space"
    if ch in ".,:;!?\"'()[]{}<>/\\|@#$%^&*-_=+~`":
        return "ascii_punct"
    return "other_symbol"


def align(ref: str, pred: str) -> list[tuple]:
    """Char-level alignment ops: ('=', r, p), ('S', r, p), ('D', r), ('I', p).

    Pure-Python full DP matrix (no numpy: the CI tool env has no numpy).
    Line texts are short, so O(n*m) memory/time is fine.
    """
    n, m = len(ref), len(pred)
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n + 1):
        dp[i][0] = i
    for j in range(m + 1):
        dp[0][j] = j
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            cost = 0 if ref[i - 1] == pred[j - 1] else 1
            dp[i][j] = min(dp[i - 1][j - 1] + cost, dp[i - 1][j] + 1, dp[i][j - 1] + 1)
    ops: list[tuple] = []
    i, j = n, m
    while i > 0 or j > 0:
        if i > 0 and j > 0 and ref[i - 1] == pred[j - 1]:
            ops.append(("=", ref[i - 1], pred[j - 1])); i -= 1; j -= 1
        elif i > 0 and j > 0 and dp[i][j] == dp[i - 1][j - 1] + 1:
            ops.append(("S", ref[i - 1], pred[j - 1])); i -= 1; j -= 1
        elif i > 0 and dp[i][j] == dp[i - 1][j] + 1:
            ops.append(("D", ref[i - 1], "")); i -= 1
        else:
            ops.append(("I", "", pred[j - 1])); j -= 1
    ops.reverse()
    return ops


def analyze(rows: list[dict], meta_by_index: dict | None = None) -> dict:
    subs: Counter = Counter(); dels: Counter = Counter(); inss: Counter = Counter()
    ref_char_total: Counter = Counter(); err_char_total: Counter = Counter()
    confusion: Counter = Counter()
    class_ref: Counter = Counter(); class_err: Counter = Counter()
    per_writer: dict = defaultdict(lambda: {"samples": 0, "ref_chars": 0, "edits": 0})
    per_dataset: dict = defaultdict(lambda: {"samples": 0, "ref_chars": 0, "edits": 0})
    hardest: list[dict] = []
    oov_hits = 0
    for row in rows:
        ref = str(row.get("reference", "")).replace(" ", "")
        pred = str(row.get("prediction", "")).replace(" ", "")
        edits = int(row.get("edits", abs(len(ref) - len(pred))))
        meta = (meta_by_index or {}).get(row.get("sample_index"), {})
        writer = str(meta.get("writer_id", "unknown"))
        dataset = str(meta.get("dataset_id", "unknown"))
        pw = per_writer[writer]; pw["samples"] += 1; pw["ref_chars"] += len(ref); pw["edits"] += edits
        pd = per_dataset[dataset]; pd["samples"] += 1; pd["ref_chars"] += len(ref); pd["edits"] += edits
        for ch in ref:
            ref_char_total[ch] += 1
            class_ref[char_class(ch)] += 1
        if edits:
            for op in align(ref, pred):
                if op[0] == "S":
                    subs[op[1]] += 1; subs[op[2]] += 1
                    confusion[(op[1], op[2])] += 1
                    err_char_total[op[1]] += 1; err_char_total[op[2]] += 1
                    class_err[char_class(op[1])] += 1
                elif op[0] == "D":
                    dels[op[1]] += 1; err_char_total[op[1]] += 1
                    class_err[char_class(op[1])] += 1
                elif op[0] == "I":
                    inss[op[2]] += 1; err_char_total[op[2]] += 1
            length = len(ref)
            hardest.append({
                "sample_index": row.get("sample_index"), "edits": edits, "ref_len": length,
                "cer": round(edits / length, 4) if length else None,
                "writer_id": writer, "reference": ref[:80], "prediction": pred[:80],
                "language": row.get("language"),
            })
        if str(row.get("oov_chars") or ""):
            oov_hits += 1
    total_ref = sum(ref_char_total.values())
    char_err = {
        ch: {"count": ref_char_total[ch], "errors": err_char_total[ch],
             "error_rate": (round(err_char_total[ch] / ref_char_total[ch], 4)
                            if ref_char_total[ch] else None)}
        for ch in err_char_total
    }
    worst_chars = sorted(char_err.items(), key=lambda kv: (-kv[1]["errors"], -(kv[1]["error_rate"] or 0)))[:30]
    rare = {ch: info for ch, info in char_err.items() if info["count"] <= 20}
    classes = {name: {"ref_chars": class_ref[name], "errors": class_err.get(name, 0),
                      "error_rate": round(class_err.get(name, 0) / class_ref[name], 4) if class_ref[name] else None}
               for name in ("cjk", "latin", "digit", "ascii_punct", "other_symbol", "space")
               if class_ref.get(name)}
    hardest.sort(key=lambda h: -h["edits"])
    return {
        "totals": {"samples": len(rows), "ref_chars": total_ref,
                   "edits": sum(pw["edits"] for pw in per_writer.values()),
                   "substitutions": sum(subs.values()), "deletions": sum(dels.values()),
                   "insertions": sum(inss.values()), "oov_sample_hits": oov_hits},
        "top_confusions": [{"ref": a, "pred": b, "count": c}
                           for (a, b), c in confusion.most_common(30)],
        "worst_chars_by_errors": [{"char": ch, **info} for ch, info in worst_chars],
        "rare_char_errors": {"count_distinct": len(rare),
                             "examples": [{"char": ch, **info} for ch, info in
                                          sorted(rare.items(), key=lambda kv: kv[1]["error_rate"] or 0, reverse=True)[:20]]},
        "by_char_class": classes,
        "per_writer_top_errors": sorted(
            [{"writer_id": w, **info, "cer": round(info["edits"] / info["ref_chars"], 4) if info["ref_chars"] else None}
             for w, info in per_writer.items()],
            key=lambda x: -(x["edits"] or 0))[:30],
        "per_dataset": {k: {**v, "cer": round(v["edits"] / v["ref_chars"], 4) if v["ref_chars"] else None}
                        for k, v in per_dataset.items()},
        "hardest_samples": hardest[:50],
        "length_bucket_cer": _bucket_cers(rows),
    }


def _bucket_cers(rows: list[dict]) -> dict:
    buckets: dict = {"1-10": {"samples": 0, "ref_chars": 0, "edits": 0},
                     "11-25": {"samples": 0, "ref_chars": 0, "edits": 0},
                     "26-50": {"samples": 0, "ref_chars": 0, "edits": 0},
                     "51+": {"samples": 0, "ref_chars": 0, "edits": 0}}
    for row in rows:
        ref = str(row.get("reference", "")).replace(" ", "")
        length = len(ref)
        edits = int(row.get("edits", 0))
        key = "1-10" if length <= 10 else "11-25" if length <= 25 else "26-50" if length <= 50 else "51+"
        buckets[key]["samples"] += 1
        buckets[key]["ref_chars"] += length
        buckets[key]["edits"] += edits
    for v in buckets.values():
        v["cer"] = round(v["edits"] / v["ref_chars"], 4) if v["ref_chars"] else None
    return buckets


def render_markdown(data: dict, title: str) -> str:
    t = data["totals"]
    lines = [
        f"# 识别错误分析（{title}）", "",
        f"- 样本 {t['samples']}，参考字符 {t['ref_chars']}；替换 {t['substitutions']} / 漏识别 {t['deletions']} / 多识别 {t['insertions']}。",
        f"- 未登录字符命中样本：{t['oov_sample_hits']}。", "",
        "## 字符类别错误率", "", "| 类别 | 参考字符数 | 错误数 | 错误率 |", "| --- | ---: | ---: | ---: |",
    ]
    for name, info in data["by_char_class"].items():
        lines.append(f"| {name} | {info['ref_chars']} | {info['errors']} | {info['error_rate']} |")
    lines += ["", "## 高频混淆对（Top 30）", "", "| 参考字符 | 被识别为 | 次数 |", "| --- | --- | ---: |"]
    for c in data["top_confusions"]:
        lines.append(f"| {c['ref']} | {c['pred']} | {c['count']} |")
    lines += ["", "## 错误最多的字符（Top 30）", "", "| 字符 | 出现次数 | 错误次数 | 错误率 |", "| --- | ---: | ---: | ---: |"]
    for item in data["worst_chars_by_errors"]:
        lines.append(f"| {item['char']} | {item['count']} | {item['errors']} | {item['error_rate']} |")
    lines += ["", "## 按行长度分桶", "", "| 行长 | 样本 | 参考字符 | 编辑次数 | CER |", "| --- | ---: | ---: | ---: | ---: |"]
    for k, v in data.get("length_bucket_cer", {}).items():
        lines.append(f"| {k} | {v['samples']} | {v['ref_chars']} | {v['edits']} | {v['cer']} |")
    lines += ["", "## 错误最多的书写者（Top 30）", "", "| 书写者 | 样本 | 参考字符 | 编辑次数 | CER |", "| --- | ---: | ---: | ---: | ---: |"]
    for w in data["per_writer_top_errors"]:
        lines.append(f"| {w['writer_id']} | {w['samples']} | {w['ref_chars']} | {w['edits']} | {w['cer']} |")
    lines += ["", "## 按数据集", "", "| 数据集 | 样本 | 参考字符 | 编辑次数 | CER |", "| --- | ---: | ---: | ---: | ---: |"]
    for k, v in data["per_dataset"].items():
        lines.append(f"| {k} | {v['samples']} | {v['ref_chars']} | {v['edits']} | {v['cer']} |")
    lines += ["", "## 最难样本（Top 50）", ""]
    for h in data["hardest_samples"][:20]:
        lines.append(f"- sample {h['sample_index']} (writer {h['writer_id']}, edits {h['edits']}/{h['ref_len']}): "
                     f"ref={h['reference'][:40]!r} pred={h['prediction'][:40]!r}")
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Stage-5 line-level error analysis")
    parser.add_argument("--predictions", nargs="+", required=True)
    parser.add_argument("--manifests", nargs="*", default=[])
    parser.add_argument("--out-json", default="benchmarks/results/error_analysis_stage5.json")
    parser.add_argument("--out-md", default="docs/evaluation/ERROR_ANALYSIS_REPORT.md")
    args = parser.parse_args(argv)
    rows: list[dict] = []
    for path in args.predictions:
        for line in Path(path).read_text(encoding="utf-8").splitlines():
            if line.strip():
                row = json.loads(line)
                row["_source"] = Path(path).stem
                rows.append(row)
    meta_by_index: dict = {}
    for path in args.manifests:
        for i, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines()):
            if line.strip():
                meta_by_index[i] = json.loads(line)
    data = analyze(rows, meta_by_index or None)
    title = ", ".join(Path(p).name for p in args.predictions)
    out_json = Path(args.out_json)
    out_json.parent.mkdir(parents=True, exist_ok=True)
    out_json.write_text(json.dumps(data, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    Path(args.out_md).write_text(render_markdown(data, title), encoding="utf-8")
    print(json.dumps(data["totals"], ensure_ascii=False))
    print(f"wrote {args.out_json} and {args.out_md}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
