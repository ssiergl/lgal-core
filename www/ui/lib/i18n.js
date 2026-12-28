// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Translations. English is the base and stands in the code: the views of the device add their
// texts with add(), those of the core with addCore(). Every other language is a file
// lang/<code>.json, one of the core and one of the device, loaded only when that language is used;
// a missing key falls back to English. A device replaces a text of the core by adding one with the
// same key.
// New language: the files, an entry here and in the firmware (settings::kLanguages). The language
// is a device setting (POST /api/v1/system/language), cached per browser so the first paint is
// already right (app.js waits for ready()).
import { hub, load, save } from './hub.js';

export const languages = [['en', 'English'], ['de', 'Deutsch'], ['fr', 'Français'], ['es', 'Español'], ['it', 'Italiano'], ['nl', 'Nederlands'], ['pl', 'Polski'], ['tr', 'Türkçe'], ['zh', '中文']];
const known = l => languages.some(([c]) => c === l);
const dict = { en: {} };
const changes = hub();
let lang = load('lgal.lang', (navigator.language || 'en').slice(0, 2));
if (!known(lang)) lang = 'en';
document.documentElement.lang = lang;

// Texts of one lang/<code>.json; null if there is none
async function fetchDict(path) {
  const r = await fetch(path);
  if (r.ok) return r.json();
  if (r.status === 404) return null;
  throw new Error(path + ': ' + r.status);
}

// Loads a language once; false if it cannot be had (then English stays)
async function loadDict(l) {
  if (dict[l]) return true;
  try {
    const [core, own] = await Promise.all(['ui/core/lang/', 'ui/lang/'].map(dir => fetchDict(dir + l + '.json')));
    if (!core && !own) return false;
    dict[l] = { ...core, ...own };
    return true;
  } catch (e) {
    return false;
  }
}

// Before the first paint: the dictionary of the cached language
export async function ready() {
  if (!(await loadDict(lang))) lang = 'en';
  document.documentElement.lang = lang;
}

// English texts of the device
export function add(d) {
  Object.assign(dict.en, d.en);
}
// English texts of the core; one of the device with the same key stays, whichever comes first
export function addCore(d) {
  dict.en = { ...d.en, ...dict.en };
}

export function t(key, vars) {
  let s = dict[lang]?.[key] ?? dict.en[key] ?? key;
  if (vars) s = s.replace(/\{(\w+)\}/g, (m, k) => (vars[k] ?? m));
  return s;
}

export const getLang = () => lang;
export const useLang = () => { changes.use(); return lang; };

export async function setLang(l, persist = true) {
  if (!known(l) || l === lang || !(await loadDict(l))) return;
  lang = l;
  save('lgal.lang', l);
  document.documentElement.lang = l;
  changes.emit();
  if (persist) fetch('api/v1/system/language?lang=' + l, { method: 'POST' }).catch(() => {});
}

export async function initLang() {
  try {
    const j = await (await fetch('api/v1/system/language', { cache: 'no-store' })).json();
    if (j.language) setLang(j.language, false);
  } catch (e) { /* keep the cached language */ }
}

// Error (ApiError or anything else) -> readable text; it can name the values of the answer, e.g.
// {field}
export function errText(e) {
  if (!e) return '';
  const key = 'err.' + e.code;
  const txt = dict[lang]?.[key] ?? dict.en[key];
  if (txt) return t(key, e.body?.error);
  return e.message || String(e.code || e);
}

// Decimal separator of the UI language ("," or ".")
export const decimalSep = () => (1.5).toLocaleString(lang).charAt(1);

// Numbers in the UI language: rounded to at most `digits` decimals, without zeros at the end
// (2.50 -> "2,5", 68.00 -> "68")
export function num(v, digits = 0) {
  if (v === null || v === undefined || Number.isNaN(+v)) return '–';
  return Number(v).toLocaleString(lang, { minimumFractionDigits: 0, maximumFractionDigits: digits });
}

addCore({
  en: {
    'err.network': 'No connection to the device',
    'err.invalid_param': 'Invalid input',
    'err.storage_error': 'Could not save',
    'err.unauthorized': 'Please log in again',
    'err.engineering_locked': 'Engineering area is locked',
    'err.internal_error': 'Internal error',
  },
});
