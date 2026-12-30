// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Supply voltage of a device that measures it: missing (USB power only), too low, not measured
import { card, expect, fact, open, test } from '../fixtures.js';

const cases = [
  { name: 'no supply', volts: '8', banner: /^No supply voltage – the device only has USB power\./, cls: /\berr\b/, value: '8 V · missing' },
  { name: 'supply too low', volts: '18', banner: /^The supply voltage is too low \(18 V\)\.$/, cls: /\bwarn\b/, value: '18 V · too low' },
];

for (const c of cases) {
  test.describe(c.name, () => {
    test.use({ state: { BOARD_REV: '1.1', SUPPLY: c.volts } });

    test(`${c.name}: a banner on every page, the voltage in the maintenance`, async ({ page }) => {
      const banner = page.locator('.banner').filter({ hasText: c.banner });
      for (const hash of ['#/', '#/settings', '#/maintenance']) {
        await open(page, hash);
        await expect(banner).toBeVisible();
      }
      const volts = fact(card(page, 'Device'), 'Supply');
      await expect(volts).toHaveText(c.value);
      await expect(volts).toHaveClass(c.cls);
    });
  });
}

test('a device that does not measure it: no banner, no voltage', async ({ page }) => {
  await open(page, '#/maintenance');
  await expect(fact(card(page, 'Device'), 'Model')).toBeVisible();
  await expect(fact(card(page, 'Device'), 'Supply')).toHaveCount(0);
  await expect(page.locator('.banner')).toHaveCount(0);
});
