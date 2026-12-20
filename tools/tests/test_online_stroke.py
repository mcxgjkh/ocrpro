import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from tools.datasets import online_stroke  # noqa: E402


class OnlineStrokeTest(unittest.TestCase):
    def test_parse_dcoh_layout_and_group_strokes(self):
        data = {
            "writer": "w001",
            "label": "abc",
            "points": [
                [1.0, 2.0, 0, 0.01, 0.0, 0.0, 0.5],
                [1.5, 2.5, 0, 0.02, 0.0, 0.0, 0.6],
                [3.0, 4.0, 1, 0.03, 0.1, 0.2, 0.7],
            ],
        }
        sample = online_stroke.parse_sample(data)
        self.assertEqual(sample.writer, "w001")
        self.assertEqual(sample.label, "abc")
        self.assertEqual(len(sample.points), 3)
        strokes = sample.strokes()
        self.assertEqual(len(strokes), 2)
        self.assertEqual(len(strokes[0]), 2)
        self.assertEqual(strokes[1][0].pressure, 0.7)

    def test_rejects_malformed_samples(self):
        with self.assertRaises(online_stroke.OnlineStrokeError):
            online_stroke.parse_sample({"writer": "w", "label": "a", "points": [[1, 2, 3]]})
        with self.assertRaises(online_stroke.OnlineStrokeError):
            online_stroke.parse_sample({"writer": "w", "label": "", "points": [[1, 2, 0, 0, 0, 0, 0]]})
        with self.assertRaises(online_stroke.OnlineStrokeError):
            online_stroke.parse_sample({"writer": "", "label": "x", "points": [[1, 2, 0, 0, 0, 0, 0]]})
        with self.assertRaises(online_stroke.OnlineStrokeError):
            online_stroke.parse_sample({"writer": "w", "label": "x", "points": []})


if __name__ == "__main__":
    unittest.main()
