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
  // Component with the cards of the device on the settings page, between sign-in and network; it gets
  // pro (true in the Pro view)
  settings: null,
  // MQTT topics of the device below the base topic, for the list on the settings page, besides those of
  // every device (lgal/ha.h); control: those it listens to when control via MQTT is allowed
  topics: { state: [], control: [] },
  // true while the device is at work and an update has to wait; state is that of lib/store.js
  busy: state => false,
  // Component with the sections of the engineering page, shown while the area is unlocked. It puts
  // UpdateSection (views/engineering.js) among them; without a component the page has that one alone.
  engineering: null,
};
