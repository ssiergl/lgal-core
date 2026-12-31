# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The web pages of the core (www/, with those of its optional parts) as they are in the repository. They
# have no build step that would find these mistakes.
import json
import posixpath
import re

from conftest import TOOLS

WWW = TOOLS.parent / "www"
UI = WWW / "ui"
PARTS = sorted(TOOLS.parent.glob("optional/*/www"))
SAMPLE = TOOLS.parent / "tests" / "firmware" / "www"
MODULES = {p.relative_to(folder).as_posix(): p.read_text(encoding="utf-8") for folder in (UI, *PARTS) for p in folder.rglob("*.js")}
IMPORT = re.compile(r"^import (?:\{([^}]*)\}|\w+) from '([^']+)';", re.M)


def exports(source):
    """Names a module exports: export const a = …, b = …; function, class, let"""
    return set(re.findall(r"^export (?:async )?(?:function|class|const|let) (\w+)", source, re.M))


def imports(source):
    for names, path in IMPORT.findall(source):
        yield {n.split(" as ")[0].strip() for n in names.split(",") if n.strip()}, path


def test_relative_addresses():
    """No page names an address from the root ("/api/...", "/ui/...", "/login"): behind a proxy path
    (Home Assistant) that would leave the device"""
    pages = [p for d in (WWW, *PARTS) for p in d.rglob("*") if p.suffix in (".js", ".html") and "vendor" not in p.parts]
    assert len(pages) > 10
    for page in pages:
        assert re.findall(r"""['"`(]/(?:api|ui|login|setup|recovery|flags\.js|i18n\.js)\b[^'"`)\s]*""",
                          page.read_text(encoding="utf-8")) == [], page


def test_time_zones():
    """The settings page and the setup wizard offer the same time zones, in every device; the pages
    find the entry of a rule and of the browser's zone, so each stands in the list once"""
    own = re.findall(r"\['([^']+)',\s*'([^']+)',\s*\[([^\]]*)\]\]", MODULES["lib/zones.js"])
    names = [n for _, _, iana in own for n in iana.split(",")]
    assert len(own) > 25
    assert len(set(names)) == len(names) and len({rule for _, rule, _ in own}) == len(own)
    assert "import('./ui/core/lib/zones.js'" in (WWW / "setup.html").read_text(encoding="utf-8")
    always = (TOOLS.parent / "CMakeLists.txt").read_text(encoding="utf-8").split("if(CONFIG_LGAL_WEB_UI_DIR)")[0]
    assert '"core/lib/zones.js=${zones}"' in always  # the wizard is there without a web UI too


def test_import_map():
    """The start page names the folder of the modules and every vendored library"""
    page = (WWW / "index.html").read_text(encoding="utf-8")
    addresses = json.loads(re.search(r'<script type="importmap">(.*?)</script>', page, re.S)[1])["imports"]
    assert addresses.pop("lgal/") == "./ui/core/"
    assert {posixpath.basename(p) for p in addresses.values()} == {p.name for p in (UI / "vendor").glob("*.mjs")}
    for address in addresses.values():
        assert (UI / address.removeprefix("./ui/core/")).is_file()


def test_imports_exist():
    """Every name a module takes from another one is there: the browser stops at a missing one and
    shows nothing at all"""
    sources = {**MODULES, **{f"sample:{p.name}": p.read_text(encoding="utf-8") for p in SAMPLE.glob("*.js")}}
    found = 0
    for name, source in sources.items():
        for wanted, path in imports(source):
            if path.startswith("lgal/"):
                target = path.removeprefix("lgal/")
            elif path.startswith("."):
                target = posixpath.normpath(posixpath.join(posixpath.dirname(name), path))
            else:
                continue  # a vendored library
            if target == "../lib/reef.js":
                continue  # of the brand repository
            assert target in MODULES, f"{name}: {path}"
            assert wanted - exports(MODULES[target]) == set(), f"{name}: {path}"
            found += 1
    assert found > 10


def test_languages():
    """The firmware, the web UI and the page texts of the core know the same languages, each with its
    file: the web UI would ask for a missing one on every start"""
    header = (TOOLS.parent / "include" / "lgal" / "settings.h").read_text(encoding="utf-8")
    firmware = re.findall(r'"(\w+)"', re.search(r"kLanguages\[\] = \{([^}]*)\}", header)[1])
    listed = re.search(r"^export const languages = \[(.*)\];", MODULES["lib/i18n.js"], re.M)[1]
    assert firmware[0] == "en" and re.findall(r"\['(\w+)',", listed) == firmware
    for folder in (UI, *PARTS):
        assert sorted(p.stem for p in (folder / "lang").glob("*.json")) == sorted(firmware[1:]), folder


def test_optional_parts():
    """A part adds files to those of the core, it does not replace one. The core loads them only when the
    device says that it has the part: a static import would stop the pages of every other device"""
    assert PARTS
    for folder in PARTS:
        added = [p.relative_to(folder).as_posix() for p in folder.rglob("*.js")]
        assert added and not [name for name in added if (UI / name).exists()]
        core = {p.relative_to(UI).as_posix(): p.read_text(encoding="utf-8") for p in UI.rglob("*.js")}
        for name, source in core.items():
            wanted = {posixpath.normpath(posixpath.join(posixpath.dirname(name), path)) for _, path in imports(source)}
            assert not wanted & set(added), name
