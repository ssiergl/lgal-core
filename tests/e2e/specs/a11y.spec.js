// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Every page and the dialogs are accessible, in the light and the dark theme (checks.js)
import { accessibility } from '../checks.js';
import { card, expect, fillLogin, open, proMode, test, unlockForTab } from '../fixtures.js';

for (const theme of ['light', 'dark']) {
  test(`@axe the pages of the web UI (${theme})`, async ({ page }) => {
    await page.emulateMedia({ colorScheme: theme });
    await open(page);
    await proMode(page);
    const found = [];
    for (const hash of ['#/', '#/settings', '#/maintenance', '#/engineering']) {
      await open(page, hash);
      if (hash === '#/settings') await expect(card(page, 'Display')).toBeVisible();  // it is loaded after the others
      found.push(...await accessibility(page, hash));
    }
    await unlockForTab(page);
    await page.reload();  // the page is on #/engineering already
    await expect(card(page, 'Update source')).toBeVisible();
    found.push(...await accessibility(page, '#/engineering (unlocked)'));
    await open(page, '#/maintenance');
    await card(page, 'Restart').getByRole('button', { name: 'Restart' }).click();
    await expect(page.getByRole('alertdialog')).toBeVisible();
    found.push(...await accessibility(page, 'confirmation'));
    expect(found.join('\n')).toBe('');
  });
}

for (const theme of ['light', 'dark']) {
  test.describe('without a sign-in', () => {
    test.use({ signedIn: false });

    test(`@axe sign-in and maintenance page (${theme})`, async ({ page }) => {
      await page.emulateMedia({ colorScheme: theme });
      await page.goto('login?next=recovery');
      await expect(page.locator('#l_pw')).toBeVisible();
      const found = await accessibility(page, '/login');
      await fillLogin(page);
      await expect(page.locator('#info tr').first()).toBeVisible();
      found.push(...await accessibility(page, '/recovery'));
      expect(found.join('\n')).toBe('');
    });
  });

  test.describe('before the setup', () => {
    test.use({ signedIn: false, state: { FACTORY: '1' } });

    test(`@axe setup, first step (${theme})`, async ({ page }) => {
      await page.emulateMedia({ colorScheme: theme });
      await page.goto('setup');
      await expect(page.locator('#langs button').first()).toBeVisible();
      expect((await accessibility(page, '/setup')).join('\n')).toBe('');
    });
  });
}

test('@axe the check sees what is wrong', async ({ page }) => {
  await open(page, '#/settings');
  await page.addStyleTag({ content: 'input { border-color: #ddd !important; } h1 { color: #888 !important; background: #999 !important; }' });
  const found = (await accessibility(page, 'settings')).join('\n');
  expect(found).toContain('settings: color-contrast');
  expect(found).toMatch(/settings: border of (input|a switch) only/);
});
