// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The service area stays closed without the engineering key of the device
import { engineeringKey, expect, open, test, unlockEngineering } from '../fixtures.js';

test('engineering needs the key', async ({ page }) => {
  await open(page);
  const ver = page.getByRole('contentinfo').getByRole('button', { name: /^Firmware/ });
  // 7 presses within 3 s open the dialog; by keyboard, because a click waits for the page to be
  // still, and WebKit without a graphics card (Linux CI) needs about 2 s for that
  await ver.focus();
  for (let i = 0; i < 7; i++) await page.keyboard.press('Enter');
  const dlg = page.getByRole('dialog', { name: 'Engineering' });
  const key = dlg.getByRole('textbox', { name: 'Engineering key' });
  await expect(key).toBeFocused();
  const unlock = dlg.getByRole('button', { name: 'Unlock' });
  await expect(unlock).toBeDisabled();
  await key.fill('not-the-key');
  await unlock.click();
  await expect(dlg.getByRole('status')).toHaveText('Wrong engineering key');

  // without the key no service function
  expect((await page.request.post('api/v1/ota/url', { data: { url: 'https://example.com/firmware.bin' } })).status()).toBe(403);

  await key.fill(engineeringKey);
  await unlock.click();
  await expect(dlg).toBeHidden();
  await expect(page).toHaveURL(/#\/engineering$/);
  await expect(page.getByText(/^unlocked · 15 min left$/)).toBeVisible();
});

test('it closes with the button and with the tab', async ({ page }) => {
  await unlockEngineering(page);
  await page.reload();
  await expect(page.getByRole('heading', { name: 'Firmware update', level: 2 })).toBeVisible();
  await page.getByRole('button', { name: 'Lock now' }).click();
  await expect(page.getByText('The engineering area is locked.')).toBeVisible();

  // a new tab did not unlock it: it locks what an earlier one left open
  await unlockEngineering(page);
  const tab = await page.context().newPage();
  const locked = tab.waitForResponse(r => r.request().method() === 'DELETE' && r.url().endsWith('/auth/engineering'));
  await open(tab);
  await locked;
  await open(tab, '#/engineering');
  await expect(tab.getByText('The engineering area is locked.')).toBeVisible();
});
