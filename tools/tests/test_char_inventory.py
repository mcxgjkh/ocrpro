import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import char_inventory as ci  # noqa: E402


class CharInventoryTest(unittest.TestCase):
    def test_build_set_keeps_baseline_and_adds_symbol_groups(self):
        data = ci.build_character_set(["牛顿 F=ma α+β ² H₂O"], version="test")
        chars = data["characters"]
        for ch in ci.BASELINE_CHARS[:10]:
            self.assertIn(ch, chars)
        for ch in "αΩ×÷√∑→²₀":
            self.assertIn(ch, chars)
        self.assertEqual(data["char_count"], len(chars))
        self.assertEqual(sum(data["category_counts"].values()), len(chars))
        self.assertIn("牛顿", "".join(data["categories"]["cjk_unified"]))

    def test_unknowns_are_reported_not_dropped_or_spaced(self):
        chars = "ab"
        ids, unknown = ci.encode_text_with_unknowns("a b?", chars)
        self.assertEqual(ids, [1, len(chars) + 1, 2])
        self.assertEqual(unknown, ["?"])
        ids2, unknown2 = ci.encode_text_with_unknowns("龘", chars)
        self.assertEqual(ids2, [])
        self.assertEqual(unknown2, ["龘"])

    def test_category_assignment(self):
        self.assertEqual(ci.category_of("A"), "latin_letters")
        self.assertEqual(ci.category_of("7"), "digits")
        self.assertEqual(ci.category_of("α"), "greek_letters")
        self.assertEqual(ci.category_of("≤"), "math_symbols")
        self.assertEqual(ci.category_of("→"), "arrows")
        self.assertEqual(ci.category_of("²"), "sub_superscripts")
        self.assertEqual(ci.category_of("，"), "cjk_punctuation")
        self.assertEqual(ci.category_of("中"), "cjk_unified")


if __name__ == "__main__":
    unittest.main()
