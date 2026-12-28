# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The packed files of the web pages have the format that src/webfiles_core.cpp reads
# (tests/host/test_webfiles.cpp), and the same files always give the same block.
import gzip
import hashlib
import struct
import subprocess
import sys

import pytest

import pack_web
from conftest import TOOLS

CSS = b":root { --bg: #08131c; }\n" * 40
LOGO = b"<svg xmlns='http://www.w3.org/2000/svg'/>"


def read(block):
    assert block[:4] == b"LGWF"
    version, count = struct.unpack_from("<HH", block, 4)
    assert version == 1
    files, pos = {}, 8
    for _ in range(count):
        offset, length = struct.unpack_from("<II", block, pos)
        pos += 8
        texts = []
        for _ in range(3):
            end = block.index(b"\0", pos)
            texts.append(block[pos:end].decode())
            pos = end + 1
        files[texts[0]] = (texts[1], texts[2], block[offset:offset + length])
    return files, pos


def test_block():
    files, table_end = read(pack_web.pack([("lgal.css", CSS), ("logo.svg", LOGO)]))
    assert list(files) == ["lgal.css", "logo.svg"]
    mime, etag, data = files["lgal.css"]
    assert mime == "text/css; charset=utf-8" and gzip.decompress(data) == CSS and len(data) < len(CSS)
    assert etag == f'"{hashlib.sha256(CSS).hexdigest()[:16]}"'
    assert files["logo.svg"][0] == "image/svg+xml" and gzip.decompress(files["logo.svg"][2]) == LOGO


def test_nothing_between_and_behind_the_files():
    block = pack_web.pack([("lgal.css", CSS), ("logo.svg", LOGO)])
    files, table_end = read(block)
    assert block[table_end:] == files["lgal.css"][2] + files["logo.svg"][2]


def test_command(tmp_path):
    (tmp_path / "a.css").write_bytes(CSS)
    out = tmp_path / "web.bin"
    call = [sys.executable, str(TOOLS / "pack_web.py"), str(out), f"lib/a.css={tmp_path / 'a.css'}"]
    subprocess.run(call, check=True, capture_output=True)
    first = out.read_bytes()
    assert list(read(first)[0]) == ["lib/a.css"]
    subprocess.run(call, check=True, capture_output=True)
    assert out.read_bytes() == first  # the same image from the same sources
    assert [p.name for p in tmp_path.iterdir() if p.name.endswith(".tmp")] == []


def test_unknown_file_type():
    with pytest.raises(SystemExit, match="font.woff2"):
        pack_web.pack([("font.woff2", b"")])


@pytest.mark.parametrize("args", [[], ["out.bin"], ["out.bin", "lgal.css"]])
def test_usage(args):
    r = subprocess.run([sys.executable, str(TOOLS / "pack_web.py"), *args], capture_output=True, text=True)
    assert r.returncode != 0 and "Usage" in r.stderr
