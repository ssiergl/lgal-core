// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Set-up of the browser tests and helpers, for the core and the devices. Every test gets a device of
// its own: the mock starts new for it, set up, in English, and the browser is signed in. So a test
// changes what it likes and leaves nothing behind. It fails when the page logs an error or the mock does.
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { readFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { test as base, expect } from '@playwright/test';

// The test passwords are read from the mock itself, so they live in one place only
const source = readFileSync(new URL('../../tools/mock/sys_mock.py', import.meta.url), 'utf8');
const value = name => source.match(new RegExp(`^${name} = "([^"]+)"`, 'm'))[1];
export const adminPassword = value('ADMIN_PW');
export const labelPassword = value('LABEL_PW');
export const engineeringKey = value('ENG_KEY');

// Errors the device answers on purpose: a wrong password or key
const expected = url => /\/api\/v1\/auth\/(login|claim|engineering)/.test(url);

export const test = base.extend({
  // script of the mock (config.js)
  mock: ['', { option: true }],
  // the state its device starts in, MOCK_... of tools/mock/server.py: { SUPPLY: '8', BOARD_REV: '1.1' }
  state: [{}, { option: true }],
  // "false" for pages without the app
  signedIn: [true, { option: true }],
  // console and page errors a test causes on purpose (e.g. /401|WebSocket/)
  allowErrors: [null, { option: true }],

  // Address of the device
  device: async ({ mock, state }, use) => {
    const settings = Object.entries({ STRICT_AUTH: '1', ...state }).map(([k, v]) => ['MOCK_' + k, v]);
    const child = spawn('python3', [mock, '0'], { env: { ...process.env, ...Object.fromEntries(settings) } });
    let errors = '';
    child.stderr.setEncoding('utf8').on('data', text => { errors += text; });
    const [line] = await Promise.race([once(createInterface(child.stdout), 'line'), once(child, 'close')]);
    const address = String(line).match(/http:\S+/);
    if (!address) throw new Error(`The mock did not start: ${errors}`);
    await use(address[0]);
    child.kill();
    expect(errors, 'errors of the mock').toBe('');
  },
  baseURL: async ({ device }, use) => { await use(device); },

  page: async ({ page, browserName, signedIn, allowErrors }, use, info) => {
    const errors = [];
    // WebKit on Linux without a graphics card blurs behind every glass card in software: a page with
    // many cards then draws no frame for over a minute, and no click gets through. Real devices blur
    // on the graphics chip, so the tests drop only the blur.
    if (browserName === 'webkit' && process.platform === 'linux') {
      await page.addInitScript(() => addEventListener('DOMContentLoaded', () => {
        const s = document.createElement('style');
        s.textContent = '* { backdrop-filter: none !important; -webkit-backdrop-filter: none !important; }';
        document.head.appendChild(s);
      }));
    }
    // WebKit reports a request that a reload or a page change cuts off as "cannot load … due to
    // access control checks", as a page error even when the page catches it. Such a message
    // counts only when no navigation was near it.
    const navs = [], cut = [];
    page.on('framenavigated', f => { if (f === page.mainFrame()) navs.push(Date.now()); });
    const report = text => {
      if (allowErrors && allowErrors.test(text)) return;
      if (browserName === 'webkit' && /due to access control checks/.test(text)) cut.push({ text, at: Date.now() });
      else errors.push(text);
    };
    page.on('pageerror', e => report(String(e)));
    page.on('console', m => {
      if (m.type() === 'error' && !expected(m.location().url)) report(m.text() + ' ' + m.location().url);
    });
    if (signedIn) await signIn(page);
    await use(page);
    for (const c of cut) if (!navs.some(t => Math.abs(t - c.at) < 2000)) errors.push(c.text);
    expect(errors, `errors on the page (${info.title})`).toEqual([]);
  },
});
export { expect };

// Signs the browser in without the sign-in page; after a sign-out or a restart, too
export async function signIn(page) {
  expect((await page.request.post('api/v1/auth/login', { data: { password: adminPassword } })).ok()).toBe(true);
}

// Fills the sign-in page
export async function fillLogin(page, password = adminPassword) {
  await page.locator('#l_pw').fill(password);
  await page.locator('#f_login button').click();
}

// Answer of the API: await get(page, 'system/info')
export const get = async (page, path) => (await page.request.get('api/v1/' + path)).json();

// Opens a page of the app and waits until the live data is there
export async function open(page, hash = '#/') {
  await page.goto('./' + hash);
  await expect(page.locator('header .live.on')).toHaveCount(1);
  await expect(page.locator('main h1').first()).toBeVisible();
}

// The second button of the view switch in the header (its label depends on the language)
export async function proMode(page) {
  const pro = page.locator('header .seg button').nth(1);
  await pro.click();
  await expect(pro).toHaveClass(/on/);
}

// A card by its title
export const card = (page, title) => page.locator('form.card, section.card')
  .filter({ has: page.getByRole('heading', { name: title, level: 2, exact: true }) });
// A value in a list of names and values: the one beside "Firmware"
export const fact = (within, name) => within.locator('dt', { hasText: new RegExp(`^${name}$`) })
  .locator('xpath=following-sibling::dd[1]');
// The message a card shows after an action
export const message = c => c.locator(':scope > [role=status]');

// Unlocks the engineering area through the page, as a technician does
export async function unlockEngineering(page) {
  await open(page, '#/engineering');
  await page.getByRole('textbox', { name: 'Engineering key' }).fill(engineeringKey);
  await page.getByRole('button', { name: 'Unlock' }).click();
  await expect(page.getByText(/^unlocked · \d+ min left$/)).toBeVisible();
}

// Unlocks it without the page (the key field is translated): the unlock counts only in the tab that
// made it, so the tab gets its mark as well. Reload to see it.
export async function unlockForTab(page) {
  expect((await page.request.post('api/v1/auth/engineering', { data: { key: engineeringKey } })).ok()).toBe(true);
  await page.evaluate(() => sessionStorage.setItem('lgal.eng', '1'));
}
