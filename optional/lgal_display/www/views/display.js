// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Display (settings page): how bright it is while nobody uses it, by day and in the night mode. Only the
// firmware of a device with a display has this file, the core loads it there (www/ui/views/settings.js).
import { useEffect, useState } from 'preact/hooks';
import { api } from 'lgal/lib/api.js';
import { html } from 'lgal/lib/html.js';
import { addCore, errText, t } from 'lgal/lib/i18n.js';
import { SaveBar, Seg, useMsg } from 'lgal/lib/ui.js';
import { NightFields, nightError, nightOf } from 'lgal/views/led.js';

addCore({
  en: {
    'dp.title': 'Display', 'dp.day': 'Brightness',
    'dp.day.hint': 'While nobody uses it. A press of a button or an alarm makes it fully bright. The darker it is, the longer it lasts.',
    'dp.night.hint': 'Dims the display further at night, or switches it off. A press of a button or an alarm makes it bright.',
    'dp.bright': 'Display at night', 'dp.saved': 'Display saved.',
  },
});

const kDay = [10, 25, 50, 75, 100], kNight = [0, 5, 10, 25];
const fieldKey = { brightness: 'dp.day', 'night.start': 'led.from', 'night.end': 'led.to', 'night.brightness': 'dp.bright' };
const draftOf = j => ({ day: j.brightness, ...nightOf(j.night) });
const bodyOf = d => ({ brightness: d.day, night: nightOf(d) });

export function DisplayCard() {
  const [saved, setSaved] = useState(null);
  const [d, setDraft] = useState(null);
  const [busy, setBusy] = useState(false);
  const msg = useMsg();
  const take = j => { setSaved(j); setDraft(draftOf(j)); };
  useEffect(() => { api('GET', 'api/v1/system/display').then(take).catch(e => setSaved({ error: e })); }, []);

  const head = html`<h2>${t('dp.title')}</h2>`;
  if (!saved) return html`<section class="card">${head}<p class="mut">…</p></section>`;
  if (saved.error) return html`<section class="card">${head}<p class="msg err">${errText(saved.error)}</p></section>`;

  const set = patch => setDraft(prev => ({ ...prev, ...patch }));
  const dirty = JSON.stringify(bodyOf(d)) !== JSON.stringify(bodyOf(draftOf(saved)));
  const days = kDay.includes(d.day) ? kDay : [...kDay, d.day].sort((a, b) => a - b);
  const submit = e => {
    e.preventDefault();
    if (d.enabled && d.start === d.end) { msg.err(t('led.same')); return; }
    setBusy(true);
    api('PUT', 'api/v1/system/display', bodyOf(d))
      .then(j => { take(j); msg.ok(t('dp.saved')); })
      .catch(err => msg.err(nightError(err, fieldKey)))
      .finally(() => setBusy(false));
  };
  return html`<form class="card" novalidate onSubmit=${submit}>
    ${head}
    <div class="field"><span class="lbl">${t('dp.day')}</span>
      <${Seg} value=${d.day} onChange=${v => set({ day: v })} options=${days.map(b => [b, b + ' %'])}/>
      <p class="small mut">${t('dp.day.hint')}</p></div>
    <${NightFields} d=${d} set=${set} hint=${t('dp.night.hint')} bright=${t('dp.bright')} levels=${kNight}/>
    <${SaveBar} busy=${busy} dirty=${dirty} onDiscard=${() => { setDraft(draftOf(saved)); msg.clear(); }}/>
    ${msg.node}
  </form>`;
}
