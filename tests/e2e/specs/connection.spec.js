// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The connection to the device: it drops and comes back, the device does not answer, the session is over
import { card, expect, fillLogin, open, proMode, test } from '../fixtures.js';

// Safari reports the dropped connection in the console
test.use({ allowErrors: /WebSocket connection to .* failed/ });

test('live connection drops and comes back by itself', async ({ page }) => {
  await open(page);
  const live = page.locator('header .live');
  const work = page.getByRole('switch', { name: 'At work' });
  await expect(work).toBeEnabled();
  await page.request.post('mock/kill');  // drops every WebSocket connection like a lost network
  await expect(live).not.toHaveClass(/on/);
  await expect(live).toHaveText('Connecting …');
  await expect(work).toBeDisabled();
  await expect(live).toHaveClass(/on/, { timeout: 5000 });  // first retry after 1 s
  await expect(live).toHaveText('Live');

  // messages and live values go through again
  await work.click();
  await expect(work).toBeChecked();
});

// The clock of the page runs through seconds in a moment, and what the page asks for on the way gets
// here a little later. The answer to a request of our own says that all before it have arrived.
const arrived = page => page.evaluate(() => fetch('login').then(r => r.text()).then(() => {}));

// The device is gone without closing its connections (Wi-Fi off, power cut): requests get no answer
test('a device that does not answer', async ({ page }) => {
  await page.clock.install();
  await open(page, '#/settings');
  const time = card(page, 'Time');
  const mqtt = card(page, 'MQTT / Home Assistant');
  await expect(time).toContainText('Device time');
  await page.goto('./#/');
  const asked = {}, silent = [];
  await page.route('**/api/v1/**', route => {
    const path = new URL(route.request().url()).pathname;
    asked[path] = (asked[path] || 0) + 1;
    silent.push(route);
  });
  await page.goto('./#/settings');
  await expect(time).toContainText('…');
  await page.clock.runFor(15000);
  await expect(time).toContainText('…');
  // one question at a time, although the page asks every 3 seconds
  await arrived(page);
  expect(asked['/api/v1/net/status']).toBe(1);
  expect(asked['/api/v1/mqtt']).toBe(1);
  await page.clock.runFor(6000);
  await expect(time).toContainText('No connection to the device');
  await expect(mqtt).toContainText('No connection to the device');

  // it is back: the cards fill by themselves
  await page.unrouteAll({ behavior: 'ignoreErrors' });
  for (const r of silent) await r.abort().catch(() => {});
  await page.clock.runFor(16000);
  await expect(time).toContainText('Device time');
  await expect(mqtt).not.toContainText('No connection to the device');
});

// The session ends (sign-out elsewhere, restart): the next action leads to the sign-in and back
test.describe('expired session', () => {
  test.use({ allowErrors: /status of 401|WebSocket connection to .* failed/ });

  // Ends it while the request of the next click is on its way. Before the click, a question of the page
  // itself could be the first without a session and lead to the sign-in, and the button would be gone.
  const endWith = (page, method, path) => {
    let over = false;
    return page.route('**/api/v1/' + path, async route => {
      if (!over && route.request().method() === method) {
        over = true;
        await page.request.post('api/v1/auth/logout');
      }
      await route.continue();
    });
  };

  test('leads to the sign-in and back to the same page', async ({ page }) => {
    await open(page, '#/settings');
    await endWith(page, 'PUT', 'system/time');
    await card(page, 'Time').getByRole('button', { name: 'Take the time from this browser' }).click();
    await expect(page).toHaveURL(/\/login\?next=/);
    await expect(page.locator('#l_hint')).toBeVisible();
    await fillLogin(page);
    await expect(page).toHaveURL(/\/#\/settings$/);
    // the clock was not set without a session
    await expect(card(page, 'Time').getByText(/^Differs from this browser by \d+ min\.$/)).toBeVisible();
  });

  test('the device log leads there as well', async ({ page }) => {
    await open(page, '#/maintenance');
    await proMode(page);
    await endWith(page, 'GET', 'system/log');
    await page.getByRole('button', { name: 'Show log' }).click();
    await expect(page).toHaveURL(/\/login\?next=/);
    await fillLogin(page);
    await expect(page).toHaveURL(/\/#\/maintenance$/);
    await page.getByRole('button', { name: 'Show log' }).click();
    await expect(page.locator('pre.log')).toContainText('net: LAN up');
  });
});

// Data shows at once after loading, also when the device answers faster than the first paint
test.describe('fast reloads', () => {
  // WebKit reports a request that a reload cuts off as "cannot load … due to access control
  // checks", although the page catches it
  test.use({ allowErrors: /due to access control checks/ });

  test('data is there right after every reload', async ({ page }) => {
    await open(page);
    for (let i = 0; i < 8; i++) {
      await page.reload();
      await expect(page.locator('main dd')).toHaveText('LGAL Test', { timeout: 2000 });
      await expect(page.locator('header .live')).toHaveClass(/on/, { timeout: 2000 });
    }
  });
});
