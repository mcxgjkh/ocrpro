import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import check_private_data as guard  # noqa: E402


class PrivateDataGuardTest(unittest.TestCase):
    def test_placeholder_and_non_private_files_pass(self):
        files = ["README.md", "engine/pipeline/pipeline.cpp",
                 "private_data/user_notes/.gitkeep",
                 "private_data/private_eval/.gitkeep"]
        self.assertEqual(guard.violations(files), [])

    def test_any_private_content_fails(self):
        bad = ["private_data/user_notes/note1.png",
               "private_data/private_eval/report.json",
               "private_data/private_annotations/labels.jsonl",
               "private_data/secret.txt"]
        self.assertEqual(guard.violations(bad), bad)

    def test_similar_names_do_not_match(self):
        self.assertEqual(guard.violations(["private_database/readme.md"]), [])


if __name__ == "__main__":
    unittest.main()
