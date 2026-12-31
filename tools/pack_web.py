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

Usage: pack_web.py <output file> <path>=<file> ... <path>/=<folder> ...

<path>/=<folder> takes all files of the folder below that path, ./=<folder> at the top. Files of
other types than those of the pages (a README, a license) stay out of it. A file named later
replaces one with the same path. Only texts (lang/<code>.json) come together in one file: an
optional part of the core adds its own to those of the core.
"""
import gzip
import hashlib
import io
import json
import os
import pathlib
import struct
import sys

MIME = {
    ".css": "text/css; charset=utf-8",
    ".html": "text/html; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".json": "application/json",
    ".mjs": "text/javascript; charset=utf-8",
    ".png": "image/png",
    ".svg": "image/svg+xml",
    ".txt": "text/plain; charset=utf-8",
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


def find(args):
    """{path: its files} of the arguments <path>=<file> and <path>/=<folder>; only texts have several"""
    files = {}
    for arg in args:
        path, name = arg.split("=", 1)
        source = pathlib.Path(name)
        if not path.endswith("/"):
            files[path] = [source]
            continue
        if not source.is_dir():
            raise SystemExit(f"{name}: no such folder")
        for f in sorted(source.rglob("*")):
            if f.is_file() and f.suffix in MIME:
                p = str(pathlib.PurePosixPath(path) / f.relative_to(source).as_posix())
                files[p] = [*files.get(p, []), f] if f.suffix == ".json" else [f]
    return files


def read(sources):
    """Content of the files of one path"""
    if len(sources) == 1:
        return sources[0].read_bytes()
    texts = {}
    for f in sources:
        texts.update(json.loads(f.read_text(encoding="utf-8")))
    return json.dumps(texts, ensure_ascii=False, indent=2).encode()


def collect(args):
    """[(path, content)] of the arguments"""
    return [(path, read(sources)) for path, sources in find(args).items()]


def main():
    if len(sys.argv) < 3 or not all("=" in a for a in sys.argv[2:]):
        raise SystemExit(__doc__)
    out = pathlib.Path(sys.argv[1])
    files = collect(sys.argv[2:])
    data = pack(files)
    tmp = out.with_name(out.name + ".tmp")
    tmp.write_bytes(data)
    os.replace(tmp, out)
    print(f"{out.name}: {len(files)} files, {sum(len(raw) for _, raw in files)} -> {len(data)} bytes")


if __name__ == "__main__":
    main()
