# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The check of the translations finds each kind of mistake, in the core and in a device that adds
# texts and replaces some of the core. Both web UIs are made up here.
import json

import pytest

import check_translations

CORE = """addCore({
  en: {
    'nav.home': 'Overview', "err.field": "Please check: {f}",
    'busy': 'It\\'s busy – {n} left',  // a comment
  },
});
html`${t('nav.home')} ${t('busy', { n: 1 })}`;
"""
OWN = """add({ en: { 'tank': 'Tank {n}', 'busy': 'A pump runs', 'days': ['Mon', 'Tue'] } });
t('tank', { n: 1 }); t('nav.home'); t('nav.' + name);
"""
CORE_DE = {"nav.home": "Übersicht", "err.field": "Bitte prüfen: {f}", "busy": "Beschäftigt – noch {n}"}
OWN_DE = {"tank": "Becken {n}", "busy": "Eine Pumpe läuft", "days": ["Mo", "Di"]}


def web_ui(folder, source, **languages):
    (folder / "lang").mkdir(parents=True, exist_ok=True)
    (folder / "app.js").write_text(source, encoding="utf-8")
    for code, texts in languages.items():
        (folder / "lang" / f"{code}.json").write_text(json.dumps(texts), encoding="utf-8")


@pytest.fixture
def ui(repo, tmp_path, monkeypatch):
    core, own = tmp_path / "ui", repo / "components" / "webui" / "www"
    web_ui(core, CORE, de=CORE_DE)
    web_ui(own, OWN, de=OWN_DE)
    monkeypatch.setattr(check_translations, "CORE_UI", core)
    monkeypatch.setattr(check_translations, "OPTIONAL", tmp_path / "optional")
    with open(repo / "sdkconfig.defaults", "a") as f:
        f.write('CONFIG_LGAL_WEB_UI_DIR="components/webui/www"\n')
    return core, own


def run(capsys):
    with pytest.raises(SystemExit) as stop:
        check_translations.main()
    return stop.value.code, capsys.readouterr().out


def test_core_and_device(ui, capsys):
    assert run(capsys) == (0, "core: 3 strings, 1 languages, 0 problems\nLGAL Test: 3 strings, 1 languages, 0 problems\n")


def test_core_alone(ui, repo, capsys):
    (repo / "sdkconfig.defaults").unlink()
    assert run(capsys) == (0, "core: 3 strings, 1 languages, 0 problems\n")


@pytest.mark.parametrize("change,message", [
    ({"nav.home": None}, "core: de: missing nav.home"),
    ({"nav.old": "Alt"}, "core: de: unknown key nav.old"),
    ({"err.field": "Bitte prüfen: {x}"}, "core: de: err.field has placeholders ['x'], English ['f']"),
])
def test_translation_of_the_core(ui, capsys, change, message):
    texts = {k: v for k, v in {**CORE_DE, **change}.items() if v is not None}
    web_ui(ui[0], CORE, de=texts)
    code, out = run(capsys)
    assert code == 1 and message in out.splitlines()


@pytest.mark.parametrize("change,message", [
    ({"days": ["Mo"]}, "LGAL Test: de: days must be a list of 2"),
    ({"tank": None}, "LGAL Test: de: missing tank"),
    ({"nav.home": "Start"}, "LGAL Test: de: unknown key nav.home"),  # its English text stays that of the core
])
def test_translation_of_the_device(ui, capsys, change, message):
    texts = {k: v for k, v in {**OWN_DE, **change}.items() if v is not None}
    web_ui(ui[1], OWN, de=texts)
    code, out = run(capsys)
    assert code == 1 and message in out.splitlines()


@pytest.mark.parametrize("more,message", [
    ("add({ en: { 'tank': 'Again {n}' } });", "www/app.js: key tank defined twice"),
    ("t('tnak');", "www/app.js:3: t('tnak') has no English text"),
    ("add({ en: { 'nav.home': 'Overview {x}' } });", "nav.home: the text of the core has no placeholder ['x']"),
])
def test_sources_of_the_device(ui, capsys, more, message):
    web_ui(ui[1], OWN + more, de=OWN_DE)
    code, out = run(capsys)
    assert code == 1 and f"LGAL Test: {message}" in out.splitlines()


@pytest.mark.parametrize("german,problems", [
    ({"menu": "Menü", "left": "Noch {n}"}, []),
    ({"menu": "Menü"}, ["missing left"]),
    ({"menu": "Menü", "left": "Noch {x}", "old": "Alt"}, ["unknown key old", "left has placeholders ['x'], English ['n']"]),
])
def test_display(ui, repo, tmp_path, capsys, german, problems):
    """The texts of a display, of the core and of the device"""
    for folder, name in ((tmp_path / "optional", "lgal_display"), (repo / "components", "test_display")):
        (folder / name / "lang").mkdir(parents=True)
        for code, texts in (("en", {"menu": "Menu", "left": "{n} left"}), ("de", german)):
            (folder / name / "lang" / f"{code}.json").write_text(json.dumps(texts), encoding="utf-8")
    code, out = run(capsys)
    assert code == bool(problems)
    for name in ("lgal_display", "test_display"):
        assert [f"{name}: de: {p}" for p in problems] + [f"{name}: 2 strings, 1 languages, {len(problems)} problems"] == \
            [line for line in out.splitlines() if line.startswith(name)]


@pytest.mark.parametrize("more,german,problems", [
    ("", {}, []),
    ("", {"dp.title": None}, ["de: missing dp.title"]),
    ("addCore({ en: { 'busy': 'Busy' } });", {"busy": "Beschäftigt"}, ["key busy defined twice, also in the core"]),
])
def test_web_ui_of_an_optional_part(ui, tmp_path, capsys, more, german, problems):
    """Its texts join those of the core, which it uses as well; a device may replace them"""
    source = "addCore({ en: { 'dp.title': 'Display' } }); t('dp.title'); t('nav.home');" + more
    texts = {k: v for k, v in {"dp.title": "Anzeige", **german}.items() if v is not None}
    web_ui(tmp_path / "optional" / "lgal_display" / "www", source, de=texts)
    web_ui(ui[1], OWN + "add({ en: { 'dp.title': 'Screen' } }); t('dp.title');", de={**OWN_DE, "dp.title": "Schirm"})
    code, out = run(capsys)
    name = "lgal_display (web UI)"
    assert code == bool(problems) and "LGAL Test: 4 strings, 1 languages, 0 problems" in out.splitlines()
    assert [f"{name}: {p}" for p in problems] + [f"{name}: {1 + bool(more)} strings, 1 languages, {len(problems)} problems"] == \
        [line for line in out.splitlines() if line.startswith(name)]


def test_no_texts_found(ui, capsys):
    web_ui(ui[0], "")
    code, out = run(capsys)
    assert code == 1 and "no English texts found" in out
