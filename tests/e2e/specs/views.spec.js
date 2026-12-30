// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

import { card, expect, open, proMode, test } from '../fixtures.js';

// The reload at the end cuts off requests the settings page has just started; WebKit and Firefox report them
test.use({ allowErrors: /due to access control checks|Load failed|NetworkError when attempting/ });

// What only the pro view shows
const proOnly = {
  '#/settings': [
    p => card(p, 'API keys'),
    p => p.getByRole('combobox', { name: 'Interface' }),
    p => p.getByRole('textbox', { name: 'Broker' }),
    p => p.getByRole('textbox', { name: 'Time server (NTP)' }),
    p => p.getByRole('textbox', { name: 'Own host name' }),
  ],
  '#/maintenance': [
    p => card(p, 'Diagnostics'),
    p => p.getByText('Update channel', { exact: true }),
    p => p.getByText('Slot', { exact: true }),
  ],
};

test('the simple view hides the pro functions, the pro view shows them', async ({ page }) => {
  await open(page);
  const simple = page.locator('header .seg button').first();
  await expect(simple).toHaveClass(/on/);  // unless chosen otherwise
  for (const [hash, items] of Object.entries(proOnly)) {
    await page.goto('./' + hash);
    // the pro view first: once all of it has loaded, nothing can turn up in the simple view too late
    await proMode(page);
    for (const item of items) await expect(item(page), `${hash} in the pro view`).toBeVisible();
    await simple.click();
    for (const item of items) await expect(item(page), `${hash} in the simple view`).toHaveCount(0);
  }
  // the choice stays in this browser
  await proMode(page);
  await page.reload();
  await expect(page.locator('header .seg button').nth(1)).toHaveClass(/on/);
});

test('an unknown page says so', async ({ page }) => {
  await open(page);
  await page.goto('./#/nothing');
  await expect(page.locator('main')).toHaveText('Page not found');
});
