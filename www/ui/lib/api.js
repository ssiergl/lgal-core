// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// REST and WebSocket access to the device.

export class ApiError extends Error {
  constructor(code, message, status, body) {
    super(message || code);
    this.code = code;
    this.status = status;
    this.body = body;
  }
}

// The session is gone: to the sign-in, which leads back to this page
export function toLogin() {
  location.href = 'login?next=' + encodeURIComponent(location.hash);
}

const json = text => { try { return JSON.parse(text); } catch (e) { return null; } };  // null: no body

// Left alone, the browser waits for a device that is gone for minutes. A request that changes
// something gets more time than a question: a busy device (it takes a new firmware) still carries
// it out, and whoever repeats it would have it twice.
const READ_MS = 20000;
const WRITE_MS = 60000;

// Answer of the device as text; throws ApiError when it refuses or does not answer in time
async function request(method, path, opt, ms = method === 'GET' ? READ_MS : WRITE_MS) {
  const limit = new AbortController();
  const timer = setTimeout(() => limit.abort(), ms);
  let r, text;
  try {
    r = await fetch(path, { method, cache: 'no-store', signal: limit.signal, ...opt });
    text = await r.text();
  } catch (e) {
    throw new ApiError('network', e.message, 0);
  } finally {
    clearTimeout(timer);
  }
  if (r.ok) return text;
  const j = json(text);
  if (r.status === 401) {
    toLogin();
    throw new ApiError('unauthorized', 'Login required', 401, j);
  }
  const e = (j && j.error) || {};
  throw new ApiError(e.code || 'http_' + r.status, e.message, r.status, j);
}

// method, path, optional JSON body -> parsed JSON (null for an empty answer); throws ApiError.
// With a content type the body is sent as it is (text, file).
export async function api(method, path, body, type) {
  const opt = body === undefined ? {}
    : { headers: { 'Content-Type': type || 'application/json' }, body: type ? body : JSON.stringify(body) };
  return json(await request(method, path, opt));
}

// Plain text of the device (its log); throws ApiError like api()
export const apiText = path => request('GET', path);

// GET while the device may be out of reach (it restarts, it tries another Wi-Fi): null without an
// answer, for the next try
export const tryGet = path => request('GET', path, {}, 4000).then(json, e => {
  if (e.code === 'network') return null;
  throw e;
});

// f (returns a promise) for a timer: does nothing while the last answer is still missing. Requests
// to a device out of reach would pile up otherwise, and the browser opens only a few connections:
// a click would wait behind them.
export function single(f) {
  let waits = false;
  return () => {
    if (waits) return;
    waits = true;
    f().finally(() => { waits = false; });
  };
}

// Calls f, as in single(), now and every ms from then on; returns the function that ends it
export function every(ms, f) {
  const next = single(f);
  next();
  const id = setInterval(next, ms);
  return () => clearInterval(id);
}

// Query string from an object; undefined/null members are left out, an empty text is sent (it
// clears a name)
export function qs(o) {
  return Object.entries(o)
    .filter(([, v]) => v !== undefined && v !== null)
    .map(([k, v]) => k + '=' + encodeURIComponent(v)).join('&');
}

// ---------------------------------------------------------------------------
// WebSocket /api/v1/ws: status push + request/response (see lgal/ws.h)

let ws = null;
let nextId = 0;
let retry = 1000;
let pinger = null;
// the device closes the connection with the oldest traffic when its sockets run out; its own
// pushes count as traffic, the ping keeps the tab fresh in between
const PING_MS = 30000;
const waiting = new Map();
const listeners = { status: new Set(), state: new Set() };

export const liveOpen = () => ws !== null && ws.readyState === 1;

export function onLive(kind, f) {
  listeners[kind].add(f);
  return () => listeners[kind].delete(f);
}

function setState() { listeners.state.forEach(f => f(liveOpen())); }

export function connectLive() {
  const url = new URL('api/v1/ws', location.href);  // relative: also behind a proxy path (Home Assistant)
  url.protocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
  ws = new WebSocket(url);
  ws.onopen = () => {
    retry = 1000;
    setState();
    pinger = setInterval(() => liveCall({ type: 'ping' }).catch(() => {}), PING_MS);
  };
  ws.onmessage = ev => {
    let m;
    try { m = JSON.parse(ev.data); } catch (e) { return; }
    if (m.type === 'status') { listeners.status.forEach(f => f(m)); return; }
    const w = waiting.get(m.id);
    if (!w) return;
    waiting.delete(m.id);
    clearTimeout(w.timer);
    if (m.ok) w.ok(m); else w.fail(new ApiError(m.error, m.error, 409, m));
  };
  ws.onclose = () => {
    clearInterval(pinger);
    pinger = null;
    ws = null;
    setState();
    for (const w of waiting.values()) { clearTimeout(w.timer); w.fail(new ApiError('network', 'closed', 0)); }
    waiting.clear();
    setTimeout(connectLive, retry);
    retry = Math.min(retry * 2, 10000);
  };
}

// Request over the WebSocket -> reply; rejects after 3 s
export function liveCall(msg) {
  return new Promise((ok, fail) => {
    if (!liveOpen()) { fail(new ApiError('network', 'offline', 0)); return; }
    const id = ++nextId;
    const timer = setTimeout(() => { waiting.delete(id); fail(new ApiError('network', 'timeout', 0)); }, 3000);
    waiting.set(id, { ok, fail, timer });
    ws.send(JSON.stringify({ ...msg, id }));
  });
}
