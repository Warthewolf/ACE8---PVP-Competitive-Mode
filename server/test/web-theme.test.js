'use strict';
// Browser check of the light / dark theme (public/theme.js): follows the system setting until the visitor picks one,
// the switch flips it and is remembered, the admin page shares it, and theme.js runs under the site's CSP
// (skipped when Playwright is not installed).
const test = require('node:test');
const assert = require('node:assert');
const { setup } = require('./helpers');

let chromium = null;
try { ({ chromium } = require('playwright')); } catch { /* optional */ }

test('website: dark mode follows the system, the switch flips and remembers it', { skip: !chromium && 'playwright not installed', timeout: 60000 }, async () => {
  const env = await setup();
  const browser = await chromium.launch();
  try {
    const ctx = await browser.newContext({ colorScheme: 'dark' });
    const page = await ctx.newPage();
    const errors = [];
    page.on('pageerror', (e) => errors.push(e.message));
    page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
    const theme = () => page.evaluate(() => document.documentElement.dataset.theme);
    const sheetBg = () => page.evaluate(() => getComputedStyle(document.querySelector('.sheet')).backgroundColor);
    const toggle = page.locator('.gnav [data-theme-toggle]');
    const becomes = (t) => page.waitForFunction((x) => document.documentElement.dataset.theme === x, t, { timeout: 5000 });

    // No choice saved: the system setting wins, and a change to it applies at once.
    await page.goto(env.url + '/#/leaderboard');
    await page.waitForSelector('#view .sheet');
    assert.equal(await theme(), 'dark');
    assert.equal(await sheetBg(), 'rgb(19, 23, 27)');
    assert.equal(await toggle.getAttribute('aria-label'), 'Switch to light mode');
    await page.emulateMedia({ colorScheme: 'light' });
    await becomes('light');
    assert.equal(await sheetBg(), 'rgb(250, 250, 250)');
    assert.equal(await toggle.getAttribute('aria-label'), 'Switch to dark mode');

    // The switch flips it, saves the choice, and the choice outlasts a reload and a system change.
    await toggle.click();
    assert.equal(await theme(), 'dark');
    assert.equal(await page.evaluate(() => localStorage.getItem('rvng-theme')), 'dark');
    await page.reload();
    await page.waitForSelector('#view .sheet');
    assert.equal(await theme(), 'dark', 'a saved choice beats the system setting (still light)');

    // The admin page has the switch too and uses the same saved choice.
    await page.goto(env.url + '/admin.html');
    assert.equal(await theme(), 'dark');
    await page.locator('.gnav [data-theme-toggle]').click();
    assert.equal(await theme(), 'light');
    assert.equal(await page.evaluate(() => localStorage.getItem('rvng-theme')), 'light');

    assert.deepEqual(errors, [], 'theme.js must load under the CSP without errors');
  } finally { await browser.close(); await env.close(); }
});
