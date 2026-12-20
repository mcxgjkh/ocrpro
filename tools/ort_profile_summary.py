#!/usr/bin/env python3
"""Summarize an ONNX Runtime profiling JSON (produced by OCRPRO `--ort-profile`).

Aggregates events by category/provider and reports the slowest operators by total
duration, so CPU/GPU bottlenecks (kernel time, copies, preprocessing overhead) can
be inspected without opening the raw trace. Input is the JSON array ORT writes;
OR T wraps it in {"traceEvents": [...]} in some builds, both are accepted.
"""

from __future__ import annotations

import argparse
import json
from collections import defaultdict
from pathlib import Path


def load_events(path: Path) -> list[dict]:
    data = json.loads(path.read_text(encoding="utf-8"))
    events = data.get("traceEvents", data) if isinstance(data, dict) else data
    return [e for e in events if isinstance(e, dict)]


def summarize(events: list[dict], top: int = 15) -> dict:
    by_cat: dict[str, float] = defaultdict(float)
    by_cat_count: dict[str, int] = defaultdict(int)
    by_provider: dict[str, float] = defaultdict(float)
    by_name: dict[str, float] = defaultdict(float)
    by_name_count: dict[str, int] = defaultdict(int)
    for event in events:
        cat = str(event.get("cat", "unknown"))
        dur = float(event.get("dur", 0.0) or 0.0)
        by_cat[cat] += dur
        by_cat_count[cat] += 1
        args = event.get("args") or {}
        if cat == "Node":
            name = str(args.get("op_name") or event.get("name", ""))
            provider = str(args.get("provider", "unknown"))
            by_provider[provider] += dur
            by_name[name] += dur
            by_name_count[name] += 1
    top_ops = sorted(by_name.items(), key=lambda kv: kv[1], reverse=True)[:top]
    return {
        "event_count": len(events),
        "total_duration_us_by_cat": {k: round(v, 1) for k, v in
                                      sorted(by_cat.items(), key=lambda kv: kv[1], reverse=True)},
        "event_count_by_cat": dict(by_cat_count),
        "node_duration_us_by_provider": {k: round(v, 1) for k, v in
                                         sorted(by_provider.items(), key=lambda kv: kv[1], reverse=True)},
        "top_ops_by_total_duration": [
            {"op_name": name, "total_us": round(dur, 1), "count": by_name_count[name]}
            for name, dur in top_ops
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Summarize ORT profiling JSON")
    parser.add_argument("--profile", required=True)
    parser.add_argument("--top", type=int, default=15)
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    report = summarize(load_events(Path(args.profile)), args.top)
    text = json.dumps(report, ensure_ascii=False, indent=1)
    if args.out:
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
