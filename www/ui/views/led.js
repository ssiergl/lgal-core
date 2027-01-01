// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Status LED (settings page): what the LED shows right now, what the colours
// mean, and the night mode that dims the idle light in a time window. The
// display (display.js) has the same night mode.
import { useEffect, useState } from 'preact/hooks';
import { api, every } from '../lib/api.js';
import { html } from '../lib/html.js';
import { addCore, errText, t } from '../lib/i18n.js';
import { SaveBar, Seg, useMsg } from '../lib/ui.js';

addCore({
  en: {
    'led.title': 'Status LED', 'led.now': 'Now', 'led.legend': 'What the colours mean',
    'led.s.critical': 'Red, fast blinking – alarm',
    'led.s.ota': 'White, fast blinking – firmware update running',
    'led.s.service': 'Magenta pulsing – service work',
    'led.s.active': 'Blue pulsing – the device is at work',
    'led.s.setup_ap': 'White, slow pulsing – setup Wi-Fi is on',
    'led.s.warning': 'Yellow, slow blinking – warning, e.g. no network or no valid time',
    'led.s.idle': 'Green – ready, connected by LAN or Wi-Fi',
    'led.s.boot': 'White fading in – starting', 'led.s.button_ap': 'White – button held 3 s', 'led.s.button_reset': 'Red – button held 10 s',
    'led.s.off': 'Off',
    'led.n.critical': 'Red blinking – alarm', 'led.n.ota': 'White blinking – update', 'led.n.service': 'Magenta – service work',
    'led.n.active': 'Blue – at work', 'led.n.setup_ap': 'White pulsing – setup Wi-Fi', 'led.n.warning': 'Yellow blinking – warning',
    'led.n.idle_lan': 'Green – ready (LAN)', 'led.n.idle_wlan': 'Green – ready (Wi-Fi)', 'led.n.boot': 'White – starting',
    'led.n.button_ap': 'White – button held', 'led.n.button_reset': 'Red – button held', 'led.n.off': 'Off',
    'led.why': 'The overview shows what it is about.',
    'led.dimmed': 'dimmed by the night mode', 'led.dark': 'switched off by the night mode',
    'led.night': 'Night mode', 'led.night.hint': 'Dims or switches off the green ready light at night. All other signals stay fully visible.',
    'led.night.on': 'On', 'led.night.off': 'Off', 'led.from': 'From', 'led.to': 'To', 'led.bright': 'Ready light at night',
    'led.b.0': 'Off', 'led.saved': 'Status LED saved.', 'led.same': 'Start and end must differ.',
    'led.field': 'Please check: {f}',
  },
});

// LAN and Wi-Fi share the green ready light: one line in the legend
const kLegend = ['critical', 'ota', 'service', 'active', 'setup_ap', 'warning', 'idle'];
const kColor = {
  critical: '#ff3b30', ota: '#ffffff', service: '#e040fb', active: '#2f6bff', setup_ap: '#ffffff', warning: '#ffcc00',
  idle: '#22c55e', idle_lan: '#22c55e', idle_wlan: '#22c55e', boot: '#ffffff', button_ap: '#ffffff', button_reset: '#ff3b30',
  off: 'transparent',
};
// The state of the device at work has the name the device gives it (CONFIG_LGAL_LED_ACTIVE_NAME), '' without one
const stateOf = s => (s in kColor ? s : 'active');
const kLevels = [0, 10, 25, 50];
const fieldKey = { 'night.start': 'led.from', 'night.end': 'led.to', 'night.brightness': 'led.bright' };

const draftOf = l => ({ ...l.night });
export const nightOf = d => ({ enabled: d.enabled, start: d.start, end: d.end, brightness: d.brightness });
const bodyOf = d => ({ night: nightOf(d) });

function Dot({ s }) {
  return html`<i class=${'led-dot' + (s === 'off' ? ' off' : '')} style=${{ '--c': kColor[s] }}></i>`;
}

