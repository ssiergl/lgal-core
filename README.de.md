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
- **MQTT** mit TLS und darüber [Home Assistant](#home-assistant): Jedes Gerät meldet sich dort selbst
  mit seinen Entitäten an.
- Einstellungen, RAM-Log, Ereignis-Hook, Status-LED, Taster, Versorgungsspannung.
- **Display** mit zwei Tastern, für die Geräte, die eines haben: Helligkeit, ein Nachtmodus und die Bilder,
  die jedes solche Gerät braucht. Ein Gerät ohne Display baut es gar nicht erst ([Display](#display)).
- **Start:** die Schritte, die jedes Gerät geht, in der Reihenfolge, in der das Gerät sie aufruft.
  Nach drei Abstürzen hintereinander startet es ohne Netz und macht mit seiner Arbeit weiter
  ([Start](#start)).
- **Bau:** die ESP-IDF-Einstellungen aller Geräte und die Wahl von Platine und Modulvariante
  ([Bauen](#bauen)). Auch die Schritte der CI und eines Releases liegen hier
  ([CI und Releases](#ci-und-releases)).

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
| `CONFIG_LGAL_DEVICE_KINDS` (z. B. `ph=pH,ec=EC`), nur wenn aus derselben Platine und Firmware mehrere Geräte entstehen: Der Hostname ist dann `lgal-<typ>-<art>-xxxx`, der Modellname `LGAL Meter pH`. `tools/provision.py --kind` hinterlegt, welches ein Gerät ist, und ändert es später | `sdkconfig.defaults` |
| `CONFIG_LGAL_PRODUCT_NAME`: Name des mDNS-Dienstes, solange das Gerät keinen Namen hat | `sdkconfig.defaults` |
| `CONFIG_LGAL_LED_ACTIVE_NAME` (z. B. `dosing`): Name des LED-Zustands in der API, solange das Gerät arbeitet, standardmäßig `active`, leer bei einem Gerät ohne diesen Zustand | `sdkconfig.defaults` |
| `CONFIG_LGAL_OTA_SOURCE`, `CONFIG_LGAL_OTA_SOURCE_BETA`: Release-Manifeste | `sdkconfig.defaults` |
| Die Platinen mit Modellname und Pins, die Modulvarianten, die Partitionstabelle ([Bauen](#bauen)) | `boards/`, `variants/`, `partitions.csv` |
| `LGAL_OPTIONAL`: Teile des Core, die nicht jedes Gerät hat, bisher das [Display](#display) | `CMakeLists.txt` |
| `CONFIG_LGAL_WEB_UI_DIR` (z. B. `components/webui/www`): Ordner seiner [Weboberfläche](#weboberfläche); ohne eine ist die Wartungsseite die Startseite | `sdkconfig.defaults` |
| Das [Brand-Repository](https://github.com/ssiergl/lgal-brand) als Submodul `brand/` (oder `LGAL_BRAND_DIR`) | Geräte-Repository |
| Hooks: OTA-Wächter und -Sperre, Neustart und Werksreset, Links und Infos der Wartungsseite, eigene Texte (`sysapi::add_i18n`), eigene Entitäten, Topics und Befehle für [Home Assistant](#home-assistant) | Anwendungscode |

Die Header in `include/lgal/` beschreiben die einzelnen Module. Die Pins, die auf allen Platinen
der Reihe gleich sind, stehen in `lgal/base_pins.h`, das Gerät nennt nur die seiner eigenen Teile.
ESP-IDF 6.1 oder neuer; die verwalteten Komponenten stehen in `idf_component.yml`. Ein minimales
Gerät, das alles nutzt, liegt in `tests/firmware/`: Seine `main.cpp` startet jedes Modul und setzt
jeden Hook.

## Bauen

`cmake/device.cmake` richtet den Bau bei jedem Gerät gleich ein. Die `CMakeLists.txt` des Geräts
bindet die Datei vor der von ESP-IDF ein, denn die liest die Einstellungen sofort:

```cmake
cmake_minimum_required(VERSION 3.22)
set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")
include(components/lgal_core/cmake/device.cmake)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lgal_example)
```

- **Einstellungen:** Die `sdkconfig.defaults` des Core enthält, was alle Geräte gemeinsam haben: Flash
  und PSRAM, den Rückfall nach einem Update, Absturzbericht, Watchdogs, Stack-Prüfung, Netz und
  Webserver. Danach kommen die `sdkconfig.defaults` des Geräts und die Datei der Modulvariante; was
  später kommt, gilt. Der Chip (`CONFIG_IDF_TARGET="esp32s3"`) steht in der Datei des Geräts, dort
  sucht `idf.py` ihn.
- **Modulvariante** (Flash-Größe): `idf.py -B build-N8R8 -DVARIANT=N8R8 build` nimmt
  `variants/N8R8.defaults` dazu, die Flash-Größe und Partitionstabelle nennt. Ohne `VARIANT` wird für
  16 MB Flash und `partitions.csv` gebaut.
- **Platine:** `idf.py -DBOARD=x1v1 build` liest `boards/x1v1.cmake`. Sie setzt `LGAL_BOARD_MODEL`, den
  Modellnamen, und `LGAL_BOARD_HEADER`, den Header mit den Pins des Geräts
  (`#include LGAL_BOARD_HEADER`). Der Code bekommt beide und die Kennung der Platine als
  `LGAL_BOARD_ID`.
- **Partitionstabelle:** eine Datei jedes Geräts, denn ein Update über das Netz kann sie nicht ändern.
  Der Core braucht die Partitionen aus `tests/firmware/partitions.csv`.
- **Optionale Teile:** Jedes Gerät nutzt den ganzen Core, bis auf die Ordner in `optional/`. Ein Gerät, das
  einen davon braucht, nennt ihn vor dem `include()` in `LGAL_OPTIONAL`; die anderen bauen ihn nicht, laden
  die Komponenten nicht, die er braucht, und haben auch in ihrer Weboberfläche nichts davon. Seine
  Einstellungen kommen nach denen des Core.

## Start

`lgal/start.h` enthält die Schritte, die jedes Gerät vom Einschalten bis zu seiner Schleife geht. Das
Gerät ruft sie in seinem `app_main` auf und setzt seine eigenen dazwischen, so bleibt die Reihenfolge
dort lesbar:

```cpp
#include "lgal/start.h"

extern "C" void app_main(void) {
    outputs_off();                         // das Gerät: sicher, bevor irgendetwas anderes läuft
    lgal::start::basics();                 // Licht, Log, Einstellungen, Namen, Anmeldung
    lgal::start::Supply supply;
    supply.limits = {.missing_mv = 12000, .low_mv = 20000};
    supply.lost = outputs_off;             // die Versorgung fiel im Betrieb aus
    const bool powered = lgal::start::check_supply(supply);
    lgal::start::clock_module();
    if (powered) start_sensors();          // das Gerät
    lgal::start::network();
    lgal::start::time_sync();
    lgal::start::mqtt({.product = "LGAL Example"});  // Home Assistant, mit dem, was das Gerät dort ergänzt
    if (httpd_handle_t server = lgal::start::web_server()) register_api(server);  // das Gerät
    lgal::start::confirm_update(works);    // eine neue Firmware zählt erst, wenn works() wahr ist
    lgal::start::watch_button();
    lgal::start::ready();
    for (;;) {
        lgal::start::poll(busy());         // Versorgung und Notbetrieb
        lgal::start::status_light(alarm(), warning());
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
```

Ein Teil, der nicht startet, fehlt nur, das Gerät macht ohne ihn weiter: LAN oder WLAN, das
Uhrenmodul, der Webserver. **Notbetrieb:** Stürzt ein Gerät dreimal hintereinander ab, jeweils weniger
als 10 Minuten nach dem Start, startet es ohne das Netz und alles, was dazugehört (LAN, WLAN,
Webserver, MQTT, Updates), denn dort kann am meisten schiefgehen. Es macht mit seiner Arbeit weiter,
das Licht blinkt rot. Nach einer Stunde, sobald das Gerät nichts zu tun hat, startet es mit dem Netz
neu; ein weiterer Absturz führt sofort zurück. Drei Abstürze auch ohne Netz heißen, dass es nicht
daran liegt, dann startet es wieder mit ihm. Stromlos machen oder den Taster 3 Sekunden halten beendet
den Notbetrieb sofort. Ein Gerät, das noch nicht eingerichtet ist, geht nie hinein
(`lgal/emergency.h`).

## Home Assistant

Sobald in den Einstellungen ein MQTT-Broker steht, schickt ein Gerät seine Zustände dorthin und meldet
sich in Home Assistant an (MQTT Discovery). `lgal/ha.h` macht, was dabei bei allen gleich ist: die
Entitäten Alarm, Warnung, Versorgungsspannung und Update der Firmware mit ihren Topics, den Befehl, der
ein Update installiert, und wann welche Nachricht fällig ist. Das Gerät ergänzt seine eigenen:

```cpp
#include "lgal/ha.h"
using namespace lgal;

void add_entities(ha::Entities& e) {
    if (Json* j = e.add("level", "sensor"))
        j->kv("name", "Water level").kv("state_topic", e.topic("tank/level")).kv("unit_of_measurement", "cm").end();
    // nur solange das Steuern über MQTT erlaubt ist; sonst entfernt Home Assistant den Knopf
    if (Json* j = e.add("refill", "button", e.info().control))
        j->kv("name", "Refill").kv("command_topic", e.topic("tank/refill/set")).end();
}

bool put_topics(ha::Topics& t) {
    t.put("tank/level", std::to_string(level_cm()));  // geht nur hinaus, wenn es sich ändert, und alle 5 Minuten
    return false;                                     // gerade nichts weiter zu senden
}

bool run_command(std::string_view topic, std::string_view payload) {
    if (topic != "tank/refill/set" || payload != "PRESS") return false;  // steht im Log als nicht beachtet
    refill();
    return true;
}
```

Es übergibt sie beim [Start](#start): `start::mqtt({.product = "LGAL Example", .entities = add_entities,
.topics = put_topics, .commands = {"tank/refill/set"}, .command = run_command})`. Alarm und Warnung kommen
aus `start::status_light()`, Home Assistant sagt also dasselbe wie das Licht.

## Display

Für Geräte mit einem Display mit ST7796S (480 × 320) an einem eigenen SPI-Bus und zwei Tastern darunter,
gezeichnet mit [LVGL](https://lvgl.io). Das Gerät schaltet es in seiner `CMakeLists.txt` ein:

```cmake
set(LGAL_OPTIONAL lgal_display)
include(components/lgal_core/cmake/device.cmake)
```

Was das Display zeigt, bestimmt das Gerät. Ein Task ruft es regelmäßig auf, mit den beiden Tastern:

```cpp
#include "lgal/display/display.h"

namespace ui = lgal::display;

class Tank : public ui::Show {
public:
    explicit Tank(lv_obj_t* screen) : frame_(screen, {}), info_(frame_) { frame_.buttons({"Setup"}, {}); }

    void update(ui::Keys& keys, uint32_t now_ms) override {
        const ui::Device device = ui::this_device();
        frame_.state(ui::kOk, "All OK");
        frame_.corner(ui::corner(device).c_str());
        info_.update(device);
        if (keys.pressed() == ui::Key::Left) lgal::net::start_setup_ap(true);
        frame_.pressed(static_cast<int>(keys.down()), keys.progress());
    }
    bool alarm() const override { return false; }  // true: Es ist hell
    bool busy() const override { return false; }   // jemand arbeitet damit: Es bleibt hell

private:
    ui::Frame frame_;
    ui::Info info_;
};

ui::start(kPins, [](lv_obj_t* screen) -> std::unique_ptr<ui::Show> { return std::make_unique<Tank>(screen); });
ui::register_handlers(server);  // nach start::web_server()
```

- **Bilder:** `lgal/display/look.h` hat Farben, Schriften und den Rahmen mit dem Zustand oben und dem, was die
  beiden Taster tun, unten. `lgal/display/pictures.h` hat die Bilder jedes Geräts: den Start mit dem Logo, ein
  Menü, eine Tabelle, eine Meldung, was das Gerät über sich weiß, das Setup-WLAN und ein Update.
- **Taster:** gedrückt, oder 3 Sekunden gehalten für alles, was nicht aus Versehen passieren darf; der Rahmen
  zeigt, wie lange das noch dauert. Beide zusammen 5 Sekunden lang starten das Display neu, das macht es auch
  einmal am Tag von selbst.
- **Helligkeit:** anfangs 25 %, weil sein Licht altert, und voll für eine Minute nach einem Tastendruck, bei
  einem Alarm und solange jemand damit arbeitet. Nachts kann es dunkler sein oder aus, dann schaltet der erste
  Tastendruck es nur ein. Die Weboberfläche hat eine Karte dafür (`www/`, `GET/PUT /api/v1/system/display`).
- **Texte** haben die Sprache der Weboberfläche. Die des Geräts stehen in `lang/<code>.json` einer Komponente,
  Englisch in `en.json`. `lgal_display_texts("${COMPONENT_DIR}/lang" "tank" "tank_texts")` in ihrer
  `CMakeLists.txt` macht daraus `tank_texts.h` mit `text(Text::name)`. Bei einem Zeichen, das in keiner Schrift
  vorkommt, bricht der Bau ab.
- **Schriften:** [Inter](https://rsms.me/inter/) in fünf Größen, für Chinesisch
  [Noto Sans CJK](https://github.com/notofonts/noto-cjk). Von den chinesischen Zeichen gibt es nur die, die die
  Texte brauchen, sie stehen in `src/fonts/characters_zh.txt`. `tools/fonts.sh` macht die Schriften aus den
  Schriftdateien.
- **Am Rechner:** `host/` zeichnet dieselben Bilder ohne Gerät, für einen Mock und für Tests. Wie das geht, zeigt
  das [LGAL Meter](https://github.com/ssiergl/lgal-meter) in `tools/mock/display/` und `tests/display/`.

## Weboberfläche

Die Weboberfläche läuft im Browser ohne Bauschritt: JavaScript-Module mit
[Preact](https://preactjs.com) und [htm](https://github.com/developit/htm). `www/index.html` und
`www/ui/` sind für jedes Gerät gleich; ein optionaler Teil, den das Gerät nutzt, ergänzt sie um seine
Dateien und Texte (`optional/<Teil>/www/`). Der Ordner in `CONFIG_LGAL_WEB_UI_DIR` enthält, was das Gerät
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
- **Einstellungen:** Die Seite hat die Karten des Core (Darstellung, Uhrzeit, Status-LED, das Display
  eines Geräts, das eines hat, Anmeldung, Netzwerk, MQTT, API-Schlüssel, Gerätename). `settings` ist
  eine Komponente mit den Karten des Geräts, `topics` nennt die MQTT-Topics, die es ergänzt. Die
  Status-LED nennt den Zustand des arbeitenden Geräts `led.s.active` und `led.n.active`, diese Texte
  sind zum Ersetzen da. Ohne einen solchen Zustand (`CONFIG_LGAL_LED_ACTIVE_NAME` ist leer) fehlt er in
  der Erklärung der Farben.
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

### Seiten ohne Gerät

`tools/mock/server.py` spielt auf dem Rechner ein Gerät: Es liefert die Seiten direkt aus dem
Arbeitsverzeichnis, eine Änderung ist also nach dem Neuladen zu sehen, und beantwortet die API und den
WebSocket des Core aus dem Speicher. Name, Arten und Weboberfläche kommen aus den Dateien des
Geräte-Repositorys:

```sh
python3 components/lgal_core/tools/mock/server.py   # http://127.0.0.1:8767/
```

Ein Gerät mit eigener API ergänzt sie in einem Skript, das man dann statt dessen startet:

```python
class Tank(server.Device):
    def live(self):  # sein Teil der Statusnachricht
        return {"level_cm": 12}

    def route(self, h, method, path, q, body):
        if (method, path) != ("GET", "/api/v1/tank"):
            return False
        h.send(200, {"level_cm": 12})
        return True

server.serve(Tank())
```

`class Device` in `server.py` nennt alles, was ein Gerät ergänzen kann, `tests/firmware/mock.py` ist ein
vollständiges Beispiel. Umgebungsvariablen legen fest, in welchem Zustand es startet, zum Beispiel
`MOCK_FACTORY=1` für ein Gerät vor der Einrichtung.

## Werkzeuge

Die Werkzeuge in `tools/` arbeiten für das Geräte-Repository, in dem der Core ausgecheckt ist. Was
sich von Gerät zu Gerät unterscheidet, lesen sie aus dessen Dateien: `CMakeLists.txt`,
`sdkconfig.defaults`, `version.txt`, `boards/` und `variants/`.

| Werkzeug | Was es macht |
|---|---|
| `provision.py` | schreibt nach dem ersten Flashen über USB das Gerätegeheimnis, die Art des Geräts und die Version der Platine in die Werkspartition, oder später, um sie zu ändern, und gibt die Werte für den Aufkleber aus; ein Gerät kann eigene Zahlen ergänzen (Klasse `Value`) |
| `ap_password.py` | berechnet die Werte für den Aufkleber noch einmal aus der MAC-Adresse |
| `ota_upload.py` | installiert einen Build über das Netz |
| `release.sh` | baut die Release-Dateien jeder Platine und Modulvariante nach `dist/`, mit dem Update-Manifest (`make_manifest.py`) und der SBOM jedes Builds (`sbom.py`) |
| `publish_release.py` | veröffentlicht diese Dateien als GitHub-Release, mit einem Text aus `CHANGELOG.md` und den Commits (`release_notes.py`), und bringt den Beta-Kanal auf Stand (`channel_manifest.py`). Bleibt ein Lauf auf halbem Weg stehen, kann man ihn einfach noch einmal starten |
| `check_image_size.py` | schlägt fehl, wenn ein Image seinen OTA-Bereich über eine Grenze hinaus füllt |
| `mock/server.py` | spielt ein Gerät für seine Webseiten, siehe „Seiten ohne Gerät“ |
| `pack_web.py` | packt Dateien der Webseiten für die Firmware, der Bau ruft es auf |
| `csp.py` | schreibt die Content Security Policy der Seiten, der Bau ruft es auf |
| `check_translations.py` | vergleicht die Übersetzungen der Weboberfläche und eines Displays mit den englischen Texten, die des Core und die des Geräts |
| `third_party_notices.py` | schreibt `THIRD-PARTY-NOTICES.txt` aus den Lizenzdateien aller Teile der Firmware |

## Tests

| Was | Aufruf |
|---|---|
| Host-Tests der Teile ohne ESP-IDF-Aufrufe: JSON, Anmeldung, Query-Parameter, Netzwerk- und MQTT-Einstellungen, DNS-Antworten, Namen, WebSocket, OTA-Manifest, Zeitzonen, Uhrenmodul, Versorgungsspannung, Zufallsquelle, Notbetrieb, Taster und Helligkeit des Displays; der gemeinsame Start und Home Assistant mit Ersatz für die anderen Module | `tests/host/run.sh` (`SAN=1`: mit AddressSanitizer und UndefinedBehaviorSanitizer) |
| Fuzzer der Parser, die Eingaben von außerhalb des Geräts sehen | `tests/fuzz/run.sh [Runden] [Seed]` |
| Statische Analyse | `tests/lint/cppcheck.sh`, für die Weboberfläche ESLint (`tests/lint/eslint.config.js`) und `python3 tools/check_translations.py` |
| Die Werkzeuge, an einem ausgedachten Geräte-Repository; das nachgestellte Gerät und die Seiten gegen die Firmware | `python3 -m pytest tests/tools` |
| Die Seiten im Browser, mit dem nachgestellten Gerät: Chromium, WebKit (Safari, iPhone) und Firefox | Playwright, siehe `tests/e2e/playwright.config.js` |
| Build-Prüfung des minimalen Geräts (der Ordner des Core muss `lgal_core` heißen) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<Checkout von lgal-brand> build` |

Das CI führt alles bei jedem Push und Pull Request aus, jeden Job unter Debian
(`.github/workflows/ci.yml`).

Ein Gerät übernimmt, was der Core dafür hat, und prüft selbst nur noch, was es ergänzt:

- **Fuzzer:** Er baut auf der Engine in `tests/fuzz/fuzz.h` auf.
- **API:** `tests/tools/api_contract.py` vergleicht Firmware, Seiten und nachgestelltes Gerät, für den Core
  und für die API des Geräts. Jede Adresse, die die Seiten aufrufen, gibt es in der Firmware, und das
  nachgestellte Gerät beantwortet jede mit den Namen und den Rechten, die auch die Firmware hat. Wie ein
  Gerät diese Tests übernimmt, steht in der Datei.
- **Browser:** Die Seiten des Core werden hier geprüft, ein Gerät prüft seine eigenen auf dieselbe Weise.
  Seine `tests/e2e/playwright.config.js` nennt das Skript seines nachgestellten Geräts, die Tests liegen
  in `tests/e2e/specs/`, und eine `package.json` daneben sagt `"type": "module"`. Mit `fixtures.js` des
  Core bekommt jeder Test ein eigenes nachgestelltes Gerät, eingerichtet und angemeldet, und schlägt fehl,
  wenn die Seite einen Fehler meldet; `checks.js` prüft die Barrierefreiheit und ob alles auf ein Handy
  passt. Playwright wird einmal installiert, im Core; wie man es startet, steht in `config.js`.

```js
import { expect, open, test } from '../../../components/lgal_core/tests/e2e/fixtures.js';

test('the level is shown', async ({ page }) => {
  await open(page);
  await expect(page.getByText('12 cm')).toBeVisible();
});
```

## CI und Releases

Die Schritte der CI und eines Releases sind bei jedem Gerät gleich und kommen aus dem Core, als Actions
in `.github/actions/`. Die Workflows eines Geräts sagen, welche davon laufen und womit. Jeder Job läuft
in einem Debian-Container; der braucht git, um die Submodule auszuchecken:

```yaml
jobs:
  checks:
    runs-on: ubuntu-24.04
    container: debian:trixie
    steps:
      - name: Install git
        run: |
          apt-get update -qq
          DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends ca-certificates git
      - uses: actions/checkout@v7
        with:
          submodules: true
      - uses: ./components/lgal_core/.github/actions/checks
        with:
          python-tests: tests/tools
          web-ui: components/webui/www
```

| Action | Was sie macht |
|---|---|
| `host-tests` | führt `tests/host/run.sh` mit beiden Sanitizern aus und eine kurze Runde von `tests/fuzz/run.sh` |
| `checks` | führt `tests/lint/cppcheck.sh` aus; mit `python-tests` die Tests der Python-Werkzeuge in diesem Ordner; mit `web-ui` ESLint für diese Ordner und die Prüfung der Übersetzungen |
| `e2e` | führt die Browser-Tests der Weboberfläche in `tests/e2e` (Playwright) in Chromium, WebKit und Firefox aus |
| `firmware` | baut die Firmware für eine Platine (`board`) und eine Modulvariante (`variant`), prüft ihre Größe und schreibt ihre SBOM |
| `release-build` | baut die Dateien eines Releases für den gepushten Tag (`tools/release.sh`) |
| `release-publish` | veröffentlicht sie und bringt den Beta-Kanal auf Stand (`tools/publish_release.py`). Der Job braucht `contents: write` und einen Checkout mit `fetch-depth: 0` |
| `esp-idf` | installiert ESP-IDF; die Actions, die bauen, nutzen sie |

Die Workflows des [Doser](https://github.com/ssiergl/lgal-doser/tree/main/.github/workflows) nutzen
alle.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Das Logo gehört zum Brand-Repository und fällt
nicht unter diese Lizenz.
