// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Checks for a whole page, for the core and the devices: is it accessible, does it fit on a phone.
// Both return the problems as a list of texts.
import AxeBuilder from '@axe-core/playwright';

// Accessibility (axe-core, WCAG 2.1 A/AA): contrast, names of buttons and fields, roles. axe compares
// the colours of texts only, so the borders of the fields are checked here. what names the page in the
// problems; exclude: what is greyed out on purpose (inactive, WCAG 1.4.3 exception).
export async function accessibility(page, what, exclude = []) {
  const axe = new AxeBuilder({ page }).withTags(['wcag2a', 'wcag2aa', 'wcag21a', 'wcag21aa']);
  for (const selector of exclude) axe.exclude(selector);
  const found = (await axe.analyze()).violations.map(v => `${what}: ${v.id} (${v.impact}) ${v.help}\n` +
    v.nodes.slice(0, 5).map(n => `    ${n.target.join(' ')}  ${n.failureSummary.split('\n').slice(1).join(' ').trim()}`).join('\n'));
  return [...found, ...(await page.evaluate(faintBorders)).map(f => `${what}: ${f}`)];
}

// The border shows where an empty field or a switch that is off is: at least 3:1 to the field itself
// and to the card around it (WCAG 1.4.11). An amount has its border around the field and the unit.
function faintBorders() {
  const channel = v => (v /= 255) <= .03928 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4;
  const light = c => {
    const [r, g, b] = c.match(/[\d.]+/g).map(v => channel(Number(v)));
    return .2126 * r + .7152 * g + .0722 * b + .05;
  };
  const ratio = (a, b) => Math.max(light(a), light(b)) / Math.min(light(a), light(b));
  const probe = document.body.appendChild(document.createElement('i'));
  probe.style.background = 'var(--card)';
  const card = getComputedStyle(probe).backgroundColor;
  probe.remove();
  const faint = new Set();
  for (const el of document.querySelectorAll('input, select')) {
    const toggle = el.matches('.switch input');
    if (el.disabled || !el.checkVisibility() || (toggle ? el.checked : /radio|checkbox/.test(el.type))) continue;
    const box = el.closest('.amount') || el, s = getComputedStyle(box);
    const r = s.borderTopStyle === 'solid' ? Math.min(ratio(s.borderTopColor, s.backgroundColor), ratio(s.borderTopColor, card)) : 1;
    if (r < 3) faint.add(`border of ${toggle ? 'a switch' : box === el ? el.localName : 'an amount'} only ${r.toFixed(2)}:1`);
  }
  return [...faint];
}

// Page wider than the screen, or a button, chip or tab whose text does not fit
export const overflow = page => page.evaluate(() => {
  const out = [];
  const de = document.documentElement;
  if (de.scrollWidth > de.clientWidth) out.push(`page ${de.scrollWidth} > ${de.clientWidth} px`);
  for (const el of document.querySelectorAll('button, .chip, nav a, .seg > *, label, h1, h2')) {
    if (!el.offsetParent) continue;
    const name = `${el.tagName.toLowerCase()} "${el.textContent.trim().slice(0, 40)}"`;
    if (el.scrollWidth > el.clientWidth + 1 && getComputedStyle(el).overflowX !== 'visible') out.push('cut off: ' + name);
    // rows that scroll sideways on purpose may reach past the edge
    let box = el.parentElement;
    while (box && !['auto', 'scroll'].includes(getComputedStyle(box).overflowX)) box = box.parentElement;
    if (!box && el.getBoundingClientRect().right > de.clientWidth + 1) out.push('off screen: ' + name);
  }
  return out;
});
