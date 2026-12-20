import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from tools import convert_casia  # noqa: E402


def build_dgrl_real(lines, width=120, height=60, illustration=b"off-line ground truth",
                    fmt=b"DGR"):
    header_size = 36 + len(illustration)
    out = bytearray()
    out += struct.pack("<i", header_size)
    out += fmt.ljust(8, b"\x00")
    out += illustration
    out += b"GB".ljust(20, b"\x00")
    out += struct.pack("<hh", 2, 8)
    out += struct.pack("<iii", height, width, len(lines))
    for labels_raw, top, left, lh, lw, bitmap in lines:
        out += struct.pack("<i", len(labels_raw) // 2) + labels_raw
        out += struct.pack("<iiii", top, left, lh, lw) + bitmap
    return bytes(out)


def build_gnt(records):
    out = bytearray()
    for tag, w, h, bitmap in records:
        body = tag + struct.pack("<HH", w, h) + bitmap
        out += struct.pack("<I", len(body) + 4) + body
    return bytes(out)


class ConvertCasiaTest(unittest.TestCase):
    def test_dgrl_conversion_writes_samples_and_counts_excluded(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            raw = tmp_path / "raw" / "test"
            raw.mkdir(parents=True)
            clean = ("好用".encode("gb18030"), 5, 10, 10, 40, bytes([30] * 400))
            garbage = (b"\xff\xff" + "好".encode("gb18030"), 0, 0, 4, 10, bytes([1] * 40))
            ascii_line = ("2\x00".encode("latin1"), 20, 5, 16, 20, bytes([2] * 320))
            (raw / "101-P01.dgrl").write_bytes(build_dgrl_real([clean, garbage, ascii_line]))
            out = tmp_path / "converted"
            report = convert_casia.convert_dgrl_split(raw, out, "casia-hwdb2.0", "2.0",
                                                      "CASIA-HWDB-ACADEMIC", "test")
            self.assertEqual(report["pages"], 1)
            self.assertEqual(report["lines_total"], 3)
            self.assertEqual(report["lines_converted"], 2)
            self.assertEqual(report["excluded_garbage_lines"], 1)
            self.assertEqual(report["characters_converted"], 3)
            rows = [json.loads(l) for l in (out / "manifest.jsonl").read_text(encoding="utf-8").splitlines()]
            self.assertEqual(len(rows), 2)
            self.assertEqual(rows[0]["text"], "好用")
            self.assertEqual(rows[0]["writer_id"], "101")
            self.assertEqual(rows[0]["split"], "test")
            self.assertEqual(rows[0]["sample_type"], "text_line")
            self.assertEqual(rows[0]["language"], "zh")
            self.assertTrue((out / rows[0]["image_path"]).is_file())
            self.assertEqual(rows[1]["text"], "2")
            self.assertEqual(rows[1]["language"], "symbols")
            self.assertTrue((out / "pages.jsonl").is_file())

    def test_gnt_conversion_caps_and_counts_garbage(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            raw = tmp_path / "raw" / "test"
            raw.mkdir(parents=True)
            data = build_gnt([
                ("啊".encode("gb2312"), 2, 2, bytes([0, 255, 255, 10])),
                (b"\xff\xff", 1, 1, b"\x00"),
                ("好".encode("gb2312"), 1, 2, bytes([1, 2])),
            ])
            (raw / "200.gnt").write_bytes(data)
            out = tmp_path / "converted"
            report = convert_casia.convert_gnt_split(raw, out, "casia-hwdb1.1", "1.1",
                                                     "CASIA-HWDB-ACADEMIC", "test",
                                                     max_per_writer=1, limit=None)
            self.assertEqual(report["records_total"], 3)
            self.assertEqual(report["excluded_garbage"], 1)
            self.assertEqual(report["records_converted"], 1)
            rows = [json.loads(l) for l in (out / "manifest.jsonl").read_text(encoding="utf-8").splitlines()]
            self.assertEqual(len(rows), 1)
            self.assertEqual(rows[0]["text"], "啊")
            self.assertEqual(rows[0]["sample_type"], "isolated_character")
            self.assertIsNone(rows[0]["bounding_box"])
            self.assertTrue((out / rows[0]["image_path"]).is_file())


if __name__ == "__main__":
    unittest.main()
