// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Engineering area (#/engineering), hidden: clicking the firmware version in the
// footer 7 times opens a dialog. It asks for the per-device key and then opens
// the page; when the area is already unlocked it goes there at once. The device
// locks the area after 15 min without engineering use; a tab that did not
// unlock it locks it at start (tab closed = locked).
//
// The sections of the page come from the device (engineering of lib/device.js),
// the one for firmware updates (UpdateSection) from here.
import { useEffect, useRef, useState } from 'preact/hooks';
import { api } from '../lib/api.js';
import { device } from '../lib/device.js';
import { html } from '../lib/html.js';
import { addCore, errText, t } from '../lib/i18n.js';
import { navigate } from '../lib/route.js';
import { useStore } from '../lib/store.js';
import { useMsg } from '../lib/ui.js';
import { UpdateSourceCard, UrlUpdateCard } from './maintenance.js';

addCore({
  en: {
    'eng.title': 'Engineering', 'eng.hint': 'Service area for the manufacturer. Needs the engineering key of this device.',
    'eng.key': 'Engineering key', 'eng.unlock': 'Unlock', 'eng.close': 'Close',
    'eng.wait': 'Too many attempts – please wait {s} s.',
    'eng.left': 'unlocked · {m} min left', 'eng.lock': 'Lock now', 'eng.locked': 'The engineering area is locked.',
    'err.wrong_key': 'Wrong engineering key',
  },
});

// The unlock belongs to this browser tab: sessionStorage survives a reload
// but not closing the tab.
const kTabKey = 'lgal.eng';
const markTab = on => { try { on ? sessionStorage.setItem(kTabKey, '1') : sessionStorage.removeItem(kTabKey); } catch (e) { /* no storage */ } };
const tabMarked = () => { try { return sessionStorage.getItem(kTabKey) === '1'; } catch (e) { return true; } };

const lockEngineering = () => { markTab(false); return api('DELETE', 'api/v1/auth/engineering'); };

// At start: an unlock this tab did not make (tab closed and opened again,
// other tab) is locked.
export function lockForeignUnlock() {
  if (tabMarked()) return;
  api('GET', 'api/v1/auth/status')
    .then(s => { if (s.engineering && !tabMarked()) return lockEngineering(); })
    .catch(() => {});
}

let onLocked = () => {};
// API call of the engineering area: "engineering_locked" locks the page
export function eapi(method, path, body) {
  return api(method, path, body).catch(e => {
    if (e.code === 'engineering_locked') onLocked();
    throw e;
  });
}

// Key form; onDone after a successful unlock
function EngUnlock({ onDone, autoFocus }) {
  const [key, setKey] = useState('');
  const [busy, setBusy] = useState(false);
  const msg = useMsg();
  const input = useRef(null);
  useEffect(() => { if (autoFocus && input.current) input.current.focus(); }, []);
  const unlock = e => {
    e.preventDefault();
    setBusy(true);
    api('POST', 'api/v1/auth/engineering', { key: key.trim() })
      .then(() => { markTab(true); setKey(''); msg.clear(); onDone(); })
      .catch(e => {
        const s = e.body && e.body.error && e.body.error.retry_after_s;
        msg.err(s ? t('eng.wait', { s }) : errText(e));
      })
      .finally(() => setBusy(false));
  };
  return html`<p class="small mut">${t('eng.hint')}</p>
    <form class="row nowrap savebar" novalidate onSubmit=${unlock}>
      <input ref=${input} type="password" autocomplete="off" spellcheck="false" aria-label=${t('eng.key')}
        placeholder=${t('eng.key')} value=${key} onInput=${e => setKey(e.target.value)}/>
      <button type="submit" disabled=${busy || !key.trim()}>${t('eng.unlock')}</button>
    </form>
    ${msg.node}`;
}

export function EngDialog({ onClose }) {
  const [S, setS] = useState(null);
  const open = () => { navigate('#/engineering'); onClose(); };
  useEffect(() => {
    api('GET', 'api/v1/auth/status')
      .then(j => { if (j.engineering) open(); else setS(j); })
      .catch(e => setS({ error: e }));
    const esc = e => { if (e.key === 'Escape') onClose(); };
    addEventListener('keydown', esc);
    return () => removeEventListener('keydown', esc);
  }, []);

  let body;
  if (!S) body = html`<p class="mut">…</p>`;
  else if (S.error) body = html`<p class="msg err">${errText(S.error)}</p>`;
  else body = html`<${EngUnlock} autoFocus onDone=${open}/>`;
  return html`<div class="overlay" onClick=${e => { if (e.target === e.currentTarget) onClose(); }}>
    <section class="card dialog" role="dialog" aria-modal="true" aria-label=${t('eng.title')}>
      <div class="row"><h2>${t('eng.title')}</h2><span class="spacer"></span>
        <button type="button" class="ghost" aria-label=${t('eng.close')} title=${t('eng.close')} onClick=${onClose}>✕</button></div>
      ${body}
    </section>
  </div>`;
}

// Section for firmware updates: update source and update from a URL
export function UpdateSection({ title = t('mt.update') }) {
  const st = useStore();
  const [ota, setOta] = useState(null);  // GET /api/v1/ota/settings
  const [err, setErr] = useState(null);
  useEffect(() => { api('GET', 'api/v1/ota/settings').then(setOta).catch(setErr); }, []);
  return html`<h2 class="eng-sec">${title}</h2>
    ${err && html`<p class="msg err">${errText(err)}</p>`}
    <div class="eng-grid halves">
      ${ota && html`<${UpdateSourceCard} opts=${ota} setOpts=${setOta} call=${eapi}/>
        <${UrlUpdateCard} atWork=${device.busy(st)} opts=${ota} call=${eapi}/>`}
    </div>`;
}

export function EngineeringView() {
  const [auth, setAuth] = useState(null);  // GET /api/v1/auth/status
  const [err, setErr] = useState(null);
  const load = () => api('GET', 'api/v1/auth/status').then(j => { setAuth(j); setErr(null); }).catch(setErr);
  onLocked = () => setAuth(a => ({ ...a, engineering: false }));
  useEffect(() => {
    load();
    const id = setInterval(load, 15000);  // remaining time; not an engineering request
    return () => { clearInterval(id); onLocked = () => {}; };
  }, []);

  if (auth && !auth.engineering) {
    // like the sign-in page: the card floats in the middle of the background logo, the title above it
    return html`<div class="eng-gate"><div class="eng-gate-box">
      <h1>${t('eng.title')}</h1>
      <section class="card">
        <p>${t('eng.locked')}</p>
        <${EngUnlock} autoFocus onDone=${load}/>
      </section>
    </div></div>`;
  }
  const lock = () => lockEngineering().then(load).catch(setErr);
  return html`<div class="page-head"><h1>${t('eng.title')}</h1><span class="spacer"></span>
      ${auth && html`<span class="chip svc">${t('eng.left', { m: Math.max(1, Math.ceil(auth.engineering_left_s / 60)) })}</span>
        <button type="button" class="sec" onClick=${lock}>${t('eng.lock')}</button>`}</div>
    ${err && html`<p class="msg err">${errText(err)}</p>`}
    ${!auth ? !err && html`<p class="mut">…</p>` : html`<${device.engineering || UpdateSection}/>`}`;
}
