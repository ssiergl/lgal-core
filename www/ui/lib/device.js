// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// What the device adds to the web UI. Its app.js hands the members it sets to startApp().
export const device = {
  // in the header until the device sent its own name or its model
  name: 'LG Aquatic Life',
  // Pages of the device by their name in the address: #/<name>/<arg> shows view(arg), "home" is the
  // start page. One with an icon (SVG path, 24 x 24) stands in the menu with the text nav.<name>,
  // in this order; for the others nav names the menu entry to mark.
  pages: {},
};
