// The recorded region (specs/krate-demo-phase9/plan.md section 3.7; FR-022, FR-026): the editor's client rectangle on
// the primary monitor, sizes rounded down to even.

import type { RecorderRegion } from './ffmpeg-recorder.ts';
import type { WindowMeasurement } from './win32-query.ts';

export function editorRegion(
  m: WindowMeasurement,
): { ok: true; region: RecorderRegion } | { ok: false; category: 'window_closed' | 'window_off_output'; message: string } {
  const { client, primary } = m;
  if (!m.found || client === undefined) {
    return { ok: false, category: 'window_closed', message: 'no editor window with the given title was found' };
  }
  // `onPrimary` is the measurement's "client area wholly on the primary monitor" (window-rect.mjs:57-66, plan 3.6).
  if (m.onPrimary !== true || primary === undefined) {
    return {
      ok: false,
      category: 'window_off_output',
      message: 'the editor client area is not wholly on the primary monitor',
    };
  }
  if (m.dxgiPrimaryOutput === undefined || m.dxgiPrimaryOutput === null) {
    return {
      ok: false,
      category: 'window_off_output',
      message: 'no DXGI output of adapter 0 shows the primary monitor',
    };
  }
  return {
    ok: true,
    region: {
      outputIdx: m.dxgiPrimaryOutput,
      offsetX: client.x - primary.left,
      offsetY: client.y - primary.top,
      width: client.w - (client.w % 2),
      height: client.h - (client.h % 2),
    },
  };
}

/** Position and size of two client rectangles (FR-023, FR-047). */
export function sameRectangle(
  a: NonNullable<WindowMeasurement['client']>,
  b: NonNullable<WindowMeasurement['client']>,
): boolean {
  return a.x === b.x && a.y === b.y && a.w === b.w && a.h === b.h;
}
