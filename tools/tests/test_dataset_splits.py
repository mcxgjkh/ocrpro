import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from tools.datasets import make_splits, schema  # noqa: E402


def row(sid, writer, split, text="句子"):
    data = schema.make_sample(
        sample_id=sid, dataset_id="d", dataset_version="1", writer_id=writer, page_id=f"p{sid}",
        image_path=f"img/{sid}.png", text=text, bounding_box={"x": 0, "y": 0, "w": 5, "h": 5},
        character_labels=list(text), language="zh", script_type="han", document_type="doc",
        sample_type="text_line", license_id="L", split=split, source_reference="r")
    data["split"] = split
    return data


class MakeSplitsTest(unittest.TestCase):
    def test_writer_disjoint_split_keeps_test_and_is_deterministic(self):
        rows = [row(f"t{i}", f"w{i:02d}", "train", f"训练{i}") for i in range(10)]
        rows += [row(f"e{i}", f"e{i:02d}", "test", f"测试{i}") for i in range(3)]
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "all.jsonl"
            src.write_text("".join(json.dumps(r, ensure_ascii=False) + "\n" for r in rows),
                           encoding="utf-8")
            r1 = make_splits.make_splits([src], tmp_path / "out1", 0.2, 42)
            r2 = make_splits.make_splits([src], tmp_path / "out2", 0.2, 42)
            self.assertEqual(r1["writers"], r2["writers"])
            self.assertTrue(r1["leakage_audit"]["ok"])
            self.assertEqual(r1["counts"]["test"], 3)
            self.assertEqual(r1["counts"]["val"], 2)  # round(10*0.2)
            self.assertEqual(r1["counts"]["train"], 8)
            train_writers = set(r1["writers"]["train"])
            val_writers = set(r1["writers"]["val"])
            test_writers = set(r1["writers"]["test"])
            self.assertFalse(train_writers & val_writers)
            self.assertFalse(train_writers & test_writers)
            test_doc = [json.loads(l) for l in (tmp_path / "out1" / "test.jsonl").read_text(encoding="utf-8").splitlines()]
            self.assertTrue(all(d["writer_id"].startswith("e") for d in test_doc))
            self.assertTrue((tmp_path / "out1" / "split_report.json").is_file())


if __name__ == "__main__":
    unittest.main()
