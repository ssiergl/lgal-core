// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Display (settings page): its brightness by day and at night. Only a device with a display has the card.
import { card, expect, get, open, test } from '../fixtures.js';

test('brightness and night mode', async ({ page }) => {
  await open(page, '#/settings');
  const c = card(page, 'Display');
  const field = name => c.locator('.field').filter({ hasText: name });
  const day = field(/^Brightness/).getByRole('radio');
  const save = c.getByRole('button', { name: 'Save' });
  await expect(day).toHaveText(['10 %', '25 %', '50 %', '75 %', '100 %']);
  await expect(day.filter({ hasText: '25 %' })).toHaveAttribute('aria-checked', 'true');
  await expect(save).toBeDisabled();

  await day.filter({ hasText: '50 %' }).click();
  await expect(c.getByLabel('From')).toHaveCount(0);
  await field(/^Night mode/).getByRole('radio', { name: 'On' }).click();
  await expect(c.getByLabel('From')).toHaveValue('22:00');
  const night = field(/^Display at night/).getByRole('radio');
  await expect(night).toHaveText(['Off', '5 %', '10 %', '25 %']);
  await expect(night.filter({ hasText: /^5 %/ })).toHaveAttribute('aria-checked', 'true');
  await night.first().click();
  await c.getByLabel('To').fill('22:00');
  await save.click();
  await expect(c.getByRole('status')).toHaveText('Start and end must differ.');
  await c.getByLabel('To').fill('06:30');
  await save.click();
  await expect(c.getByRole('status')).toHaveText('Display saved.');
  await expect(save).toBeDisabled();
  expect(await get(page, 'system/display')).toMatchObject({ brightness: 50, night: { enabled: true, start: '22:00', end: '06:30', brightness: 0 } });

  await day.filter({ hasText: '100 %' }).click();
  await c.getByRole('button', { name: 'Discard' }).click();
  await expect(day.filter({ hasText: '50 %' })).toHaveAttribute('aria-checked', 'true');
});

test('only with a display', async ({ page }) => {
  const asked = [];
  page.on('request', r => asked.push(r.url()));
  await page.route('**/api/v1/system/info', async route => {
    const answer = await route.fetch();
    const { display, ...info } = await answer.json();
    expect(display).toBe(true);
    await route.fulfill({ response: answer, json: info });
  });
  await open(page, '#/settings');
  await expect(card(page, 'Status LED')).toBeVisible();
  await expect(card(page, 'Display')).toHaveCount(0);
  expect(asked.filter(url => /display/.test(url))).toEqual([]);  // a device without one does not have the file
});

// The file with the card comes after the page, and the connection can drop just then
test.describe('the device does not answer', () => {
  test.use({ allowErrors: /display\.js|ERR_FAILED/ });

  test('the card comes with the next try', async ({ page }) => {
    const asked = [];
    await page.route('**/views/display.js*', route => {
      asked.push(route.request().url().split('/').pop());
      return asked.length < 3 ? route.abort() : route.continue();
    });
    await open(page, '#/settings');
    await expect(card(page, 'Status LED')).toBeVisible();
    await expect(card(page, 'Display').getByRole('radio', { name: '75 %' })).toBeVisible({ timeout: 10000 });
    expect(asked).toEqual(['display.js', 'display.js?1', 'display.js?2']);
  });
});
