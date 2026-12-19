import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from import_provided_reference import import_reference, parse_markdown_pages  # noqa: E402


class ImportProvidedReferenceTest(unittest.TestCase):
    def test_parses_pages_and_strips_markdown_markers(self):
        md = "# Title\n\n## Page 1\n- first line\n  - nested item\n### heading\n\n## Page 2\n1. ordered\n* bullet\n"
        pages = parse_markdown_pages(md)
        self.assertEqual([p["page"] for p in pages], [1, 2])
        self.assertEqual(pages[0]["lines"], ["first line", "nested item", "heading"])
        self.assertEqual(pages[1]["lines"], ["ordered", "bullet"])

    def test_import_marks_user_provided_not_verified(self):
        with tempfile.TemporaryDirectory() as tmp:
            md = Path(tmp) / "ref.md"
            md.write_text("## Page 1\nhello\n## Page 2\nworld\n", encoding="utf-8")
            summary = import_reference(md, Path(tmp) / "out", "ref.md")
            self.assertFalse(summary["verified"])
            self.assertEqual(summary["reference_status"], "user_provided")
            page = json.loads((Path(tmp) / "out" / "page-1.json").read_text(encoding="utf-8"))
            self.assertEqual(page["reference_status"], "user_provided")
            self.assertFalse(page["verified"])
            self.assertIn("provenance", page)


if __name__ == "__main__":
    unittest.main()
