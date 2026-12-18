#!/usr/bin/env python3
"""Compare two evaluation summaries; exit 1 when CER/WER regress beyond tolerance."""

from __future__ import annotations

import argparse
import json
import sys


def compare(baseline: dict, candidate: dict, cer_tolerance: float = 0.002) -> tuple[bool, list[str]]:
    problems: list[str] = []
    base_scenarios = baseline.get("scenarios", {})
    cand_scenarios = candidate.get("scenarios", {})
    for scenario, base in base_scenarios.items():
        cand = cand_scenarios.get(scenario)
        if cand is None:
            problems.append(f"scenario missing in candidate: {scenario}")
            continue
        for metric in ("cer", "wer"):
            if base.get(metric) is not None and cand.get(metric) is not None:
                if cand[metric] > base[metric] + cer_tolerance:
                    problems.append(
                        f"{scenario}.{metric} regressed: {base[metric]:.4f} -> {cand[metric]:.4f}"
                    )
        if base.get("detection_recall") is not None and cand.get("detection_recall") is not None:
            if cand["detection_recall"] + 0.01 < base["detection_recall"]:
                problems.append(
                    f"{scenario}.detection_recall regressed: "
                    f"{base['detection_recall']:.4f} -> {cand['detection_recall']:.4f}"
                )
    return len(problems) == 0, problems


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline")
    parser.add_argument("candidate")
    parser.add_argument("--tolerance", type=float, default=0.002)
    args = parser.parse_args(argv)
    with open(args.baseline, encoding="utf-8") as fh:
        base = json.load(fh)
    with open(args.candidate, encoding="utf-8") as fh:
        cand = json.load(fh)
    ok, problems = compare(base, cand, args.tolerance)
    print(json.dumps({"ok": ok, "regressions": problems}, ensure_ascii=False, indent=2))
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
