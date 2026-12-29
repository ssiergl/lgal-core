# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The policy that all pages get lets their own scripts run and nothing else
import base64
import hashlib
import re
import subprocess
import sys

import csp
from conftest import TOOLS

WWW = TOOLS.parent / "www"
PAGES = {p.name: p.read_text(encoding="utf-8") for p in WWW.glob("*.html")}


def sha(text):
    return "'sha256-" + base64.b64encode(hashlib.sha256(text.encode()).digest()).decode() + "'"


def test_scripts():
    page = """<head><script>a = "ü"</script><SCRIPT type="module">
import './b.js';
</SCRIPT><script src="c.js"></script><script defer src = 'd.js'></script></head>"""
    assert csp.scripts(page) == ['a = "ü"', "\nimport './b.js';\n"]


def test_policy():
    parts = dict(p.split(" ", 1) for p in csp.policy(["<script>a</script>", "<script>b</script><script>a</script>"]).split("; "))
    assert set(parts["script-src"].split()) == {"'self'", sha("a"), sha("b")}
    assert len(parts["script-src"].split()) == 3  # the same script in two pages once
    assert parts["default-src"] == "'none'"
    assert "unsafe" not in parts["script-src"]
    assert "frame-ancestors" not in parts  # Home Assistant shows the pages in a frame


def test_pages():
    """Every page of the core is in the policy of the firmware, and none has a script it would not run:
    an attribute with code, an address of another host"""
    assert set(PAGES) == {"index.html", "login.html", "recovery.html", "setup.html"}
    cmake = (TOOLS.parent / "CMakeLists.txt").read_text(encoding="utf-8")
    assert set(re.search(r"set\(pages ([^)]*)\)", cmake)[1].split()) == {p.removesuffix(".html") for p in PAGES}
    sources = [*PAGES.values(), *(p.read_text(encoding="utf-8") for p in WWW.rglob("*.js"))]
    for text in sources:
        assert re.findall(r"<[a-z][^<>]*\son[a-z]+=[\"'][^<>]*", text) == []
        assert "javascript:" not in text
        assert re.findall(r"<script[^>]*\bsrc=[\"'](?:https?:)?//[^>]*", text) == []


def test_command(tmp_path):
    out = tmp_path / "lgal_csp.h"
    pages = [str(p) for p in sorted(WWW.glob("*.html"))]
    subprocess.run([sys.executable, str(TOOLS / "csp.py"), str(out), *pages], check=True)
    line = out.read_text(encoding="utf-8").splitlines()[-1]
    text = re.fullmatch(r'#define LGAL_CSP "([^"\\]*)"', line)[1]  # nothing to escape in C++
    assert text == csp.policy(PAGES.values())
