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
  Captive Portal, mDNS, Zeit per NTP.
- **Webserver:** HTTP-API mit Anmeldung (Admin-Passwort, API-Schlüssel, Engineering-Bereich),
  WebSocket, die Seiten Wartung, Einrichtung und Anmeldung mit ihren Übersetzungen.
- **Updates über das Netz:** Hochladen, Release-Manifest mit stabilem und Beta-Kanal,
  Rückfall, wenn ein neues Image nicht erreichbar wird.
- **MQTT** mit TLS, Einstellungen, RAM-Log, Ereignis-Hook, Status-LED und Taster.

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

Die Header in `include/lgal/` beschreiben die einzelnen Module. ESP-IDF 6.1 oder neuer; die
verwalteten Komponenten stehen in `idf_component.yml`. Ein minimales Gerät, das alles nutzt,
liegt in `tests/firmware/`: Seine `sdkconfig.defaults` nennt die ESP-IDF-Optionen, die der
Core braucht, seine `main.cpp` startet jedes Modul und setzt jeden Hook.

## Tests

| Was | Aufruf |
|---|---|
| Host-Tests der Teile ohne ESP-IDF-Aufrufe: JSON, Anmeldung, Query-Parameter, Netzwerk- und MQTT-Einstellungen, DNS-Antworten, Namen, WebSocket, OTA-Manifest, Zufallsquelle | `tests/host/run.sh` (`SAN=1`: mit AddressSanitizer und UndefinedBehaviorSanitizer) |
| Fuzzer der Parser, die Eingaben von außerhalb des Geräts sehen | `tests/fuzz/run.sh [Runden] [Seed]` |
| Statische Analyse | `tests/lint/cppcheck.sh` |
| Build-Prüfung des minimalen Geräts (der Ordner des Core muss `lgal_core` heißen) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<Checkout von lgal-brand> build` |

Das CI führt alles bei jedem Push und Pull Request aus, jeden Job unter Debian
(`.github/workflows/ci.yml`). Für die Geräte: Ihr Fuzzer baut auf der Engine in
`tests/fuzz/fuzz.h` auf, ihr CI installiert ESP-IDF mit `.github/actions/esp-idf`.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Das Logo gehört zum Brand-Repository und fällt
nicht unter diese Lizenz.
