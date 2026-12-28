// Finding an element's area in a dark and a light picture: specs/krate-demo-phase23/plan.md section 3.5 (FR-027),
// tasks.md T040. Proves SC-006.

import { describe, expect, it } from 'vitest';

import { findArea } from '../../src/capture/area.ts';
import type { Area, AreaResult } from '../../src/capture/area.ts';
import { seededRandom } from '../helpers/capture-frames.ts';

type Size = Parameters<typeof findArea>[2];
interface Pair { readonly dark: Uint8Array; readonly light: Uint8Array; readonly size: Size }

/** Black and white of the limited range, as `measure_dark` and `measure_light` are recorded. */
const BLACK = 16;
const WHITE = 235;
const NOISE = 4;
/** The editor around the element: black, white and grey tiles, the same in both pictures. */
const TILES = [BLACK, WHITE, 60, 128, 200] as const;
const TILE = 37;
const SMALL: Size = { width: 120, height: 90 };

const SIZES: readonly Size[] = [
  { width: 960, height: 600 },
  { width: 1200, height: 750 },
  { width: 1920, height: 1200 },
];

/** Writes `valueAt` into the rectangle, each pixel with its own noise. */
function paint(plane: Uint8Array, size: Size, area: Area, valueAt: (x: number, y: number) => number, random: () => number): void {
  for (let y = area.y; y < area.y + area.height; y++) {
    for (let x = area.x; x < area.x + area.width; x++) {
      const noise = Math.floor(random() * (2 * NOISE + 1)) - NOISE;
      plane[y * size.width + x] = valueAt(x, y) + noise;
    }
  }
}

const tileAt = (x: number, y: number): number =>
  TILES[(Math.floor(x / TILE) + 2 * Math.floor(y / TILE)) % TILES.length] ?? BLACK;

/** Both pictures show the editor in the rectangle, each with its own noise. */
function paintEditor(pair: Pair, area: Area, random: () => number): void {
  paint(pair.dark, pair.size, area, tileAt, random);
  paint(pair.light, pair.size, area, tileAt, random);
}

/** The element: black in the dark picture, white in the light one. */
function paintElement(pair: Pair, area: Area, random: () => number): void {
  paint(pair.dark, pair.size, area, () => BLACK, random);
  paint(pair.light, pair.size, area, () => WHITE, random);
}

function editorPair(size: Size, random: () => number): Pair {
  const pixels = size.width * size.height;
  const pair: Pair = { dark: new Uint8Array(pixels), light: new Uint8Array(pixels), size };
  paintEditor(pair, { x: 0, y: 0, ...size }, random);
  return pair;
}

/** SC-006: one at each edge, one of 8 px, one as large as the frame, and random ones up to 20. */
function rectangles({ width, height }: Size, random: () => number): readonly Area[] {
  const between = (low: number, high: number): number => low + Math.floor(random() * (high - low + 1));
  const areas: Area[] = [
    { x: 0, y: 200, width: 91, height: 45 },
    { x: width - 91, y: 200, width: 91, height: 45 },
    { x: 300, y: 0, width: 91, height: 45 },
    { x: 300, y: height - 45, width: 91, height: 45 },
    { x: 411, y: 303, width: 8, height: 8 },
    { x: 0, y: 0, width, height },
  ];
  while (areas.length < 20) {
    const w = between(8, Math.floor(width / 2));
    const h = between(8, Math.floor(height / 2));
    areas.push({ x: between(0, width - w), y: between(0, height - h), width: w, height: h });
  }
  return areas;
}

/** A small grey pair without noise, for the cases that count single pixels. */
function plainPair(area?: Area): Pair {
  const pixels = SMALL.width * SMALL.height;
  const pair: Pair = { dark: new Uint8Array(pixels).fill(128), light: new Uint8Array(pixels).fill(128), size: SMALL };
  if (area !== undefined) paintElement(pair, area, () => 0.5);
  return pair;
}

const find = (pair: Pair): AreaResult => findArea(pair.dark, pair.light, pair.size);

function setPixel(pair: Pair, plane: 'dark' | 'light', x: number, y: number, value: number): void {
  pair[plane][y * pair.size.width + x] = value;
}

