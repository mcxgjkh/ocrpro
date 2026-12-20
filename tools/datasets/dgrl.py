"""DGRL reader for CASIA-HWDB2.x offline handwritten text pages.

Official format (NLPR Offline_database.html Table 4):
  File header: Size of Header (int32; 36+strlen(illustr)), Format code (8B "DGRL"),
    Illustration (text), Code type (20B, e.g. "GB"), Code length (int16), Bits/pixel (int16).
  Image records: height (int32), width (int32), line number (int32);
  Line records: char number (int32), char codes (char_number * code_length; 0xFF bytes
    mean garbage), top-left coordinates (int32 top, int32 left), height (int32),
    width (int32), bitmap (height*width bytes; gray 0..254, background 255).
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path


class DgrlFormatError(ValueError):
    pass


@dataclass
class DgrlLine:
    index: int
    text: str
    labels: list[str]
    has_garbage: bool
    top: int
    left: int
    width: int
    height: int
    bitmap: bytes

    @property
    def bbox(self) -> dict:
        return {"x": self.left, "y": self.top, "w": self.width, "h": self.height}


@dataclass
class DgrlPage:
    illustration: str
    code_type: str
    code_length: int
    bits_per_pixel: int
    width: int
    height: int
    lines: list[DgrlLine] = field(default_factory=list)


def _decode_code(raw: bytes, code_type: str) -> str:
    if not raw or all(b == 0xFF for b in raw):
        return ""
    # ASCII labels are stored as `<ascii>\x00` in a 2-byte code slot.
    trimmed = raw.rstrip(b"\x00")
    if not trimmed:
        return ""
    if code_type.upper().startswith("GB"):
        try:
            return trimmed.decode("gb18030")
        except UnicodeDecodeError:
            return ""
    if code_type.upper().startswith("ASCII"):
        return trimmed.decode("ascii", errors="replace")
    return trimmed.decode("latin1")


def parse_dgrl(data: bytes, source: str = "<bytes>") -> DgrlPage:
    view = memoryview(data)
    total = len(data)

    def need(offset: int, count: int) -> None:
        if offset + count > total:
            raise DgrlFormatError(f"{source}: truncated at offset {offset} (need {count})")

    need(0, 4)
    header_size = struct.unpack_from("<i", data, 0)[0]
    if header_size < 36 or header_size > total:
        raise DgrlFormatError(f"{source}: implausible header size {header_size}")
    fmt = bytes(view[4:12]).rstrip(b"\x00")
    # Official text says "DGRL", real files store "DGR" padded to 8 bytes with NULs.
    if not (fmt.startswith(b"DGRL") or fmt == b"DGR"):
        raise DgrlFormatError(f"{source}: missing DGRL format code ({fmt!r})")
    illustr_len = header_size - 36
    if illustr_len < 0:
        raise DgrlFormatError(f"{source}: negative illustration length")
    illustration_raw = bytes(view[12:12 + illustr_len])
    illustration = illustration_raw.split(b"\x00", 1)[0].decode("utf-8", errors="replace")
    pos = 12 + illustr_len
    need(pos, 20)
    code_type = bytes(view[pos:pos + 20]).split(b"\x00", 1)[0].decode("ascii", errors="replace")
    pos += 20
    need(pos, 4)
    code_length, bits_per_pixel = struct.unpack_from("<hh", data, pos)
    pos += 4
    if code_length <= 0 or code_length > 8:
        raise DgrlFormatError(f"{source}: bad code length {code_length}")

    need(pos, 12)
    height, width, line_count = struct.unpack_from("<iii", data, pos)
    pos += 12
    if height <= 0 or width <= 0 or height > 20000 or width > 20000:
        raise DgrlFormatError(f"{source}: bad page size {width}x{height}")
    if line_count < 0 or line_count > 2000:
        raise DgrlFormatError(f"{source}: bad line count {line_count}")

    page = DgrlPage(illustration, code_type, code_length, bits_per_pixel, width, height)
    for line_index in range(line_count):
        need(pos, 4)
        char_num = struct.unpack_from("<i", data, pos)[0]
        pos += 4
        if char_num < 0 or char_num > 5000:
            raise DgrlFormatError(f"{source}: bad char count {char_num} in line {line_index}")
        label_bytes = char_num * code_length
        need(pos, label_bytes)
        raw_codes = bytes(view[pos:pos + label_bytes])
        pos += label_bytes
        need(pos, 20)
        top, left, lh, lw = struct.unpack_from("<iiii", data, pos)
        pos += 16
        if lh < 0 or lw < 0 or lh > 20000 or lw > 20000:
            raise DgrlFormatError(f"{source}: bad line size {lw}x{lh} in line {line_index}")
        bitmap_len = lw * lh
        need(pos, bitmap_len)
        bitmap = bytes(view[pos:pos + bitmap_len])
        pos += bitmap_len

        codes = [raw_codes[i * code_length:(i + 1) * code_length] for i in range(char_num)]
        has_garbage = any(all(b == 0xFF for b in c) for c in codes)
        labels = [_decode_code(c, code_type) for c in codes]
        page.lines.append(DgrlLine(
            index=line_index,
            text="".join(labels),
            labels=labels,
            has_garbage=has_garbage,
            top=top,
            left=left,
            width=lw,
            height=lh,
            bitmap=bitmap,
        ))
    if pos != total:
        # Some releases may pad the final record; tolerate only small zero padding.
        trailing = bytes(view[pos:])
        if trailing.strip(b"\x00"):
            raise DgrlFormatError(f"{source}: {len(trailing)} unexpected trailing bytes")
    return page


def read_dgrl(path: str | Path) -> DgrlPage:
    return parse_dgrl(Path(path).read_bytes(), str(path))
