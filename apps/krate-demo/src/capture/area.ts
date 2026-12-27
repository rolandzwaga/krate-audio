// The place of an element in the recorded picture, read from a dark and a light picture of it
// (specs/krate-demo-phase23/plan.md section 3.5; FR-027). Pure.

type Size = { readonly width: number; readonly height: number };

/** Whole pixels of the recorded picture. */
export interface Area { readonly x: number; readonly y: number; readonly width: number; readonly height: number }

export type AreaResult =
  | { readonly found: true; readonly area: Area }
  /** `why` names no place (FR-033). */
  | { readonly found: false; readonly why: 'no_filled_rectangle' | 'not_filled' | 'too_small' | 'wrong_size' };

/** A pixel of the element is at most this in the dark picture and at least that in the light one. */
const DARK_MAX = 40;
const LIGHT_MIN = 215;
const MIN_SIDE = 8;
const MIN_FILLED_PERCENT = 98;

/** Two luma pictures of `size`, limited range as FFmpeg's `extractplanes=y` gives them. */
export function findArea(dark: Uint8Array, light: Uint8Array, size: Size): AreaResult {
  const pixels = size.width * size.height;
  if (dark.length !== pixels || light.length !== pixels) return { found: false, why: 'wrong_size' };

  let left = size.width;
  let right = -1;
  let top = size.height;
  let bottom = -1;
  let filled = 0;
  for (let y = 0, i = 0; y < size.height; y++) {
    for (let x = 0; x < size.width; x++, i++) {
      if ((dark[i] ?? 0) > DARK_MAX || (light[i] ?? 0) < LIGHT_MIN) continue;
      filled++;
      if (x < left) left = x;
      if (x > right) right = x;
      if (y < top) top = y;
      bottom = y;
    }
  }
  if (filled === 0) return { found: false, why: 'no_filled_rectangle' };

  // The box of all counting pixels: a second changed spot makes it larger and so less filled.
  const area: Area = { x: left, y: top, width: right - left + 1, height: bottom - top + 1 };
  if (area.width < MIN_SIDE || area.height < MIN_SIDE) return { found: false, why: 'too_small' };
  if (filled * 100 < area.width * area.height * MIN_FILLED_PERCENT) return { found: false, why: 'not_filled' };
  return { found: true, area };
}