/** The refusal's word. A refusal holds nothing else, and no digit (FR-033). */
function refusal(result: AreaResult): string {
  if (result.found) throw new Error('an area was found');
  expect(Object.keys(result).sort()).toEqual(['found', 'why']);
  expect(JSON.stringify(result)).not.toMatch(/\d/);
  return result.why;
}

describe('findArea finds the rectangle exactly (SC-006)', () => {
  it.each(SIZES)('20 rectangles in $width x $height with noise', (size) => {
    const random = seededRandom(size.width);
    const pair = editorPair(size, random);
    const areas = rectangles(size, random);
    expect(areas).toHaveLength(20);
    for (const area of areas) {
      paintElement(pair, area, random);
      expect(find(pair)).toEqual({ found: true, area });
      paintEditor(pair, area, random);
    }
  });

  it('the limits 40 and 215 count, 41 and 214 do not', () => {
    const area: Area = { x: 20, y: 10, width: 30, height: 20 };
    const withValues = (dark: number, light: number): AreaResult => {
      const pair = plainPair();
      for (let y = area.y; y < area.y + area.height; y++) {
        for (let x = area.x; x < area.x + area.width; x++) {
          setPixel(pair, 'dark', x, y, dark);
          setPixel(pair, 'light', x, y, light);
        }
      }
      return find(pair);
    };
    expect(withValues(40, 215)).toEqual({ found: true, area });
    expect(refusal(withValues(41, 215))).toBe('no_filled_rectangle');
    expect(refusal(withValues(40, 214))).toBe('no_filled_rectangle');
  });

  it('exactly 98 % of the box is enough, one pixel less is not', () => {
    const area: Area = { x: 20, y: 10, width: 10, height: 10 };
    const pair = plainPair(area);
    setPixel(pair, 'dark', 24, 14, 128);
    setPixel(pair, 'light', 25, 15, 128);
    expect(find(pair)).toEqual({ found: true, area });
    setPixel(pair, 'dark', 26, 16, 128);
    expect(refusal(find(pair))).toBe('not_filled');
  });
});

describe('findArea refuses what is no filled rectangle (FR-027)', () => {
  const area: Area = { x: 20, y: 10, width: 40, height: 30 };

  it('no element in either picture', () => {
    expect(refusal(find(editorPair(SMALL, seededRandom(1))))).toBe('no_filled_rectangle');
  });

  it('one picture only', () => {
    const shown = plainPair(area);
    const without = plainPair();
    expect(refusal(findArea(shown.dark, without.light, SMALL))).toBe('no_filled_rectangle');
    expect(refusal(findArea(without.dark, shown.light, SMALL))).toBe('no_filled_rectangle');
  });

  it('rounded corners that take over 2 % of the box', () => {
    const pair = plainPair(area);
    const radius = 10; // the four corners leave out about 7 %
    for (let y = 0; y < area.height; y++) {
      for (let x = 0; x < area.width; x++) {
        const dx = Math.max(radius - x - 0.5, x + 0.5 - (area.width - radius), 0);
        const dy = Math.max(radius - y - 0.5, y + 0.5 - (area.height - radius), 0);
        if (Math.hypot(dx, dy) > radius) setPixel(pair, 'dark', area.x + x, area.y + y, 128);
      }
    }
    expect(refusal(find(pair))).toBe('not_filled');
  });

  it('a second changed spot far away', () => {
    const pair = plainPair(area);
    setPixel(pair, 'dark', 110, 80, BLACK);
    setPixel(pair, 'light', 110, 80, WHITE);
    expect(refusal(find(pair))).toBe('not_filled');
  });

  it.each([
    { width: 7, height: 8 },
    { width: 8, height: 7 },
    { width: 1, height: 1 },
  ])('a side below 8 px: $width x $height', (small) => {
    expect(refusal(find(plainPair({ x: 20, y: 10, ...small })))).toBe('too_small');
  });

  it('a buffer that does not fit the size', () => {
    const { dark, light } = plainPair(area);
    expect(refusal(findArea(dark.subarray(1), light, SMALL))).toBe('wrong_size');
    expect(refusal(findArea(dark, light.subarray(1), SMALL))).toBe('wrong_size');
    expect(refusal(findArea(dark, light, { width: SMALL.width, height: SMALL.height + 1 }))).toBe('wrong_size');
  });
});
