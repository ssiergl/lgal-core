// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The pages at phone size (projects "phone" and "iphone"), in every language, because German, French
// or Polish texts are much longer than English ones
import { overflow } from '../checks.js';
import { card, expect, open, proMode, test, unlockForTab } from '../fixtures.js';

// The reload after the unlock cuts off requests the page has just started; WebKit reports them. The
// test device has its own texts in English only.
test.use({ allowErrors: /due to access control checks|Load failed|status of 404 .*\/ui\/lang\// });

for (const lang of ['en', 'de', 'fr', 'es', 'it', 'nl', 'pl', 'tr', 'zh']) {
  test.describe(lang, () => {
    test.use({ state: { LANGUAGE: lang } });

    test(`@phone layout fits (${lang})`, async ({ page }) => {
      await open(page);
      await expect(page.locator('html')).toHaveAttribute('lang', lang);
      await proMode(page);
      const found = [];
      const check = async what => found.push(...(await overflow(page)).map(o => `${what}: ${o}`));
      for (const hash of ['#/', '#/settings', '#/maintenance', '#/engineering']) {
        await open(page, hash);
        await expect(page.locator('main .card').first()).toBeVisible();
        // the card of the display is loaded after the others
        if (hash === '#/settings') await expect(page.getByRole('radio', { name: '75 %' })).toBeVisible();
        await check(hash);
      }
      await unlockForTab(page);
      await page.reload();  // still on #/engineering
      await expect(page.locator('main form.card').nth(1)).toBeVisible();
      await check('#/engineering (unlocked)');
      expect(found.join('\n')).toBe('');
      await expect(page.locator('nav.bottom')).toBeVisible();
    });
  });
}

test('@phone bottom navigation', async ({ page }) => {
  await open(page);
  const bottom = page.locator('nav.bottom');
  await expect(bottom).toBeVisible();
  await expect(page.locator('nav.tabs')).toBeHidden();
  await bottom.getByRole('link', { name: 'Settings' }).click();
  await expect(page.getByRole('heading', { name: 'Settings', level: 1 })).toBeVisible();
  await expect(card(page, 'Time')).toBeVisible();
  await bottom.getByRole('link', { name: 'Overview' }).click();
  await expect(page.getByRole('heading', { name: 'Overview', level: 1 })).toBeVisible();
});
