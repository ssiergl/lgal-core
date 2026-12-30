// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// The pages of the core in the browser, with the device of tests/firmware. From the repository root,
// with a checkout of lgal-brand:
//   npm ci --prefix tests/e2e
//   npx --prefix tests/e2e playwright install chromium webkit firefox     (once)
//   LGAL_BRAND_DIR=<lgal-brand> npx --prefix tests/e2e playwright test -c tests/e2e
// Firefox does not start on every host (macOS 27): firefox.Dockerfile.
import { existsSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { e2e } from './config.js';

// In the repository of a device the brand repository lies beside the core
const brand = resolve(process.env.LGAL_BRAND_DIR || fileURLToPath(new URL('../../../../brand', import.meta.url)));
if (!existsSync(brand + '/web/lgal.css')) throw new Error(`No checkout of lgal-brand in ${brand}: set LGAL_BRAND_DIR`);
process.env.LGAL_BRAND_DIR = brand;

export default e2e(new URL('../firmware/mock.py', import.meta.url));
