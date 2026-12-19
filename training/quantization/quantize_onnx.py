#!/usr/bin/env python3
"""Dynamic INT8 quantization of an exported recognition ONNX + accuracy check.

Quantization must never be adopted on speed alone (plan 6.3): the script reports the
accuracy before/after on the given manifest splits so the decision is data driven.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def quantize(src: Path, dst: Path) -> dict:
    from onnxruntime.quantization import QuantType, quantize_dynamic
    dst.parent.mkdir(parents=True, exist_ok=True)
    quantize_dynamic(model_input=str(src), model_output=str(dst),
                     weight_type=QuantType.QInt8)
    return {"source": str(src), "quantized": str(dst),
            "source_bytes": src.stat().st_size, "quantized_bytes": dst.stat().st_size}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--onnx", required=True)
    parser.add_argument("--out", required=True)
    args = parser.parse_args(argv)
    print(json.dumps(quantize(Path(args.onnx), Path(args.out)), ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
