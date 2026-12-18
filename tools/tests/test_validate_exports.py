import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from validate_exports import validate_docx, validate_pdf  # noqa: E402


def make_minimal_docx(path: str, text: str = "Hello") -> None:
    with zipfile.ZipFile(path, "w") as zf:
        zf.writestr("[Content_Types].xml", "<Types/>")
        zf.writestr("_rels/.rels", "<Relationships/>")
        zf.writestr("word/styles.xml", "<w:styles xmlns:w='http://schemas.openxmlformats.org/wordprocessingml/2006/main'/>")
        zf.writestr("word/_rels/document.xml.rels", "<Relationships/>")
        zf.writestr(
            "word/document.xml",
            "<w:document xmlns:w='http://schemas.openxmlformats.org/wordprocessingml/2006/main'>"
            f"<w:body><w:p><w:r><w:t>{text}</w:t></w:r></w:p></w:body></w:document>",
        )


class ValidateExportsTest(unittest.TestCase):
    def test_docx_valid_and_missing_text(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "a.docx")
            make_minimal_docx(path, "牛顿运动定律")
            ok = validate_docx(path, ["牛顿运动定律"])
            self.assertTrue(ok["ok"], ok)
            bad = validate_docx(path, ["不存在的文字"])
            self.assertFalse(bad["ok"])

    def test_docx_rejects_non_zip(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "bad.docx")
            with open(path, "w") as fh:
                fh.write("not a zip")
            result = validate_docx(path)
            self.assertFalse(result["ok"])

    def test_pdf_missing_file(self):
        result = validate_pdf("/tmp/definitely_missing_file.pdf")
        self.assertFalse(result["ok"])


if __name__ == "__main__":
    unittest.main()
