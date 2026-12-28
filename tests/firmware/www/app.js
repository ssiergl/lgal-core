// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The smallest web UI of a device: one page in the frame of the core (README.md, "Web UI").
import { startApp } from 'lgal/app.js';
import { html } from 'lgal/lib/html.js';
import { add, t } from 'lgal/lib/i18n.js';
import { useStore } from 'lgal/lib/store.js';

add({
  en: { 'home.model': 'Model' },
});

function Home() {
  const info = useStore().info;
  return html`<div class="page-head"><h1>${t('nav.home')}</h1></div>
    <section class="card"><dl class="stats"><dt>${t('home.model')}</dt><dd>${info ? info.device.model : '…'}</dd></dl></section>`;
}

startApp({
  name: 'LGAL Test',
  pages: {
    home: { icon: 'M4 4h7v7H4zM13 4h7v4h-7zM13 10h7v10h-7zM4 13h7v7H4z', view: () => html`<${Home}/>` },
  },
});
