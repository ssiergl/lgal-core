// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The sign-in: with the password, for a while or to stay, and out again
import { adminPassword, expect, fillLogin, get, open, test } from '../fixtures.js';

// WebKit and Firefox report the requests that signing out cuts off
test.use({ allowErrors: /due to access control checks|Load failed|NetworkError when attempting/ });

test('sign out, wrong password, sign in again', async ({ page }) => {
  await open(page, '#/settings');
  await page.getByRole('button', { name: 'Sign out', exact: true }).click();
  await expect(page).toHaveURL(/\/login/);

  // without a session the API answers 401 and pages lead to the sign-in
  expect((await page.request.get('api/v1/system/info')).status()).toBe(401);
  await page.goto('./#/maintenance');
  await expect(page).toHaveURL(/\/login/);

  await fillLogin(page, 'wrong-password');
  await expect(page.locator('#l_msg')).not.toBeEmpty();
  await expect(page).toHaveURL(/\/login/);

  await fillLogin(page);
  await expect(page).not.toHaveURL(/\/login/);
  await expect(page.getByRole('heading', { level: 1 })).toBeVisible();
});

test.describe('from the sign-in page', () => {
  test.use({ signedIn: false });

  test('too many wrong passwords: it asks to wait', async ({ page }) => {
    await page.goto('login');
    const msg = page.locator('#l_msg');
    // five wrong passwords are free, the sixth starts a wait of 1 s (like the firmware)
    for (let i = 0; i < 6; i++) {
      await fillLogin(page, 'wrong-password-' + i);
      await expect(msg).toHaveText('Wrong password');
      await msg.evaluate(e => { e.textContent = ''; });
    }
    await fillLogin(page);
    await expect(msg).toHaveText(/^Too many attempts – please wait [12] s\.$/);
    await expect(page).toHaveURL(/\/login/);

    // after the wait the right password works and resets the count
    await page.waitForTimeout(2100);
    await fillLogin(page);
    await expect(page).not.toHaveURL(/\/login/);
  });

  test('stay signed in, then sign out everywhere', async ({ page }) => {
    await page.goto('login');
    const keep = page.getByRole('checkbox', { name: 'Stay signed in' });
    await expect(keep).not.toBeChecked();  // off unless chosen
    await keep.check();
    await fillLogin(page, adminPassword);
    await expect(page).not.toHaveURL(/\/login/);
    expect((await get(page, 'auth/status')).remember).toBe(true);

    await open(page, '#/settings');
    await expect(page.getByText('This browser stays signed in (90 days after the last visit).')).toBeVisible();
    await page.getByRole('button', { name: 'Sign out everywhere' }).click();
    await page.getByRole('alertdialog').getByRole('button', { name: 'Sign out all' }).click();
    await expect(page).toHaveURL(/\/login/);
    expect((await page.request.get('api/v1/system/info')).status()).toBe(401);
    await expect(keep).toBeChecked();  // the browser remembers the choice
  });
});
