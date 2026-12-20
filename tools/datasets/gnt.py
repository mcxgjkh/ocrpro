"""GNT reader for CASIA-HWDB1.x offline isolated Chinese character files.

Official format (NLPR Offline_database.html Table 2):
  per record: size (uint32, bytes to the next sample including this field),
              tag code (2 bytes, GB2312/GBK bytes), width (uint16), height (uint16),
              bitmap (width*height bytes; background 255, foreground gray 0..254).
Each .gnt file stores samples of one writer.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path


class GntFormatError(ValueError):
    pass


@dataclass
class GntSample:
    record_index: int
    offset: int
    size: int
    tag_bytes: bytes
    label: str
    width: int
    height: int
    bitmap: bytes


def decode_gb_tag(tag_bytes: bytes) -> str:
    # The tag field is fixed-width (2 bytes); ASCII/digit labels are stored as
    # `<ascii>\x00`, so trailing NULs must be stripped before decoding.
    tag_bytes = tag_bytes.rstrip(b"\x00")
    if not tag_bytes or all(b == 0xFF for b in tag_bytes):
        return ""
    try:
        return tag_bytes.decode("gb2312")
    except UnicodeDecodeError:
        try:
            return tag_bytes.decode("gbk")
        except UnicodeDecodeError:
            return ""


def open_gnt(path: str | Path):
    return GntReader(path)


class GntReader:
    """Iterates records of one .gnt file; streaming, does not load the whole file."""

    def __init__(self, path: str | Path):
        self.path = Path(path)

    def __iter__(self):
        offset = 0
        index = 0
        with self.path.open("rb") as handle:
            while True:
                header = handle.read(4)
                if not header:
                    return
                if len(header) != 4:
                    raise GntFormatError(f"{self.path.name}: truncated size field at offset {offset}")
                size = struct.unpack("<I", header)[0]
                if size < 10 or size > 4_000_000:
                    raise GntFormatError(f"{self.path.name}: implausible record size {size} at offset {offset}")
                body = handle.read(size - 4)
                if len(body) != size - 4:
                    raise GntFormatError(f"{self.path.name}: truncated record at offset {offset}")
                tag = body[:2]
                width, height = struct.unpack("<HH", body[2:6])
                bitmap = body[6:]
                if width <= 0 or height <= 0 or width > 2048 or height > 2048:
                    raise GntFormatError(f"{self.path.name}: bad dimensions {width}x{height} at {offset}")
                if len(bitmap) != width * height:
                    raise GntFormatError(
                        f"{self.path.name}: bitmap {len(bitmap)} != {width}x{height} at {offset}"
                    )
                yield GntSample(index, offset, size, tag, decode_gb_tag(tag), width, height, bitmap)
                offset += size
                index += 1

def read_record_at(path: str | Path, offset: int) -> GntSample:
    """Reads a single record located at `offset` (as yielded by GntReader)."""
    with Path(path).open("rb") as handle:
        handle.seek(offset)
        header = handle.read(4)
        if len(header) != 4:
            raise GntFormatError(f"{Path(path).name}: truncated size field at offset {offset}")
        size = struct.unpack("<I", header)[0]
        if size < 10 or size > 4_000_000:
            raise GntFormatError(f"{Path(path).name}: implausible record size {size} at offset {offset}")
        body = handle.read(size - 4)
        if len(body) != size - 4:
            raise GntFormatError(f"{Path(path).name}: truncated record at offset {offset}")
        tag = body[:2]
        width, height = struct.unpack("<HH", body[2:6])
        bitmap = body[6:]
        if width <= 0 or height <= 0 or width > 2048 or height > 2048:
            raise GntFormatError(f"{Path(path).name}: bad dimensions {width}x{height} at {offset}")
        if len(bitmap) != width * height:
            raise GntFormatError(
                f"{Path(path).name}: bitmap {len(bitmap)} != {width}x{height} at {offset}"
            )
        return GntSample(0, offset, size, tag, decode_gb_tag(tag), width, height, bitmap)

