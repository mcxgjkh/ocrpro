import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from import_pdf import import_pdf, meaningful_chars, text_layer_pages  # noqa: E402


class ImportPdfTest(unittest.TestCase):
    def test_image_pdf_is_rendered(self):
        from PIL import Image

        with tempfile.TemporaryDirectory() as tmp:
            pdf = os.path.join(tmp, "scan.pdf")
            Image.new("RGB", (300, 200), (255, 255, 255)).save(pdf, "PDF")
            out_root = os.path.join(tmp, "out")
            record = import_pdf(pdf, out_root, "demo_scan", scenario="mixed", dpi=72)
            self.assertEqual(record["mode"], "image")
            self.assertEqual(record["page_count"], 1)
            self.assertEqual(len(record["pages"]), 1)
            self.assertTrue(os.path.exists(os.path.join(out_root, "demo_scan", "manifest.json")))
            page_path = os.path.join(out_root, record["pages"][0]["image"])
            self.assertTrue(os.path.exists(page_path))

    def test_text_pdf_prefers_native_layer(self):
        try:
            from reportlab.pdfgen import canvas
        except ImportError:
            self.skipTest("reportlab not installed")
        with tempfile.TemporaryDirectory() as tmp:
            pdf = os.path.join(tmp, "text.pdf")
            c = canvas.Canvas(pdf)
            c.setFont("Helvetica", 14)
            c.drawString(72, 720, "Hello OCR Pro native text layer sample")
            c.save()
            texts = text_layer_pages(pdf)
            self.assertGreaterEqual(meaningful_chars(texts[0]), 10)
            record = import_pdf(pdf, os.path.join(tmp, "out"), "demo_text")
            self.assertEqual(record["mode"], "text")
            self.assertEqual(record["pages"], [])
            self.assertTrue(os.path.exists(
                os.path.join(tmp, "out", "demo_text", "native_text.json")))


if __name__ == "__main__":
    unittest.main()
