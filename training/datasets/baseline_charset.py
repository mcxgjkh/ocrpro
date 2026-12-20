"""Baseline synthetic charset constants (pure stdlib, no numpy/PIL dependency).

Extracted from synthetic_lines.py so tooling (char inventory audit, dataset
tooling) can import the baseline character list without pulling in the
rendering stack. Labels are generated from known strings; the 218-char baseline
stays first in versioned charsets for compatibility.
"""

from __future__ import annotations

CHINESE_CHARS = (
    "的一是了我不人在他有这个上们来到时大地为子中你说生国年着就那和要她出也得里后自以会家可下而过天去"
    "能对小多然于心学么之都好看起发当没成只如事把还用第样道想作种开美总从无情己面最女但现前些所同日手"
    "又行意动方期它头经长儿回位分爱老因很给名法间斯知世什两次使身者被高已亲其进此话常与活正感"
)
LATIN = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
PUNCT = ".,:;!?+-=()/'\"%#"
CHARS: list[str] = []
for ch in CHINESE_CHARS + LATIN + PUNCT:
    if ch not in CHARS and ch not in (" ", "\n", "\t"):
        CHARS.append(ch)


def metadata_character() -> str:
    """PP-OCR style `character` metadata: one glyph per line (space appended by engine)."""
    return "\n".join(CHARS)


def num_classes() -> int:
    return len(CHARS) + 2  # blank + chars + space
