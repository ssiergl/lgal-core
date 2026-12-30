// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The pages behind a proxy path, as Home Assistant shows them (/api/lg_aquatic_life/ui/<id>/). The
// mock answers only under /proxy/d1/ (MOCK_PREFIX), so a page that names an address from the root
// fails here.
import { expect, fillLogin, test } from '../fixtures.js';

test.use({ signedIn: false, state: { PREFIX: '/proxy/d1/' } });

test('sign-in, live status and every page stay under the proxy path', async ({ page, device }) => {
  const outside = [];
  page.on('request', r => {
    if (r.url().startsWith(new URL('/', device).href) && !r.url().startsWith(device)) outside.push(r.url());
  });
  // a page of the web UI without a session: to the sign-in and back to the same page
  await page.goto('./#/settings');
  await expect(page).toHaveURL(url => url.href.startsWith(device + 'login?next='));
  await fillLogin(page);
  await expect(page).toHaveURL(device + '#/settings');
  await expect(page.locator('header .live')).toHaveClass(/on/);  // the WebSocket under the proxy path
  for (const hash of ['#/maintenance', '#/engineering', '#/']) {
    await page.goto('./' + hash);
    await expect(page.getByRole('heading', { level: 1 })).toBeVisible();
  }
  for (const path of ['recovery', 'setup']) {
    await page.goto(path);
    await expect(page.locator('body')).not.toBeEmpty();
    await expect(page).toHaveURL(device + path);
  }
  expect(outside).toEqual([]);
});

test('the way back after the sign-in stays on this device', async ({ page, device }) => {
  await page.goto('login');
  await fillLogin(page);
  await expect(page).toHaveURL(device);
  // signed in, the sign-in goes straight on: foreign hosts, also with the path of the device, and paths
  // above the device lead to its start page
  for (const next of ['https://evil.example/', 'https://evil.example/proxy/d1/', '/\\evil.example/proxy/d1/', '../../', 'javascript:alert(1)']) {
    await page.goto('login?next=' + encodeURIComponent(next));
    await expect(page).toHaveURL(device);
  }
  await page.goto('login?next=' + encodeURIComponent('#/maintenance'));
  await expect(page).toHaveURL(device + '#/maintenance');
});
