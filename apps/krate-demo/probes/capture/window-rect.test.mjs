// Tests for window-rect.mjs regionOnMonitor (pure; spawns nothing): the ddagrab region of the 2026-12-14 ruling.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { regionOnMonitor } from './window-rect.mjs';

const primary = { left: 0, top: 0, right: 2560, bottom: 1600, primary: true };

test('regionOnMonitor: the client area relative to the primary monitor', () => {
  assert.deepEqual(regionOnMonitor({ found: true, client: { x: 400, y: 300, w: 960, h: 600 }, monitor: primary, dpi: 120 }),
    { x: 400, y: 300, w: 960, h: 600 });
  // a primary monitor whose corner is not at 0, 0 (it never is in Windows, but the arithmetic must not assume it)
  assert.deepEqual(regionOnMonitor({ found: true, client: { x: 110, y: 20, w: 10, h: 10 },
    monitor: { left: 100, top: 10, right: 200, bottom: 100, primary: true } }), { x: 10, y: 10, w: 10, h: 10 });
});

test('regionOnMonitor: no window, another monitor, or a client area off the monitor is refused', () => {
  assert.throws(() => regionOnMonitor({ found: false }), /no window/);
  assert.throws(() => regionOnMonitor({ found: true, client: { x: 0, y: 0, w: 960, h: 600 },
    monitor: { ...primary, primary: false } }), /primary/);
  assert.throws(() => regionOnMonitor({ found: true, client: { x: 2000, y: 0, w: 960, h: 600 }, monitor: primary }),
    /not wholly/);
  assert.throws(() => regionOnMonitor({ found: true, client: { x: -5, y: 0, w: 960, h: 600 }, monitor: primary }),
    /not wholly/);
  assert.throws(() => regionOnMonitor({ found: true, client: { x: 0, y: 0, w: 0, h: 600 }, monitor: primary }),
    /not wholly/);
});
