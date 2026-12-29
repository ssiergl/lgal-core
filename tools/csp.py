#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Content Security Policy of the web pages: a browser only runs the scripts that come with the
firmware. Text from outside, the name of a Wi-Fi network for example, cannot bring its own along,
even where a page forgets to escape it.

All pages get the same policy (http::page_headers). It allows the script files of the device and the
scripts written in the pages, by their hash; an attribute like onclick="..." is no longer possible.
Other sites may show the pages in a frame, Home Assistant does.

Usage: csp.py <output C++ header> <page.html> ...
"""
import base64
import hashlib
import os
import pathlib
import re
import sys

SCRIPT = re.compile(r"<script\b([^>]*)>(.*?)</script>", re.S | re.I)


def scripts(page):
    """The scripts written in a page (text), as the browser hashes them; the import map is one too"""
    return [text for attributes, text in SCRIPT.findall(page) if not re.search(r"\bsrc\s*=", attributes)]


def policy(pages):
    """pages: texts of the HTML files"""
    hashes = {base64.b64encode(hashlib.sha256(s.encode()).digest()).decode() for p in pages for s in scripts(p)}
    return "; ".join((
        "default-src 'none'",
        " ".join(["script-src 'self'", *(f"'sha256-{h}'" for h in sorted(hashes))]),
        "style-src 'self' 'unsafe-inline'",
        "img-src 'self'",
        "connect-src 'self' ws: wss:",  # older versions of Safari do not count the WebSocket as 'self'
        "form-action 'self'",
        "base-uri 'none'",
    ))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    out = pathlib.Path(sys.argv[1])
    text = policy([pathlib.Path(p).read_text(encoding="utf-8") for p in sys.argv[2:]])
    tmp = out.with_name(out.name + ".tmp")
    tmp.write_text(f'// written by tools/csp.py\n#pragma once\n#define LGAL_CSP "{text}"\n', encoding="utf-8")
    os.replace(tmp, out)


if __name__ == "__main__":
    main()
