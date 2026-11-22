'use strict';
// Light / dark theme. Loaded in <head> without defer, so <html data-theme> is set before the first paint (no flash of
// the wrong theme). The visitor's choice is kept in this browser (localStorage 'rvng-theme'); with no choice saved the
// site follows the system setting, live. Any [data-theme-toggle] button flips it.
(() => {
  const KEY = 'rvng-theme';
  const root = document.documentElement;
  const system = matchMedia('(prefers-color-scheme: dark)');
  const saved = () => { try { const v = localStorage.getItem(KEY); return v === 'dark' || v === 'light' ? v : null; } catch { return null; } };
  const current = () => saved() ?? (system.matches ? 'dark' : 'light');
  const label = () => {
    const next = root.dataset.theme === 'dark' ? 'light' : 'dark';
    document.querySelectorAll('[data-theme-toggle]').forEach((b) => {
      b.setAttribute('aria-label', `Switch to ${next} mode`);
      b.title = `Switch to ${next} mode`;
    });
  };
  const apply = (t) => { root.dataset.theme = t; label(); };

  apply(current());
  system.addEventListener('change', () => { if (!saved()) apply(current()); });
  // Another tab changed the choice: follow it here too.
  addEventListener('storage', (e) => { if (e.key === KEY) apply(current()); });
  document.addEventListener('DOMContentLoaded', label);
  document.addEventListener('click', (e) => {
    if (!e.target.closest('[data-theme-toggle]')) return;
    const t = root.dataset.theme === 'dark' ? 'light' : 'dark';
    try { localStorage.setItem(KEY, t); } catch { /* storage blocked: the switch lasts for this page only */ }
    apply(t);
  });
})();
