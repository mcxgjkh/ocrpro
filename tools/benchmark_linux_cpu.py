#!/usr/bin/env python3
"""Linux CPU performance benchmark for the native OCR pipeline (stage 4 §8.5).

Runs the real CLI on a fixed page set across an ORT-intra-threads × page-threads
matrix, repeats each configuration and reports median/range elapsed time and peak
RSS. Environment (no GPU on this sandbox) is recorded; results are machine-readable
JSON plus a markdown table.
"""

from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
from datetime import datetime, timezone
from pathlib import Path


def one_run(cli: str, det: str, rec: str, images: list[str], out_json: str,
            threads: int, page_threads: int, model_id: str, env_lib: str) -> dict:
    import os
    env = dict(os.environ)
    if env_lib:
        env["LD_LIBRARY_PATH"] = env_lib
        env.setdefault("OCRPRO_ONNXRUNTIME_LIB", env_lib)
    cmd = ["/usr/bin/time", "-f", "OCRPRO_METRICS elapsed=%e maxrss_kb=%M",
           cli, "recognize", out_json, "--det", det, "--rec", rec,
           "--model-id", model_id, "--threads", str(threads),
           "--page-threads", str(page_threads)] + images
    proc = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=1200)
    m = re.search(r"OCRPRO_METRICS elapsed=([\d.]+) maxrss_kb=(\d+)", proc.stderr)
    nodes = 0
    try:
        doc = json.loads(Path(out_json).read_text(encoding="utf-8"))
        nodes = sum(len(p.get("ocr_results", [])) for p in doc.get("pages", []))
    except Exception:
        pass
    if not m:
        return {"ok": False, "exit_code": proc.returncode,
                "stderr_tail": proc.stderr[-300:], "nodes": nodes}
    return {"ok": proc.returncode == 0, "exit_code": proc.returncode,
            "elapsed_s": float(m.group(1)), "maxrss_mb": round(int(m.group(2)) / 1024, 1),
            "nodes": nodes}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Linux CPU pipeline benchmark")
    parser.add_argument("--cli", default="build/ocrpro_cli")
    parser.add_argument("--det", required=True)
    parser.add_argument("--rec", required=True)
    parser.add_argument("--model-id", default="ppocrv6-small")
    parser.add_argument("--images", nargs="+", required=True)
    parser.add_argument("--threads", nargs="+", type=int, default=[1, 2, 4])
    parser.add_argument("--page-threads", nargs="+", type=int, default=[1])
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--out", default="benchmarks/results/linux_cpu_benchmark.json")
    parser.add_argument("--report", default="benchmarks/results/linux_cpu_benchmark.md")
    parser.add_argument("--ort-lib", default="")
    args = parser.parse_args(argv)

    import tempfile
    results = []
    with tempfile.TemporaryDirectory() as tmp:
        out_json = str(Path(tmp) / "bench_out.json")
        for page_threads in args.page_threads:
            for threads in args.threads:
                runs = []
                for repeat in range(args.repeats):
                    r = one_run(args.cli, args.det, args.rec, args.images, out_json,
                                threads, page_threads, args.model_id, args.ort_lib)
                    r["repeat"] = repeat + 1
                    runs.append(r)
                    print(f"page_threads={page_threads} threads={threads} rep={repeat + 1}: "
                          f"{r.get('elapsed_s', 'FAIL')}s {r.get('maxrss_mb', '')}MB "
                          f"nodes={r.get('nodes')}", flush=True)
                ok_runs = [r for r in runs if r.get("ok")]
                summary = {
                    "page_threads": page_threads, "ort_threads": threads,
                    "repeats": args.repeats,
                    "median_elapsed_s": round(statistics.median([r["elapsed_s"] for r in ok_runs]), 3) if ok_runs else None,
                    "elapsed_range_s": [min(r["elapsed_s"] for r in ok_runs),
                                        max(r["elapsed_s"] for r in ok_runs)] if ok_runs else None,
                    "median_maxrss_mb": round(statistics.median([r["maxrss_mb"] for r in ok_runs]), 1) if ok_runs else None,
                    "nodes": ok_runs[0]["nodes"] if ok_runs else None,
                    "all_ok": len(ok_runs) == args.repeats,
                    "runs": runs,
                }
                results.append(summary)

    import platform
    report = {
        "generated_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "environment": {"os": platform.platform(), "python": platform.python_version(),
                        "cpu": platform.processor() or platform.machine(),
                        "gpu": "none (Linux sandbox, CPU only)"},
        "cli": args.cli, "model_id": args.model_id,
        "det": args.det, "rec": args.rec,
        "image_count": len(args.images),
        "repeats_per_config": args.repeats,
        "results": results,
    }
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

    lines = [
        "# Linux CPU 性能基准（native pipeline）",
        "",
        f"- 生成时间：{report['generated_at']}；页面数 {len(args.images)}；每配置重复 {args.repeats} 次。",
        "- 环境：Linux 沙箱 CPU（无 GPU）；ORT CPUExecutionProvider。",
        "",
        "| page-threads | ORT threads | 中位耗时 (s) | 范围 (s) | 中位峰值 RSS (MB) | 节点数 |",
        "| ---: | ---: | ---: | --- | ---: | ---: |",
    ]
    for r in results:
        rng = f"{r['elapsed_range_s'][0]}–{r['elapsed_range_s'][1]}" if r["elapsed_range_s"] else "-"
        lines.append(f"| {r['page_threads']} | {r['ort_threads']} | {r['median_elapsed_s']} | {rng} | "
                     f"{r['median_maxrss_mb']} | {r['nodes']} |")
    Path(args.report).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {args.out} and {args.report}")
    return 0 if all(r["all_ok"] for r in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
