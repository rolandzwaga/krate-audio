// The recorded region's arithmetic: specs/krate-demo-phase9/plan.md section 3.7 (FR-022, FR-026) and tasks.md T014.
// The editor's client rectangle relative to the primary monitor, sizes rounded down to even; off the primary monitor or
// without its DXGI output is `window_off_output`, no window is `window_closed`.

import { describe, expect, it } from 'vitest';

import { editorRegion, sameRectangle } from '../../src/capture/region.ts';
import type { WindowMeasurement } from '../../src/capture/win32-query.ts';

const PRIMARY = { left: 0, top: 0, right: 1920, bottom: 1080 } as const;

function measurement(overrides: Partial<WindowMeasurement> = {}): WindowMeasurement {
  return {
    found: true,
    matches: 1,
    client: { x: 100, y: 50, w: 961, h: 601 },
    primary: PRIMARY,
    onPrimary: true,
    dxgiPrimaryOutput: 0,
    dpi: 96,
    ...overrides,
  };
}

describe('editorRegion (plan 3.7)', () => {
  it('a measurement that found no window is window_closed', () => {
    const r = editorRegion({ found: false, matches: 0 });
    expect(r.ok).toBe(false);
    if (!r.ok) {
      expect(r.category).toBe('window_closed');
      expect(r.message.length).toBeGreaterThan(0);
    }
  });

  it('a client area not wholly on the primary monitor is window_off_output', () => {
    const r = editorRegion(measurement({ onPrimary: false }));
    expect(r.ok).toBe(false);
    if (!r.ok) expect(r.category).toBe('window_off_output');
  });

  it('no DXGI output for the primary monitor is window_off_output', () => {
    const r = editorRegion(measurement({ dxgiPrimaryOutput: null }));
    expect(r.ok).toBe(false);
    if (!r.ok) expect(r.category).toBe('window_off_output');
  });

  it('a client 961 x 601 at (100, 50) on a primary at (0, 0) gives offsets (100, 50) and size 960 x 600', () => {
    expect(editorRegion(measurement())).toEqual({
      ok: true,
      region: { outputIdx: 0, offsetX: 100, offsetY: 50, width: 960, height: 600 },
    });
  });

  it('even sizes stay as they are and the DXGI output index is carried', () => {
    const r = editorRegion(measurement({ client: { x: 0, y: 0, w: 600, h: 400 }, dxgiPrimaryOutput: 1 }));
    expect(r).toEqual({ ok: true, region: { outputIdx: 1, offsetX: 0, offsetY: 0, width: 600, height: 400 } });
  });

  it('offsets are relative to a primary monitor whose left edge is -1920', () => {
    const r = editorRegion(
      measurement({
        client: { x: -1800, y: 40, w: 800, h: 500 },
        primary: { left: -1920, top: 0, right: 0, bottom: 1080 },
      }),
    );
    expect(r).toEqual({ ok: true, region: { outputIdx: 0, offsetX: 120, offsetY: 40, width: 800, height: 500 } });
  });
});

describe('sameRectangle (FR-023, FR-047)', () => {
  const a = { x: 100, y: 50, w: 960, h: 600 } as const;

  it('is true for an equal rectangle', () => {
    expect(sameRectangle(a, { ...a })).toBe(true);
  });

  it.each([
    ['moved 1 px right', { ...a, x: 101 }],
    ['moved 1 px down', { ...a, y: 51 }],
    ['1 px wider', { ...a, w: 961 }],
    ['1 px taller', { ...a, h: 601 }],
  ])('is false when %s', (_label, b) => {
    expect(sameRectangle(a, b)).toBe(false);
  });
});
