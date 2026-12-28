// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Frame of the web UI: header with the menu and the Simple/Pro switch, banners, footer, hash router
// and start-up. The app.js of the device calls startApp() with its pages.
import { render } from 'preact';
import { useRef, useState } from 'preact/hooks';
import { drawReef } from '../lib/reef.js';  // of the brand repository, served as /ui/lib/reef.js
import { device } from './lib/device.js';
import { html } from './lib/html.js';
import { addCore, initLang, num, ready, t, useLang } from './lib/i18n.js';
import { setMode, usePrefs } from './lib/prefs.js';
import { useHash } from './lib/route.js';
import { start, useStore } from './lib/store.js';
import { DialogHost } from './lib/ui.js';
import { EngDialog, EngineeringView, lockForeignUnlock } from './views/engineering.js';
import { MaintenanceView } from './views/maintenance.js';
import { SettingsView } from './views/settings.js';

addCore({
  en: {
    'nav.home': 'Overview', 'nav.settings': 'Settings',
    'mode.beginner': 'Simple', 'mode.pro': 'Pro', 'mode.title': 'View',
    'live.on': 'Live', 'live.off': 'Connecting …',
    'notime': 'The device has no valid time.',
    'nortc': 'The clock module does not answer – after a power cut the time is lost until the network is back.',
    'nosupply': 'No supply voltage – the device only has USB power. Connect the power supply; the device then restarts by itself.',
    'lowsupply': 'The supply voltage is too low ({v} V).',
    'offline': 'No connection to the device ({e}).',
    'notfound': 'Page not found',
  },
});

// ---------------------------------------------------------------------------
// Router: #/, #/<page>, #/<page>/<argument>

function useRoute() {
  const parts = useHash().replace(/^#\/?/, '').split('/').filter(Boolean);
  return { name: parts[0] || 'home', arg: parts[1] };
}

// Pages of the core, in the menu after those of the device
const corePages = {
  settings: {
    icon: 'M12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6zm8 3-2-.6-.6-1.5 1-1.8-1.5-1.5-1.8 1-1.5-.6L13 4h-2l-.6 2-1.5.6-1.8-1L5.6 7.1l1 1.8L6 10.4 4 11v2l2 .6.6 1.5-1 1.8 1.5 1.5 1.8-1 1.5.6.6 2h2l.6-2 1.5-.6 1.8 1 1.5-1.5-1-1.8.6-1.5 2-.6z',
    view: () => html`<${SettingsView}/>`,
  },
  maintenance: { nav: 'settings', view: () => html`<${MaintenanceView}/>` },
  engineering: { nav: 'settings', view: () => html`<${EngineeringView}/>` },
};
let pages = corePages;

function Nav({ route, cls }) {
  const active = pages[route.name]?.nav || route.name;
  return html`<nav class=${cls}>${Object.entries(pages).filter(([, p]) => p.icon).map(([n, p]) => html`
    <a href=${n === 'home' ? '#/' : '#/' + n} class=${active === n ? 'on' : ''}>
      ${cls === 'bottom' && html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round"><path d=${p.icon}/></svg>`}
      ${t('nav.' + n)}</a>`)}</nav>`;
}

function Header({ route }) {
  const s = useStore();
  const prefs = usePrefs();
  // the name of the device, otherwise the model of its board
  const name = (s.info && (s.info.device_name || (s.info.device && s.info.device.model))) || device.name;
  return html`<header class="top"><div class="top-in">
    <a class="brand" href="#/"><img src="ui/icon.svg" alt=""/><b class="dev-name">${name}</b></a>
    <span class="spacer"></span>
    <span class=${'live hide-s' + (s.live ? ' on' : '')}><i></i>${t(s.live ? 'live.on' : 'live.off')}</span>
    <div class="seg" title=${t('mode.title')}>
      ${['beginner', 'pro'].map(m => html`<button class=${prefs.mode === m ? 'on' : ''} onClick=${() => setMode(m)}>${t('mode.' + m)}</button>`)}
    </div>
  </div><${Nav} route=${route} cls="tabs"/></header>`;
}

// Hidden access to the engineering area: click the version 7 times quickly
function Footer() {
  const s = useStore();
  const clicks = useRef([]);
  const [eng, setEng] = useState(false);
  const ver = s.info && s.info.firmware ? s.info.firmware.version : '';
  const tap = () => {
    const now = Date.now();
    clicks.current = clicks.current.filter(c => now - c < 3000).concat(now);
    if (clicks.current.length >= 7) { clicks.current = []; setEng(true); }
  };
  return html`<footer>
    <span>© LG Aquatic Life</span>
    <button class="ver" onClick=${tap}>Firmware ${ver}</button>
  </footer>
  ${eng && html`<${EngDialog} onClose=${() => setEng(false)}/>`}`;
}

function Banners() {
  const s = useStore();
  // supply voltage, only from a device that measures it
  const sup = s.info && s.info.supply;
  const noSupply = sup && sup.state === 'missing';
  return html`
    ${s.error && s.error.code === 'network' && html`<div class="banner err">${t('offline', { e: s.error.message })}</div>`}
    ${noSupply && html`<div class="banner err">${t('nosupply')}</div>`}
    ${sup && sup.state === 'low' && html`<div class="banner">${t('lowsupply', { v: num(sup.volts, 1) })}</div>`}
    ${!s.timeValid && html`<div class="banner">${t('notime')}</div>`}
    ${!noSupply && s.info && s.info.time && s.info.time.rtc_ok === false && html`<div class="banner err">${t('nortc')}</div>`}`;
}

function App() {
  useLang();
  const route = useRoute();
  const page = pages[route.name];
  return html`
    <${Header} route=${route}/>
    <img class="mark" src="ui/logo.svg" alt="" aria-hidden="true"/>
    <main><${Banners}/>${page ? page.view(route.arg) : html`<div class="empty">${t('notfound')}</div>`}</main>
    <${Footer}/>
    <${Nav} route=${route} cls="bottom"/>
    <${DialogHost}/>`;
}

// Starts the web UI; options: what the device sets of lib/device.js
export async function startApp(options) {
  Object.assign(device, options);
  pages = { ...device.pages, ...corePages };
  await ready();  // dictionary of the cached language before the first paint
  initLang();
  lockForeignUnlock();
  start();
  const root = document.getElementById('app');
  root.textContent = '';  // boot placeholder
  drawReef(document.querySelector('.sea'));
  render(html`<${App}/>`, root);
  // the background logo floats between the top bar and the reef (lgal.css .mark)
  const head = document.querySelector('header.top');
  if (head && window.ResizeObserver) {
    new ResizeObserver(() => document.documentElement.style.setProperty('--head-h', head.offsetHeight + 'px')).observe(head);
  }
}
