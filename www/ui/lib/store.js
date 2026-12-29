// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Device data shared by all views, loaded by REST:
//   info  GET /api/v1/system/info  at start and every 60 s
// The device adds its own (addData) and merges the live values of the status push (onLive of
// api.js) into them.
import { api, connectLive, onLive, single } from './api.js';
import { hub } from './hub.js';

const changes = hub();
export const state = {
  live: false,   // WebSocket open
  timeValid: true,
  error: null,   // last load error (ApiError)
};

export const useStore = () => { changes.use(); return state; };
// Renders the views again after a change of the state
export const emit = () => changes.emit();

const sources = [];  // {load, next, every, last}

// Keeps state[key] (null before the first answer) up to date with a GET: at start and every `every`
// ms, a function gives the time anew each time. pick takes the wanted part of the answer. Returns
// the function that loads it at once.
export function addData(key, path, every, pick = j => j) {
  const source = { every, last: 0 };
  source.load = async () => {
    source.last = Date.now();
    try {
      state[key] = pick(await api('GET', path));
      state.error = null;
    } catch (e) {
      state.error = e;
    }
    emit();
  };
  source.next = single(source.load);
  state[key] = null;
  sources.push(source);
  return source.load;
}

export const reloadInfo = addData('info', 'api/v1/system/info', 60000);
export const reloadAll = () => Promise.all(sources.map(s => s.load()));

export function start() {
  onLive('status', m => { state.timeValid = m.time_valid; emit(); });
  onLive('state', open => { state.live = open; emit(); });
  connectLive();
  reloadAll();
  setInterval(() => {
    const now = Date.now();
    for (const s of sources) if (now - s.last >= (typeof s.every === 'function' ? s.every() : s.every)) s.next();
  }, 500);
}
