import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from datasets import dgrl, gnt, schema, splits  # noqa: E402


def build_gnt(records):
    out = bytearray()
    for tag, w, h, bitmap in records:
        body = tag + struct.pack("<HH", w, h) + bitmap
        out += struct.pack("<I", len(body) + 4) + body
    return bytes(out)


def build_dgrl(lines, width=200, height=100, code_type=b"GB", illustration=b"demo"):
    illustr = illustration
    header_size = 36 + len(illustr)
    out = bytearray()
    out += struct.pack("<i", header_size)
    out += b"DGRL\x00\x00\x00\x00"
    out += illustr
    out += code_type.ljust(20, b"\x00")
    out += struct.pack("<hh", 2, 8)
    out += struct.pack("<iii", height, width, len(lines))
    for text, top, left, lh, lw, bitmap in lines:
        labels = text.encode("gb18030") if isinstance(text, str) else text
        char_num = len(labels) // 2
        out += struct.pack("<i", char_num) + labels
        out += struct.pack("<iiii", top, left, lh, lw) + bitmap
    return bytes(out)


class GntTest(unittest.TestCase):
    def test_reads_records_and_decodes_gb2312(self):
        import tempfile
        from pathlib import Path
        data = build_gnt([
            ("啊".encode("gb2312"), 2, 2, bytes([0, 255, 255, 10])),
            ("好".encode("gb2312"), 1, 2, bytes([1, 2])),
        ])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "w1.gnt"
            path.write_bytes(data)
            items = list(gnt.open_gnt(path))
        self.assertEqual(len(items), 2)
        self.assertEqual(items[0].label, "啊")
        self.assertEqual((items[0].width, items[0].height), (2, 2))
        self.assertEqual(items[0].size, 4 + 2 + 4 + 4)
        self.assertEqual(items[1].label, "好")
        self.assertEqual(items[1].offset, items[0].size)

    def test_truncated_and_garbage_record(self):
        import tempfile
        from pathlib import Path
        data = build_gnt([(b"\xff\xff", 1, 1, b"\x00")])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "g.gnt"
            path.write_bytes(data)
            items = list(gnt.open_gnt(path))
            self.assertEqual(items[0].label, "")
            path.write_bytes(data[:-1])
            with self.assertRaises(gnt.GntFormatError):
                list(gnt.open_gnt(path))


class DgrlTest(unittest.TestCase):
    def test_parses_header_and_lines(self):
        lines = [
            ("你好", 10, 20, 20, 60, bytes([7] * (20 * 60))),
            ("好", 40, 5, 16, 10, bytes([3] * (16 * 10))),
        ]
        page = dgrl.parse_dgrl(build_dgrl(lines), "fixture.dgrl")
        self.assertEqual(page.width, 200)
        self.assertEqual(page.height, 100)
        self.assertEqual(page.code_type, "GB")
        self.assertEqual(page.illustration, "demo")
        self.assertEqual(len(page.lines), 2)
        self.assertEqual(page.lines[0].text, "你好")
        self.assertEqual(page.lines[0].labels, ["你", "好"])
        self.assertEqual(page.lines[0].bbox, {"x": 20, "y": 10, "w": 60, "h": 20})
        self.assertEqual(len(page.lines[0].bitmap), 60 * 20)
        self.assertFalse(page.lines[0].has_garbage)

    def test_garbage_labels_and_truncation(self):
        lines = [(b"\xff\xff" + "好".encode("gb18030"), 0, 0, 4, 10, bytes([1] * 40))]
        page = dgrl.parse_dgrl(build_dgrl(lines))
        self.assertTrue(page.lines[0].has_garbage)
        self.assertEqual(page.lines[0].labels, ["", "好"])
        with self.assertRaises(dgrl.DgrlFormatError):
            dgrl.parse_dgrl(build_dgrl(lines)[:-5])
        with self.assertRaises(dgrl.DgrlFormatError):
            dgrl.parse_dgrl(b"NOTDGRL" + b"\x00" * 64)

    def test_rejects_bad_format_code(self):
        raw = bytearray(build_dgrl([("好", 0, 0, 4, 8, bytes(32))]))
        raw[4:12] = b"XXXX\x00\x00\x00\x00"
        with self.assertRaises(dgrl.DgrlFormatError):
            dgrl.parse_dgrl(bytes(raw))


class SchemaAndSplitTest(unittest.TestCase):
    def make_sample(self, sid, writer, split, text="牛顿定律", image_sha="", page="p1"):
        return schema.make_sample(
            sample_id=sid, dataset_id="casia-hwdb2.0", dataset_version="2.0",
            writer_id=writer, page_id=page, image_path=f"img/{sid}.png", text=text,
            bounding_box={"x": 0, "y": 0, "w": 10, "h": 10},
            character_labels=list(text), language="zh", script_type="han",
            document_type="note", sample_type="text_line", license_id="CASIA-HWDB-ACADEMIC",
            split=split, source_reference="fixture", image_sha256=image_sha,
        )

    def test_schema_required_fields_and_validation(self):
        sample = self.make_sample("s1", "w1", "train")
        self.assertEqual(schema.validate_sample(sample), [])
        for field in schema.REQUIRED_SAMPLE_FIELDS:
            self.assertIn(field, sample)
        broken = dict(sample)
        del broken["writer_id"]
        broken["split"] = "unknown"
        problems = schema.validate_sample(broken)
        self.assertTrue(any("missing field writer_id" in p for p in problems))
        self.assertTrue(any("invalid split" in p for p in problems))
        with self.assertRaises(ValueError):
            schema.make_sample(
                sample_id="s2", dataset_id="d", dataset_version="1", writer_id="w1",
                page_id="p1", image_path="i.png", text="x", bounding_box=None,
                character_labels=[], language="zh", script_type="han", document_type="note",
                sample_type="bogus", license_id="L", split="train", source_reference="r")

    def test_split_leakage_detects_writer_and_duplicate_leaks(self):
        good = [self.make_sample("a", "w1", "train", image_sha="i1", page="p1"),
                self.make_sample("b", "w2", "test", "其他内容", image_sha="i2", page="p2")]
        report = splits.audit_split_leakage(good)
        self.assertTrue(report["ok"], report)
        leaked = good + [self.make_sample("c", "w1", "test", "另一句", image_sha="i1", page="p1")]
        report2 = splits.audit_split_leakage(leaked)
        self.assertFalse(report2["ok"])
        self.assertTrue(any("train" in k and "test" in k for k in report2["writer_overlaps"]))
        self.assertEqual(report2["duplicate_images_across_splits"], 1)
        self.assertEqual(report2["duplicate_pages_across_splits"], 1)


if __name__ == "__main__":
    unittest.main()
