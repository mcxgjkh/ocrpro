"""Online handwriting trajectory parser (stage 4 plan §3.1 E/F, §8.4).

Implements the DCOH-120K JSON sample layout (official README): each JSON file
contains {writer, label, points}; each point is a 7-value list
[x, y, stroke_index, timestamp, tilt_x, tilt_y, pressure].

NOTE: online trajectory data (DCOH-120K, CASIA-OLHWDB / CASIA-onDo) is NOT
offline page image data and must never be mixed into the offline OCR training
set. This parser exists for trajectory studies and schema tests only; the
datasets are blocked on manual application/registration (see docs/datasets/DATASET_AUDIT.md).
"""

from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path


class OnlineStrokeError(ValueError):
    pass


@dataclass
class StrokePoint:
    x: float
    y: float
    stroke_index: int
    timestamp: float
    tilt_x: float
    tilt_y: float
    pressure: float


@dataclass
class OnlineSample:
    writer: str
    label: str
    points: list[StrokePoint]

    def strokes(self) -> list[list[StrokePoint]]:
        groups: list[list[StrokePoint]] = []
        current: list[StrokePoint] = []
        last_index = None
        for point in self.points:
            if last_index is not None and point.stroke_index != last_index:
                if current:
                    groups.append(current)
                current = []
            current.append(point)
            last_index = point.stroke_index
        if current:
            groups.append(current)
        return groups


def parse_sample(data: dict, source: str = "<dict>") -> OnlineSample:
    if not isinstance(data, dict):
        raise OnlineStrokeError(f"{source}: sample must be a JSON object")
    writer = str(data.get("writer", "")).strip()
    label = str(data.get("label", ""))
    raw_points = data.get("points")
    if not writer:
        raise OnlineStrokeError(f"{source}: missing writer")
    if not label:
        raise OnlineStrokeError(f"{source}: missing label")
    if not isinstance(raw_points, list) or not raw_points:
        raise OnlineStrokeError(f"{source}: points must be a non-empty list")
    points: list[StrokePoint] = []
    for index, row in enumerate(raw_points):
        if not isinstance(row, (list, tuple)) or len(row) != 7:
            raise OnlineStrokeError(f"{source}: point {index} must have 7 values")
        try:
            x, y, stroke, timestamp, tilt_x, tilt_y, pressure = (float(v) for v in row)
        except (TypeError, ValueError) as exc:
            raise OnlineStrokeError(f"{source}: point {index} has non-numeric value: {exc}") from exc
        if int(stroke) < 0:
            raise OnlineStrokeError(f"{source}: point {index} negative stroke index")
        points.append(StrokePoint(x, y, int(stroke), timestamp, tilt_x, tilt_y, pressure))
    return OnlineSample(writer=writer, label=label, points=points)


def load_json(path: str | Path) -> OnlineSample:
    p = Path(path)
    try:
        data = json.loads(p.read_text(encoding="utf-8"))
    except Exception as exc:
        raise OnlineStrokeError(f"{p.name}: invalid JSON: {exc}") from exc
    return parse_sample(data, p.name)
