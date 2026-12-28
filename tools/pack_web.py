#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Packs files of the web pages into one block that is embedded in the firmware and served by
lgal/webfiles.h.

Every file is gzip-compressed (deterministic: no name, no time) and served as it is with
"Content-Encoding: gzip". Format (little endian, offsets from the start of the block):

  "LGWF" | u16 version=1 | u16 count
  count x { u32 offset | u32 length | path \\0 | mime \\0 | etag \\0 }
  data

The path has no leading "/", the etag is part of the SHA-256 of the file, in quotes.

Usage: pack_web.py <output file> <path>=<file> ...
"""
import gzip
import hashlib
import io
import os
import pathlib
import struct
import sys

MIME = {
    ".css": "text/css; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".svg": "image/svg+xml",
}


def compress(data):
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, compresslevel=9, mtime=0) as f:
        f.write(data)
    return buf.getvalue()


def pack(files):
    """files: [(path, content)]; returns the block."""
    names, blobs = [], []
    for path, raw in files:
        mime = MIME.get(pathlib.PurePosixPath(path).suffix)
        if not mime:
            raise SystemExit(f"{path}: unknown file type, add it to MIME")
        etag = f'"{hashlib.sha256(raw).hexdigest()[:16]}"'
        names.append(b"".join(s.encode() + b"\0" for s in (path, mime, etag)))
        blobs.append(compress(raw))
    offset = 8 + sum(8 + len(n) for n in names)
    table = b""
    for name, blob in zip(names, blobs):
        table += struct.pack("<II", offset, len(blob)) + name
        offset += len(blob)
    return b"LGWF" + struct.pack("<HH", 1, len(files)) + table + b"".join(blobs)


def main():
    if len(sys.argv) < 3 or not all("=" in a for a in sys.argv[2:]):
        raise SystemExit(__doc__)
    out = pathlib.Path(sys.argv[1])
    files = []
    for arg in sys.argv[2:]:
        path, name = arg.split("=", 1)
        files.append((path, pathlib.Path(name).read_bytes()))
    data = pack(files)
    tmp = out.with_name(out.name + ".tmp")
    tmp.write_bytes(data)
    os.replace(tmp, out)
    print(f"{out.name}: {len(files)} files, {sum(len(raw) for _, raw in files)} -> {len(data)} bytes")


if __name__ == "__main__":
    main()
