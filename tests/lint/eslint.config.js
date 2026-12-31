// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// ESLint for the web UI of the core and of the devices. The UI has no build step, so a misspelt
// name or a missing import only shows in the browser; this finds it before. From the root of the
// core, in a device with components/lgal_core/ before tests/lint and with the folder of its web UI:
//   npm ci --prefix tests/lint
//   tests/lint/node_modules/.bin/eslint -c tests/lint/eslint.config.js www/ui optional/*/www
import js from '@eslint/js';
import globals from 'globals';

export default [
  { ignores: ['**/vendor/**'] },
  {
    files: ['**/*.js'],
    languageOptions: {
      ecmaVersion: 2023,
      sourceType: 'module',
      globals: { ...globals.browser },
    },
    rules: {
      ...js.configs.recommended.rules,
      'no-unused-vars': ['error', { args: 'none', caughtErrors: 'none' }],
    },
  },
];
