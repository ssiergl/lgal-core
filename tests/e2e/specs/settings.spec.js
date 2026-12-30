// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Language, theme and time format (settings page)
import { card, expect, fact, get, open, test } from '../fixtures.js';

// The test device has its own texts in English only
test.use({ allowErrors: /status of 404 .*\/ui\/lang\/de\.json/ });

test('language switch reaches the device and back', async ({ page }) => {
  await open(page, '#/settings');
  await page.getByRole('button', { name: 'English' }).click();
  await page.getByRole('option', { name: /Deutsch/ }).click();
  await expect(page.getByRole('heading', { name: 'Einstellungen', level: 1 })).toBeVisible();
  await expect(page.locator('html')).toHaveAttribute('lang', 'de');
  await expect.poll(async () => (await get(page, 'system/language')).language).toBe('de');
  await page.reload();
  await expect(page.getByRole('banner').getByRole('link', { name: 'Übersicht' })).toBeVisible();
});

test('theme and time format stay after a reload', async ({ page }) => {
  await open(page, '#/settings');
  await page.getByRole('button', { name: 'Dark', exact: true }).click();
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
  const bg = await page.evaluate(() => getComputedStyle(document.body).backgroundColor);
  await page.getByRole('button', { name: 'Light', exact: true }).click();
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'light');
  expect(await page.evaluate(() => getComputedStyle(document.body).backgroundColor)).not.toBe(bg);
  await page.getByRole('button', { name: 'Dark', exact: true }).click();
  await page.getByRole('button', { name: '12 hours (AM/PM)' }).click();
  await page.reload();
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
  await open(page, '#/maintenance');
  await expect(fact(card(page, 'Updates'), 'Checked')).toHaveText(/\d{1,2}:\d\d (AM|PM)$/);
});
