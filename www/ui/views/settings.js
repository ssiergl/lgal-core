// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Settings: appearance, time, status LED, display (of the devices that have one), login, the cards of the
// device, network, MQTT, API keys (pro) and the device (name, pages).
import { useEffect, useState } from 'preact/hooks';
import { every } from '../lib/api.js';
import { device } from '../lib/device.js';
import { html } from '../lib/html.js';
import { addCore, languages, setLang, t, useLang } from '../lib/i18n.js';
import { setClock, setMode, setTheme, usePrefs } from '../lib/prefs.js';
import { useStore } from '../lib/store.js';
import { LangPicker } from '../lib/ui.js';
import { AccountCard, ApiCard } from './account.js';
import { DeviceCard } from './device.js';
import { LedCard } from './led.js';
import { MqttCard } from './mqtt.js';
import { NetworkCard } from './network.js';
import { TimeCard } from './time.js';

addCore({
  en: {
    'set.title': 'Settings', 'set.look': 'Appearance', 'set.lang': 'Language', 'set.theme': 'Theme', 'set.clock': 'Time format', 'clock.24': '24 hours', 'clock.12': '12 hours (AM/PM)',
    'theme.auto': 'Like the system', 'theme.dark': 'Dark', 'theme.light': 'Light',
    'set.mode': 'View', 'set.mode.hint': 'Simple shows what daily use needs. Pro adds details and the options of the network and MQTT. Settings made in Pro stay active in Simple. Stored in this browser.',
    'set.device': 'Device', 'set.setup': 'Setup wizard', 'set.maint': 'Maintenance and firmware update',
  },
});

// Only a device with a display has the file with this card (optional/lgal_display/www). It asks for it
// until the device answers, as the other cards do for their data; a browser may keep a failed import, so
// the next try needs another address.
let failed = 0;
function Display() {
  const [Card, setCard] = useState(null);
  useEffect(() => {
    const stop = every(3000, () => import('./display.js' + (failed ? '?' + failed : ''))
      .then(m => { stop(); setCard(() => m.DisplayCard); }, () => { failed++; }));
    return stop;
  }, []);
  return Card && html`<${Card}/>`;
}

export function SettingsView() {
  const lang = useLang();
  const prefs = usePrefs();
  const { info } = useStore();
  const pro = prefs.mode === 'pro';
  const seg = (value, options, set) => html`<div class="seg">${options.map(([v, label]) =>
    html`<button class=${value === v ? 'on' : ''} onClick=${() => set(v)}>${label}</button>`)}</div>`;
  return html`<div class="page-head"><h1>${t('set.title')}</h1></div>
    <div class="grid settings">
      <section class="card"><h2>${t('set.look')}</h2>
        <div class="field"><label>${t('set.lang')}</label><${LangPicker} value=${lang} options=${languages} onChange=${setLang} left/></div>
        <div class="field"><label>${t('set.theme')}</label>
          ${seg(prefs.theme, ['auto', 'dark', 'light'].map(v => [v, t('theme.' + v)]), setTheme)}</div>
        <div class="field"><label>${t('set.clock')}</label>
          ${seg(prefs.clock, ['24', '12'].map(v => [v, t('clock.' + v)]), setClock)}</div>
        <div class="field"><label>${t('set.mode')}</label>
          ${seg(prefs.mode, ['beginner', 'pro'].map(v => [v, t('mode.' + v)]), setMode)}
          <p class="mut small">${t('set.mode.hint')}</p></div>
      </section>
      <${TimeCard} pro=${pro}/>
      <${LedCard}/>
      ${info?.display && html`<${Display}/>`}
      <${AccountCard}/>
      ${device.settings && html`<${device.settings} pro=${pro}/>`}
      <${NetworkCard} pro=${pro}/>
      <${MqttCard} pro=${pro}/>
      ${pro && html`<${ApiCard}/>`}
      <${DeviceCard} pro=${pro}/>
    </div>`;
}