// Fields of a night mode: d has its values, set(patch) changes them
export function NightFields({ d, set, hint, bright, levels }) {
  const all = levels.includes(d.brightness) ? levels : [...levels, d.brightness].sort((a, b) => a - b);
  return html`<div class="field"><span class="lbl">${t('led.night')}</span>
      <${Seg} value=${d.enabled} onChange=${v => set({ enabled: v })} options=${[[false, t('led.night.off')], [true, t('led.night.on')]]}/>
      <p class="small mut">${hint}</p></div>
    ${d.enabled && html`<div class="row led-times">
        <label class="field">${t('led.from')}<input type="time" step="60" value=${d.start} onInput=${e => set({ start: e.target.value })}/></label>
        <label class="field">${t('led.to')}<input type="time" step="60" value=${d.end} onInput=${e => set({ end: e.target.value })}/></label>
      </div>
      <div class="field"><span class="lbl">${bright}</span>
        <${Seg} value=${d.brightness} onChange=${v => set({ brightness: v })}
          options=${all.map(b => [b, b === 0 ? t('led.b.0') : b + ' %'])}/></div>`}`;
}

// What is wrong with it, from the answer to a PUT; names: field of the answer -> text key
export const nightError = (e, names) => {
  const f = e.code === 'invalid_param' && e.body && e.body.error && e.body.error.field;
  return f && names[f] ? t('led.field', { f: t(names[f]) }) : errText(e);
};

export function LedCard() {
  const [L, setL] = useState(null);
  const [d, setDraft] = useState(null);
  const [busy, setBusy] = useState(false);
  const msg = useMsg();
  const take = (j, reset) => { setL(j); if (reset) setDraft(draftOf(j)); };
  useEffect(() => {
    let first = true;
    return every(5000, () => api('GET', 'api/v1/system/led').then(j => { take(j, first); first = false; })
      .catch(e => { if (first) setL({ error: e }); }));
  }, []);

  const head = html`<h2>${t('led.title')}</h2>`;
  if (!L) return html`<section class="card">${head}<p class="mut">…</p></section>`;
  if (L.error) return html`<section class="card">${head}<p class="msg err">${errText(L.error)}</p></section>`;

  const set = patch => setDraft(prev => ({ ...prev, ...patch }));
  const dirty = JSON.stringify(bodyOf(d)) !== JSON.stringify(bodyOf(draftOf(L)));
  const shown = stateOf(L.shown);
  const idle = shown === 'idle_lan' || shown === 'idle_wlan';
  const dim = idle && L.idle_brightness < 100 ? (L.idle_brightness === 0 ? t('led.dark') : t('led.dimmed')) : '';
  const submit = e => {
    e.preventDefault();
    if (d.enabled && d.start === d.end) { msg.err(t('led.same')); return; }
    setBusy(true);
    api('PUT', 'api/v1/system/led', bodyOf(d))
      .then(j => { take(j, true); msg.ok(t('led.saved')); })
      .catch(e => msg.err(nightError(e, fieldKey)))
      .finally(() => setBusy(false));
  };

  return html`<form class="card" novalidate onSubmit=${submit}>
    ${head}
    <p class="led-now"><${Dot} s=${shown}/><span><span class="mut">${t('led.now')}:</span> ${t('led.n.' + shown)}${dim && html` <span class="mut">(${dim})</span>`}
      ${(shown === 'critical' || shown === 'warning') && html`<br/><span class="small mut">${t('led.why')}</span>`}</span></p>
    <details class="led-legend"><summary class="small">${t('led.legend')}</summary>
      <ul>${kLegend.filter(s => s !== 'active' || L.active_name).map(s => html`<li><${Dot} s=${s}/><span class="small">${t('led.s.' + s)}</span></li>`)}</ul>
    </details>
    <${NightFields} d=${d} set=${set} hint=${t('led.night.hint')} bright=${t('led.bright')} levels=${kLevels}/>
    <${SaveBar} busy=${busy} dirty=${dirty} onDiscard=${() => { setDraft(draftOf(L)); msg.clear(); }}/>
    ${msg.node}
  </form>`;
}
