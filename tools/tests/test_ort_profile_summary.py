import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import ort_profile_summary as ops  # noqa: E402


class OrtProfileSummaryTest(unittest.TestCase):
    def test_summarize_wrapped_trace(self):
        events = [
            {"name": "session_initialize", "cat": "Session", "dur": 12000},
            {"name": "Conv", "cat": "Node", "dur": 500, "args": {"op_name": "Conv", "provider": "CPUExecutionProvider"}},
            {"name": "Conv", "cat": "Node", "dur": 300, "args": {"op_name": "Conv", "provider": "CPUExecutionProvider"}},
            {"name": "Gemm", "cat": "Node", "dur": 900, "args": {"op_name": "Gemm", "provider": "CPUExecutionProvider"}},
            {"name": "Memcpy", "cat": "Node", "dur": 50, "args": {"op_name": "MemcpyToHost", "provider": "CUDAExecutionProvider"}},
        ]
        report = ops.summarize(events, top=2)
        self.assertEqual(report["event_count"], 5)
        self.assertEqual(report["total_duration_us_by_cat"]["Node"], 1750.0)
        self.assertEqual(report["top_ops_by_total_duration"][0], {"op_name": "Gemm", "total_us": 900.0, "count": 1})
        self.assertEqual(report["top_ops_by_total_duration"][1], {"op_name": "Conv", "total_us": 800.0, "count": 2})
        self.assertEqual(report["node_duration_us_by_provider"]["CUDAExecutionProvider"], 50.0)
        self.assertEqual(ops.summarize(events)["event_count"], 5)

    def test_load_events_accepts_list(self):
        import json
        import tempfile
        from pathlib import Path
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "p.json"
            path.write_text(json.dumps([{"name": "x", "cat": "Node", "dur": 1}]), encoding="utf-8")
            events = ops.load_events(path)
            self.assertEqual(len(events), 1)


if __name__ == "__main__":
    unittest.main()
