// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The smallest web UI of a device: one page in the frame of the core (README.md, "Web UI"), with a
// live value of the device and a message that changes it.
import { startApp } from 'lgal/app.js';
import { liveCall, onLive } from 'lgal/lib/api.js';
import { html } from 'lgal/lib/html.js';
import { add, t } from 'lgal/lib/i18n.js';
import { emit, state, useStore } from 'lgal/lib/store.js';
import { Toggle, useMsg } from 'lgal/lib/ui.js';

add({
  en: { 'home.model': 'Model', 'home.busy': 'At work', 'err.busy': 'The device is busy' },
});

onLive('status', m => { state.busy = m.busy; emit(); });

function Home() {
  const { info, busy, live } = useStore();
  const msg = useMsg();
  const work = on => liveCall({ type: 'busy', on }).then(msg.clear, msg.err);
  return html`<div class="page-head"><h1>${t('nav.home')}</h1></div>
    <section class="card">
      <dl class="stats"><dt>${t('home.model')}</dt><dd>${info ? info.device.model : '…'}</dd></dl>
      <${Toggle} checked=${!!busy} disabled=${!live} onChange=${work}>${t('home.busy')}<//>
      ${msg.node}
    </section>`;
}

startApp({
  name: 'LGAL Test',
  pages: {
    home: { icon: 'M4 4h7v7H4zM13 4h7v4h-7zM13 10h7v10h-7zM4 13h7v7H4z', view: () => html`<${Home}/>` },
  },
  topics: { state: ['busy'], control: ['busy/set'] },
  busy: st => !!st.busy,
});
