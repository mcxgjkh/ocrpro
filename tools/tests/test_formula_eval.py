import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import formula_eval  # noqa: E402


class FormulaEvalTest(unittest.TestCase):
    def test_cer_exact_empty_and_parse(self):
        rows = [
            {"sample_id": "a", "reference_latex": "x^{2}+1", "predicted_latex": "x^{2}+1"},
            {"sample_id": "b", "reference_latex": "\\frac{1}{2}", "predicted_latex": "\\frac{1}{2} "},
            {"sample_id": "c", "reference_latex": "a+b", "predicted_latex": "a-b"},
            {"sample_id": "d", "reference_latex": "x", "predicted_latex": ""},
            {"sample_id": "e", "reference_latex": "\\begin{array}{r}a\\end{array}",
             "predicted_latex": "\\begin{array}{r}a"},
        ]
        report = formula_eval.evaluate_rows(rows)
        self.assertEqual(report["samples"], 5)
        ref_chars = sum(len(formula_eval.normalize(r["reference_latex"])) for r in rows)
        edits = sum(formula_eval.edit_distance(formula_eval.normalize(r["reference_latex"]),
                                               formula_eval.normalize(r["predicted_latex"])) for r in rows)
        self.assertEqual(report["cer"], round(edits / ref_chars, 4))
        self.assertEqual(report["exact_match"], round(2 / 5, 4))
        self.assertEqual(report["empty_prediction_rate"], round(1 / 5, 4))
        self.assertEqual(report["latex_parse_success_rate"], round(3 / 5, 4))

    def test_latex_parse_check(self):
        self.assertTrue(formula_eval.latex_parse_ok("\\frac{1}{2}"))
        self.assertFalse(formula_eval.latex_parse_ok("\\frac{1}{2"))
        self.assertFalse(formula_eval.latex_parse_ok("\\begin{a}x\\end{b}"))
        self.assertFalse(formula_eval.latex_parse_ok("}"))
        self.assertFalse(formula_eval.latex_parse_ok("   "))

    def test_normalize_removes_whitespace(self):
        self.assertEqual(formula_eval.normalize(" x ^ { 2 } "), "x^{2}")
        self.assertEqual(formula_eval.normalize(None), "")


if __name__ == "__main__":
    unittest.main()
