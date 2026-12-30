// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Configuration of the browser tests (Playwright), the same for the core and for every device. The
// playwright.config.js of a device names the script that starts its mock (tools/mock/server.py):
//
//   import { e2e } from '../../components/lgal_core/tests/e2e/config.js';
//   export default e2e(new URL('../../tools/mock/tank.py', import.meta.url));
//
// Its tests lie in tests/e2e/specs/ and take test, expect and the helpers from fixtures.js of the core.
// Playwright itself is installed once, in the core. From the repository of the device:
//
//   npm ci --prefix components/lgal_core/tests/e2e
//   npx --prefix components/lgal_core/tests/e2e playwright install chromium webkit firefox     (once)
//   npx --prefix components/lgal_core/tests/e2e playwright test -c tests/e2e
import { fileURLToPath } from 'node:url';
import { defineConfig, devices } from '@playwright/test';

// WebKit without a graphics card (Linux CI) cannot keep up with the endless animations of the
// page (reef, bubbles, waves); with less motion asked for, the page stops them. It still draws a
// frame in about a second, and every click waits for two still frames, hence more time per test.
const webkit = { reducedMotion: 'reduce' };
const slow = 90_000;

export function e2e(mock) {
  return defineConfig({
    testDir: './specs',
    // every test has a device of its own (fixtures.js), so they run side by side; not in the CI, where
    // WebKit alone keeps the computer busy (see above)
    fullyParallel: true,
    workers: process.env.CI ? 1 : 4,
    retries: 0,
    reporter: process.env.CI ? [['list'], ['html', { open: 'never', outputFolder: 'report' }]] : 'list',
    outputDir: 'results',
    use: {
      mock: fileURLToPath(mock),
      trace: 'retain-on-failure',
      screenshot: 'only-on-failure',
      locale: 'en-GB',
    },
    // Chromium runs everything; WebKit (Safari, and every browser on an iPhone) runs the same flows
    // except the axe checks, which do not depend on the engine, and so does Firefox (Gecko, still
    // common in Germany). @phone tests run only at phone size; Firefox has no phone mode in
    // Playwright, and few use it on a phone.
    projects: [
      { name: 'desktop', use: devices['Desktop Chrome'], grepInvert: /@phone/ },
      { name: 'phone', use: devices['Pixel 7'], grep: /@phone/ },
      { name: 'safari', use: { ...devices['Desktop Safari'], ...webkit }, grepInvert: /@phone|@axe/, timeout: slow },
      { name: 'iphone', use: { ...devices['iPhone 15'], ...webkit }, grep: /@phone/, timeout: slow },
      { name: 'firefox', use: devices['Desktop Firefox'], grepInvert: /@phone|@axe/ },
    ],
  });
}
