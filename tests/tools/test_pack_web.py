# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The packed files of the web pages have the format that src/webfiles_core.cpp reads
# (tests/host/test_webfiles.cpp), and the same files always give the same block.
import gzip
import hashlib
import json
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


def test_folder(tmp_path):
    for name in ("app.js", "lang/de.json", "vendor/preact.mjs", "vendor/README.md", "vendor/LICENSE-preact", ".DS_Store"):
        (tmp_path / "www" / name).parent.mkdir(parents=True, exist_ok=True)
        (tmp_path / "www" / name).write_text(name)
    (tmp_path / "logo.svg").write_bytes(LOGO)
    files = pack_web.collect([f"logo.svg={tmp_path / 'logo.svg'}", f"./={tmp_path / 'www'}", f"core/={tmp_path / 'www'}"])
    # a README, a license or a file of the system is not part of the pages
    names = ["app.js", "lang/de.json", "vendor/preact.mjs"]
    assert [path for path, _ in files] == ["logo.svg", *names, *("core/" + n for n in names)]
    assert dict(files)["core/lang/de.json"] == b"lang/de.json"
    assert [mime for mime, _, _ in read(pack_web.pack(files))[0].values()][1:3] == \
        ["text/javascript; charset=utf-8", "application/json"]


def test_later_file_replaces_an_earlier_one(tmp_path):
    (tmp_path / "www").mkdir()
    (tmp_path / "www" / "logo.svg").write_text("<svg id='own'/>")
    (tmp_path / "logo.svg").write_bytes(LOGO)
    files = pack_web.collect([f"logo.svg={tmp_path / 'logo.svg'}", f"./={tmp_path / 'www'}"])
    assert files == [("logo.svg", b"<svg id='own'/>")]


def test_texts_come_together(tmp_path):
    """An optional part of the core adds its texts and its pages to those of the core"""
    for name, text in {"ui/lang/de.json": '{"a": "Ä", "b": "B"}', "ui/lang/fr.json": '{"a": "É"}', "ui/app.js": "app",
                       "part/lang/de.json": '{"c": "C"}', "part/views/card.js": "card"}.items():
        (tmp_path / name).parent.mkdir(parents=True, exist_ok=True)
        (tmp_path / name).write_text(text, encoding="utf-8")
    core, part = f"core/={tmp_path / 'ui'}", f"core/={tmp_path / 'part'}"
    files = dict(pack_web.collect([core, part]))
    assert json.loads(files.pop("core/lang/de.json")) == {"a": "Ä", "b": "B", "c": "C"}
    assert files == {"core/app.js": b"app", "core/lang/fr.json": '{"a": "É"}'.encode(), "core/views/card.js": b"card"}
    # without the part the file stays as it is
    assert dict(pack_web.collect([core]))["core/lang/de.json"] == '{"a": "Ä", "b": "B"}'.encode()


def test_missing_folder(tmp_path):
    with pytest.raises(SystemExit, match="no such folder"):
        pack_web.collect([f"./={tmp_path / 'nothing'}"])


def test_unknown_file_type():
    with pytest.raises(SystemExit, match="font.woff2"):
        pack_web.pack([("font.woff2", b"")])


@pytest.mark.parametrize("args", [[], ["out.bin"], ["out.bin", "lgal.css"]])
def test_usage(args):
    r = subprocess.run([sys.executable, str(TOOLS / "pack_web.py"), *args], capture_output=True, text=True)
    assert r.returncode != 0 and "Usage" in r.stderr
