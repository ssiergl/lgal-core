// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Device card (settings page): the device name gives the host name in the network (same rule as
// the firmware: umlauts as ae/oe/ue/ss), an own host name in the pro view. A wrong host name makes
// the device hard to find, so the page checks it before saving. Devices that are built in several
// kinds have theirs in the model and in the host name.
import { card, expect, fact, get, open, proMode, test } from '../fixtures.js';

test('device name: host name follows, too long is refused, header shows it', async ({ page }) => {
  await open(page, '#/settings');
  const c = card(page, 'Device');
  const name = c.getByRole('textbox', { name: 'Device name' });
  const reach = fact(c, 'Reachable as');
  await expect(name).toHaveAttribute('placeholder', 'e.g. Reef tank');
  await expect(reach).toHaveText('lgal-test-e4f5.local');
  await expect(c.getByRole('textbox', { name: 'Own host name' })).toHaveCount(0);  // pro view

  await name.fill('Riffbecken Süd (Ost) 2');
  await expect(reach).toHaveText('riffbecken-sued-ost-2.local');
  // 17 umlauts are 34 bytes
  await name.fill('ÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄ');
  await expect(name).toHaveClass(/bad/);
  await c.getByRole('button', { name: 'Save' }).click();
  await expect(c.getByRole('status')).toHaveText('At most 32 bytes (umlauts count twice)');
  await c.getByRole('button', { name: 'Discard' }).click();
  await expect(name).toHaveValue('');

  await name.fill('Riffbecken Süd');
  await c.getByRole('button', { name: 'Save' }).click();
  await expect(c.getByRole('status')).toHaveText(/^Saved\. The router shows the new name/);
  await expect(page.locator('header')).toContainText('Riffbecken Süd');
  expect(await get(page, 'system/device')).toMatchObject({ name: 'Riffbecken Süd', hostname: 'riffbecken-sued' });

  await expect(c.getByRole('link', { name: 'Setup wizard' })).toHaveAttribute('href', 'setup');
  await expect(c.getByRole('link', { name: 'Maintenance and firmware update' })).toHaveAttribute('href', '#/maintenance');
});

test('own host name (pro view): checked, then used', async ({ page }) => {
  await page.request.put('api/v1/system/device', { data: { name: 'Reef', own_hostname: '' } });
  await open(page, '#/settings');
  await proMode(page);
  const c = card(page, 'Device');
  const own = c.getByRole('textbox', { name: 'Own host name' });
  const reach = fact(c, 'Reachable as');
  await expect(own).toHaveAttribute('placeholder', 'reef');
  await expect(reach).toHaveText('reef.local');

  await own.fill('-reef');
  await expect(own).toHaveClass(/bad/);
  await c.getByRole('button', { name: 'Save' }).click();
  await expect(c.getByRole('status')).toHaveText('Host name: only a–z, 0–9 and “-”, not at the start or end');

  await own.fill('Test-Keller');
  await expect(reach).toHaveText('test-keller.local');  // lower case
  await c.getByRole('button', { name: 'Save' }).click();
  await expect(c.getByRole('status')).toHaveText(/^Saved\./);
  await expect(own).toHaveValue('test-keller');
  expect(await get(page, 'system/device')).toMatchObject({ name: 'Reef', hostname: 'test-keller', own_hostname: 'test-keller' });

  // empty again: from the device name
  await own.fill('');
  await c.getByRole('button', { name: 'Save' }).click();
  await expect(reach).toHaveText('reef.local');
  await expect.poll(async () => (await get(page, 'system/device')).hostname).toBe('reef');
});

test.describe('a device in several kinds', () => {
  test.use({ state: { KIND: 'b' } });

  test('header, model and host name tell which one it is', async ({ page }) => {
    await open(page, '#/maintenance');
    await expect(page.locator('header .dev-name')).toHaveText('LGAL Test B');
    const c = card(page, 'Device');
    await expect(fact(c, 'Model')).toHaveText('LGAL Test B');
    await expect(fact(c, 'Address')).toHaveText('lgal-test-b-e4f5.local');
  });
});
