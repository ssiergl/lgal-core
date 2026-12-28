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
- **Webserver:** HTTP-API mit Anmeldung (Admin-Passwort, API-Schlüssel, Engineering-Bereich),
  WebSocket, die Seiten Wartung, Einrichtung und Anmeldung mit ihren Übersetzungen und der
  gemeinsamen Gestaltung aus dem Brand-Repository.
- **Updates über das Netz:** Hochladen, Release-Manifest mit stabilem und Beta-Kanal,
  Rückfall, wenn ein neues Image nicht erreichbar wird.
- **MQTT** mit TLS, Einstellungen, RAM-Log, Ereignis-Hook, Status-LED, Taster,
  Versorgungsspannung.

Alles, was ein Gerät für sich tut (seine Hardware, seine API, seine Weboberfläche), bleibt im
Geräte-Repository.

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
| Das [Brand-Repository](https://github.com/ssiergl/lgal-brand) als Submodul `brand/` (oder `LGAL_BRAND_DIR`) | Geräte-Repository |
| Hooks: OTA-Wächter und -Sperre, Startseite, Links und Infos der Wartungsseite, eigene Texte (`sysapi::add_i18n`) | Anwendungscode |

Die Header in `include/lgal/` beschreiben die einzelnen Module. Die Pins, die auf allen Platinen
der Reihe gleich sind, stehen in `lgal/base_pins.h`, das Gerät nennt nur die seiner eigenen Teile.
ESP-IDF 6.1 oder neuer; die verwalteten Komponenten stehen in `idf_component.yml`. Ein minimales
Gerät, das alles nutzt, liegt in `tests/firmware/`: Seine `sdkconfig.defaults` nennt die
ESP-IDF-Optionen, die der Core braucht, seine `main.cpp` startet jedes Modul und setzt jeden Hook.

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
| `third_party_notices.py` | schreibt `THIRD-PARTY-NOTICES.txt` aus den Lizenzdateien aller Teile der Firmware |

## Tests

| Was | Aufruf |
|---|---|
| Host-Tests der Teile ohne ESP-IDF-Aufrufe: JSON, Anmeldung, Query-Parameter, Netzwerk- und MQTT-Einstellungen, DNS-Antworten, Namen, WebSocket, OTA-Manifest, Zeitzonen, Uhrenmodul, Versorgungsspannung, Zufallsquelle | `tests/host/run.sh` (`SAN=1`: mit AddressSanitizer und UndefinedBehaviorSanitizer) |
| Fuzzer der Parser, die Eingaben von außerhalb des Geräts sehen | `tests/fuzz/run.sh [Runden] [Seed]` |
| Statische Analyse | `tests/lint/cppcheck.sh` |
| Die Werkzeuge, an einem ausgedachten Geräte-Repository | `python3 -m pytest tests/tools` |
| Build-Prüfung des minimalen Geräts (der Ordner des Core muss `lgal_core` heißen) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<Checkout von lgal-brand> build` |

Das CI führt alles bei jedem Push und Pull Request aus, jeden Job unter Debian
(`.github/workflows/ci.yml`). Für die Geräte: Ihr Fuzzer baut auf der Engine in
`tests/fuzz/fuzz.h` auf, ihr CI installiert ESP-IDF mit `.github/actions/esp-idf`.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Das Logo gehört zum Brand-Repository und fällt
nicht unter diese Lizenz.
