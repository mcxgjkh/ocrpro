#!/usr/bin/env bash
# Sample regression for OCR Pro (plan 12.1 / P7).
#
# Runs the C++ tests, then (when the local real sample and models are present) the
# native OCR pipeline on the 8-page sample, compares CER/WER with the stored baseline
# and appends the result to docs/status/SOFTWARE_REGRESSION_LOG.md. Nothing is uploaded; the
# sample stays under the gitignored testdata/real directory.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

ORT_LIB="${OCRPRO_ONNXRUNTIME_LIB:-/tmp/ort/lib/libonnxruntime.so}"
MODELS_ROOT="OCRProData/Models/General"
DET="$MODELS_ROOT/ppocrv6-small-onnx/3.10.0/PP-OCRv6_det_small.onnx"
REC="$MODELS_ROOT/ppocrv6-small-onnx/3.10.0/PP-OCRv6_rec_small.onnx"
SAMPLE_DIR="testdata/real/user_mixed_01"
REF_DIR="$SAMPLE_DIR/references_provided/pages"
BASELINE="benchmarks/results/regression_baseline.json"
OUT_DIR="$SAMPLE_DIR/reports"
TOLERANCE="${REGRESSION_TOLERANCE:-0.01}"

echo "== C++ unit tests"
./build/ocrpro_core_tests | tail -2

if [[ ! -d "$SAMPLE_DIR/pages" || ! -f "$DET" || ! -f "$REC" ]]; then
  echo "== sample regression skipped (real sample or models missing locally)"
  exit 0
fi
if [[ ! -d "$REF_DIR" ]]; then
  echo "== sample regression skipped (no reference directory)"
  exit 0
fi

mkdir -p "$OUT_DIR"
export OCRPRO_ONNXRUNTIME_LIB="$ORT_LIB"
OUT="$OUT_DIR/regression_latest.json"
echo "== native OCR on 8 real pages"
./build/ocrpro_cli recognize "$OUT" --det "$DET" --rec "$REC" --title regression \
  "$SAMPLE_DIR"/pages/page-*.png | tail -2

echo "== metrics"
python3 tools/evaluate_real.py --reference-dir "$REF_DIR" --model current="$OUT" \
  --out "$OUT_DIR/regression_metrics.json" > /dev/null
python3 tools/error_analysis.py --odm "$OUT" --reference-dir "$REF_DIR" \
  --out "$OUT_DIR/regression_errors.json" > /dev/null

python3 - "$BASELINE" "$OUT_DIR/regression_metrics.json" "$TOLERANCE" <<'PY'
import json, sys, datetime, pathlib
baseline_path, metrics_path, tolerance = sys.argv[1], sys.argv[2], float(sys.argv[3])
metrics = json.loads(pathlib.Path(metrics_path).read_text(encoding="utf-8"))["models"]["current"]
cer, wer = metrics["cer"], metrics["latin_wer"]
status = metrics["reference_status"]
print(f"current CER={cer} WER={wer} reference={status} verified={metrics['verified_reference']}")
log = pathlib.Path("docs/status/SOFTWARE_REGRESSION_LOG.md")
line = (f"| {datetime.date.today().isoformat()} | v6 small | {cer} | {wer} | {status} | "
        f"{'baseline' if not pathlib.Path(baseline_path).exists() else 'compared'} |")
if not log.exists():
    log.write_text("# 软件回归日志（SOFTWARE_REGRESSION_LOG）\n\n"
                   "每次样本回归记录模型、CER/WER、参考状态与结论。真实样本与参考仅本地保存。\n\n"
                   "| 日期 | 模型 | CER | 拉丁 WER | 参考状态 | 结论 |\n| --- | --- | --- | --- | --- | --- |\n",
                   encoding="utf-8")
if not pathlib.Path(baseline_path).exists():
    pathlib.Path(baseline_path).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(baseline_path).write_text(json.dumps({"cer": cer, "latin_wer": wer,
                                                       "reference_status": status}, indent=1),
                                           encoding="utf-8")
    with log.open("a", encoding="utf-8") as fh:
        fh.write(line + "\n")
    print("baseline written")
    sys.exit(0)
baseline = json.loads(pathlib.Path(baseline_path).read_text(encoding="utf-8"))
delta = cer - baseline["cer"]
verdict = "ok" if delta <= tolerance else "REGRESSION"
with log.open("a", encoding="utf-8") as fh:
    fh.write(line.replace("compared", f"{verdict} (ΔCER {delta:+.4f})") + "\n")
print(f"baseline CER={baseline['cer']} delta={delta:+.4f} verdict={verdict}")
sys.exit(0 if verdict == "ok" else 1)
PY
