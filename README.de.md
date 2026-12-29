<!-- SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

<p align="center"><a href="https://github.com/ssiergl/lgal-brand"><img src="https://raw.githubusercontent.com/ssiergl/lgal-brand/main/logo/lgal-plaque.svg" width="200" alt="LG Aquatic Life"></a></p>

# LGAL Core

*[English](README.md) · Deutsch*

Die gemeinsame Firmware-Basis der Geräte von **LG Aquatic Life**: eine ESP-IDF-Komponente für
den ESP32-S3, die jedes Geräte-Repository als Git-Submodul unter `components/lgal_core`
einbindet. Sie ist im [LGAL Doser](https://github.com/ssiergl/lgal-doser) entstanden und bringt
ihre Historie von dort mit.

## Was sie kann

- **Netz:** Ethernet (W5500) als Hauptverbindung, WLAN als Rückfall, Setup-Zugangspunkt mit
  Captive Portal, mDNS.
- **Uhr:** Zeit per NTP, ein DS3231-Modul am I²C-Bus, das sie ohne Netz weiterführt und dessen
  Gang nachgestellt wird, Zeitzonen mit Sommerzeit.
- **Webserver:** HTTP-API mit Anmeldung (Admin-Passwort, API-Schlüssel zum Lesen, zum Steuern oder
  für alles, Engineering-Bereich), WebSocket, die Seiten Wartung, Einrichtung und Anmeldung mit
  ihren Übersetzungen und der gemeinsamen Gestaltung aus dem Brand-Repository.
- **Weboberfläche:** der Rahmen für die Seiten eines Geräts: Kopf mit Menü und Umschalter zwischen
  Einfach und Profi, Meldungen, Dialoge, Sprachen, Live-Werte, dazu die Seiten für alles, was der
  Core macht: Einstellungen, Wartung mit Updates und Werksreset, Zugang zum Engineering-Bereich
  ([Weboberfläche](#weboberfläche)).
- **Updates über das Netz:** Hochladen, Release-Manifest mit stabilem und Beta-Kanal,
  Rückfall, wenn ein neues Image nicht erreichbar wird.
- **MQTT** mit TLS, Einstellungen, RAM-Log, Ereignis-Hook, Status-LED, Taster,
  Versorgungsspannung.

Alles, was ein Gerät für sich tut (seine Hardware, seine API, seine Seiten der Weboberfläche),
bleibt im Geräte-Repository.

## Einbinden in ein Gerät

```sh
# im Geräte-Repository
git submodule add https://github.com/ssiergl/lgal-core.git components/lgal_core
```

Ein Gerät mit `git clone --recursive` klonen, in einem vorhandenen Checkout
`git submodule update --init`. Einen neueren Core übernehmen:
`git submodule update --remote components/lgal_core` und ein Commit im Geräte-Repository.

Das Gerät bringt mit:

| Was | Wo |
|---|---|
| `CONFIG_LGAL_DEVICE_TYPE` (z. B. `doser`): Hostname `lgal-<typ>-xxxx`, MQTT-Namensraum | `sdkconfig.defaults` |
| `CONFIG_LGAL_PRODUCT_NAME`: Name des mDNS-Dienstes, solange das Gerät keinen Namen hat | `sdkconfig.defaults` |
| `CONFIG_LGAL_LED_ACTIVE_NAME` (z. B. `dosing`): Name des LED-Zustands in der API, solange das Gerät arbeitet, standardmäßig `active` | `sdkconfig.defaults` |
| `CONFIG_LGAL_OTA_SOURCE`, `CONFIG_LGAL_OTA_SOURCE_BETA`: Release-Manifeste | `sdkconfig.defaults` |
| `LGAL_BOARD_ID`, `LGAL_BOARD_MODEL`: Compile-Definitionen der Platine | `CMakeLists.txt` des Projekts |
| `CONFIG_LGAL_WEB_UI_DIR` (z. B. `components/webui/www`): Ordner seiner [Weboberfläche](#weboberfläche); ohne eine ist die Wartungsseite die Startseite | `sdkconfig.defaults` |
| Das [Brand-Repository](https://github.com/ssiergl/lgal-brand) als Submodul `brand/` (oder `LGAL_BRAND_DIR`) | Geräte-Repository |
| Hooks: OTA-Wächter und -Sperre, Neustart und Werksreset, Links und Infos der Wartungsseite, eigene Texte (`sysapi::add_i18n`) | Anwendungscode |

Die Header in `include/lgal/` beschreiben die einzelnen Module. Die Pins, die auf allen Platinen
der Reihe gleich sind, stehen in `lgal/base_pins.h`, das Gerät nennt nur die seiner eigenen Teile.
ESP-IDF 6.1 oder neuer; die verwalteten Komponenten stehen in `idf_component.yml`. Ein minimales
Gerät, das alles nutzt, liegt in `tests/firmware/`: Seine `sdkconfig.defaults` nennt die
ESP-IDF-Optionen, die der Core braucht, seine `main.cpp` startet jedes Modul und setzt jeden Hook.

## Weboberfläche

Die Weboberfläche läuft im Browser ohne Bauschritt: JavaScript-Module mit
[Preact](https://preactjs.com) und [htm](https://github.com/developit/htm). `www/index.html` und
`www/ui/` sind für jedes Gerät gleich, der Ordner in `CONFIG_LGAL_WEB_UI_DIR` enthält, was das Gerät
ergänzt:

| Datei des Geräts | Was |
|---|---|
| `app.js` | startet die Weboberfläche mit den Seiten des Geräts |
| `style.css` | seine Gestaltung, nach der des Core |
| `lang/<code>.json` | die Übersetzungen seiner Texte |
| jede andere | seine Module, ausgeliefert unter `/ui/` |

`app.js` übergibt dem Rahmen die Seiten, `lib/device.js` nennt alles, was ein Gerät vorgeben kann.
Ein Modul des Core wird als `lgal/…` eingebunden:

```js
import { startApp } from 'lgal/app.js';
import { html } from 'lgal/lib/html.js';
import { add, t } from 'lgal/lib/i18n.js';

add({ en: { 'nav.history': 'History', 'tank.title': 'Tank {n}' } });

startApp({
  name: 'LGAL Example',  // im Kopf, solange das Gerät keinen Namen hat
  pages: {
    home: { icon: 'M4 4h16v16H4z', view: () => html`<h1>${t('tank.title', { n: 1 })}</h1>` },
    history: { icon: 'M4 20h16', view: () => html`<h1>${t('nav.history')}</h1>` },
  },
});
```

- **Texte:** Englisch steht im Code, die anderen Sprachen mit denselben Schlüsseln in
  `lang/<code>.json`. Ein Gerät ersetzt einen Text des Core, indem es einen mit demselben Schlüssel
  ergänzt, zum Beispiel um in einer Meldung zu sagen, was es gerade nicht mehr tut.
- **Einstellungen:** Die Seite hat die Karten des Core (Darstellung, Uhrzeit, Status-LED, Anmeldung,
  Netzwerk, MQTT, API-Schlüssel, Gerätename). `settings` ist eine Komponente mit den Karten des
  Geräts, `topics` nennt seine MQTT-Topics. Die Status-LED nennt den Zustand des arbeitenden Geräts
  `led.s.active` und `led.n.active`, diese Texte sind zum Ersetzen da.
- **Wartung und Engineering:** `busy` sagt den Update-Karten, wann das Gerät arbeitet. `engineering`
  ist eine Komponente mit den Abschnitten der Engineering-Seite, die der Core zeigt, sobald der
  Bereich freigeschaltet ist.
- **Daten:** `lib/store.js` hält, was mehrere Seiten zeigen, und lädt es von selbst neu. Das Gerät
  ergänzt seine Daten mit `addData()` und bekommt die Live-Werte über `onLive()` aus `lib/api.js`.
- **Adressen** sind relativ (`api/v1/…`, `ui/…`), damit die Weboberfläche auch hinter einem
  Proxy-Pfad läuft, wie in Home Assistant.
- **Skripte** laufen nur aus den Dateien der Firmware (Content Security Policy): Attribute mit Code
  (`onclick="…"`) und Skripte anderer Seiten funktionieren nicht.

`tests/firmware/www/` ist die kleinste Weboberfläche.

## Werkzeuge

Die Werkzeuge in `tools/` arbeiten für das Geräte-Repository, in dem der Core ausgecheckt ist. Was
sich von Gerät zu Gerät unterscheidet, lesen sie aus dessen Dateien: `CMakeLists.txt`,
`sdkconfig.defaults`, `version.txt`, `boards/` und `variants/`.

| Werkzeug | Was es macht |
|---|---|
| `provision.py` | schreibt nach dem ersten Flashen über USB das Gerätegeheimnis und die Version der Platine in die Werkspartition und gibt die Werte für den Aufkleber aus; ein Gerät kann eigene Zahlen ergänzen (Klasse `Value`) |
| `ap_password.py` | berechnet die Werte für den Aufkleber noch einmal aus der MAC-Adresse |
| `ota_upload.py` | installiert einen Build über das Netz |
| `release.sh` | baut die Release-Dateien jeder Platine und Modulvariante nach `dist/`, mit dem Update-Manifest (`make_manifest.py`) und der SBOM jedes Builds (`sbom.py`) |
| `release_notes.py`, `channel_manifest.py` | der Text eines GitHub-Releases aus `CHANGELOG.md` und den Commits, das Manifest des Beta-Kanals |
| `check_image_size.py` | schlägt fehl, wenn ein Image seinen OTA-Bereich über eine Grenze hinaus füllt |
| `pack_web.py` | packt Dateien der Webseiten für die Firmware, der Bau ruft es auf |
| `csp.py` | schreibt die Content Security Policy der Seiten, der Bau ruft es auf |
| `check_translations.py` | vergleicht die Übersetzungen der Weboberfläche mit den englischen Texten, die des Core und die des Geräts |
| `third_party_notices.py` | schreibt `THIRD-PARTY-NOTICES.txt` aus den Lizenzdateien aller Teile der Firmware |

## Tests

| Was | Aufruf |
|---|---|
| Host-Tests der Teile ohne ESP-IDF-Aufrufe: JSON, Anmeldung, Query-Parameter, Netzwerk- und MQTT-Einstellungen, DNS-Antworten, Namen, WebSocket, OTA-Manifest, Zeitzonen, Uhrenmodul, Versorgungsspannung, Zufallsquelle | `tests/host/run.sh` (`SAN=1`: mit AddressSanitizer und UndefinedBehaviorSanitizer) |
| Fuzzer der Parser, die Eingaben von außerhalb des Geräts sehen | `tests/fuzz/run.sh [Runden] [Seed]` |
| Statische Analyse | `tests/lint/cppcheck.sh`, für die Weboberfläche ESLint (`tests/lint/eslint.config.js`) und `python3 tools/check_translations.py` |
| Die Werkzeuge, an einem ausgedachten Geräte-Repository | `python3 -m pytest tests/tools` |
| Build-Prüfung des minimalen Geräts (der Ordner des Core muss `lgal_core` heißen) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<Checkout von lgal-brand> build` |

Das CI führt alles bei jedem Push und Pull Request aus, jeden Job unter Debian
(`.github/workflows/ci.yml`). Für die Geräte: Ihr Fuzzer baut auf der Engine in
`tests/fuzz/fuzz.h` auf, ihr CI installiert ESP-IDF mit `.github/actions/esp-idf` und prüft ihre
Weboberfläche mit den ESLint-Regeln des Core.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Das Logo gehört zum Brand-Repository und fällt
nicht unter diese Lizenz.
