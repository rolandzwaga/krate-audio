// The sync slate, format 1: specs/krate-demo-phase9/plan.md PD2 (the pattern), PD7 (the finder), section 3.8 and
// section 7.2's `capture-slate.test.ts` row; tasks.md T012; spec SC-003 with amendment A-2 (the software conversion
// is BGRA to limited-range Y, the finder's input). The golden file is the one source of truth both encoders read
// (the C++ half is `KrateDemoHost_SlatePatternGolden`, T034).

import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import {
  bgraToLimitedLuma,
  classifySlate,
  crc16CcittFalse,
  findSlate,
  renderSlateBgra,
  SLATE_FORMAT,
  slateCells,
} from '../../src/capture/slate.ts';
import type { SlateHit } from '../../src/capture/slate.ts';

const GOLDEN_FILE = fileURLToPath(new URL('../../host/tests/data/slate-pattern-golden.json', import.meta.url));
const GOLDEN_TOKENS = [0, 1, 0xffffffff, 0x12345678, 0xa5a5a5a5] as const;

// The five zoom steps of a 960 x 600 editor (plugins/shared/src/ui/editor_zoom.h:28, 1.0 to 2.0).
const ZOOM_SIZES = [
  [960, 600],
  [1200, 750],
  [1440, 900],
  [1680, 1050],
  [1920, 1200],
] as const;

const COLUMNS = 16;
const ROWS = 10;

// ---- test-side helpers, written independently of slate.ts ----------------------------------------------------------

/** mulberry32: a seeded 32-bit PRNG, so the token sample is the same on every run. */
function mulberry32(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return (t ^ (t >>> 14)) >>> 0;
  };
}

function tokenSample(count: number, seed: number): number[] {
  const next = mulberry32(seed);
  return Array.from({ length: count }, () => next());
}

function bigEndian(token: number): Uint8Array {
  return Uint8Array.of((token >>> 24) & 0xff, (token >>> 16) & 0xff, (token >>> 8) & 0xff, token & 0xff);
}

/** CRC-16/CCITT-FALSE one message bit at a time (the textbook shift-register form, unlike slate.ts's byte loop). */
function referenceCrc(bytes: Uint8Array): number {
  let crc = 0xffff;
  for (const byte of bytes) {
    for (let i = 7; i >= 0; i -= 1) {
      const feedback = ((crc >>> 15) & 1) ^ ((byte >>> i) & 1);
      crc = (crc << 1) & 0xffff;
      if (feedback === 1) crc ^= 0x1021;
    }
  }
  return crc;
}

function cellAt(cells: Uint8Array, r: number, c: number): number {
  const v = cells[r * COLUMNS + c];
  if (v === undefined) throw new Error(`no cell (${String(r)}, ${String(c)})`);
  return v;
}

function isRing(r: number, c: number): boolean {
  return r === 0 || r === ROWS - 1 || c === 0 || c === COLUMNS - 1;
}

/** The 112 interior cells, row-major, as PD2 orders the data. */
function dataCells(cells: Uint8Array): number[] {
  const out: number[] = [];
  for (let r = 1; r < ROWS - 1; r += 1) for (let c = 1; c < COLUMNS - 1; c += 1) out.push(cellAt(cells, r, c));
  return out;
}

/** The 56 Manchester bits (1 = white then black), or null when a pair does not differ. */
function manchesterBits(cells: Uint8Array): number[] | null {
  const data = dataCells(cells);
  const bits: number[] = [];
  for (let i = 0; i < data.length; i += 2) {
    const first = data[i];
    const second = data[i + 1];
    if (first === second) return null;
    bits.push(first === 1 ? 1 : 0);
  }
  return bits;
}

function bitsToNumber(bits: readonly number[]): number {
  return bits.reduce((acc, bit) => acc * 2 + bit, 0);
}

function lumaOf(token: number, width: number, height: number): Uint8Array {
  return bgraToLimitedLuma(renderSlateBgra(token, width, height));
}

/** A W x H BGRA frame of flat grey (or seeded noise) with a w x h slate pasted at (x0, y0), clipped by the frame. */
function composedLuma(
  frame: { width: number; height: number },
  slate: { token: number; width: number; height: number; x: number; y: number },
  background: 'grey' | 'noise' = 'grey',
): Uint8Array {
  const out = new Uint8Array(frame.width * frame.height * 4);
  const noise = mulberry32(0x5eed);
  for (let i = 0; i < frame.width * frame.height; i += 1) {
    const v = background === 'grey' ? 40 : noise() & 0xff;
    out[i * 4] = v;
    out[i * 4 + 1] = v;
    out[i * 4 + 2] = v;
    out[i * 4 + 3] = 255;
  }
  const pattern = renderSlateBgra(slate.token, slate.width, slate.height);
  for (let sy = 0; sy < slate.height; sy += 1) {
    const fy = sy + slate.y;
    if (fy < 0 || fy >= frame.height) continue;
    for (let sx = 0; sx < slate.width; sx += 1) {
      const fx = sx + slate.x;
      if (fx < 0 || fx >= frame.width) continue;
      const from = (sy * slate.width + sx) * 4;
      out.set(pattern.subarray(from, from + 4), (fy * frame.width + fx) * 4);
    }
  }
  return bgraToLimitedLuma(out);
}

/** Inverts one cell of the full-frame grid in a luma frame (16 <-> 235). */
function flipCell(luma: Uint8Array, width: number, height: number, r: number, c: number): Uint8Array {
  const out = Uint8Array.from(luma);
  const x0 = Math.floor((c * width) / COLUMNS);
  const x1 = Math.floor(((c + 1) * width) / COLUMNS);
  const y0 = Math.floor((r * height) / ROWS);
  const y1 = Math.floor(((r + 1) * height) / ROWS);
  for (let y = y0; y < y1; y += 1) {
    for (let x = x0; x < x1; x += 1) out[y * width + x] = (out[y * width + x] ?? 0) >= 126 ? 16 : 235;
  }
  return out;
}

/** The interior cell (r, c) of Manchester bit i (PD2: two consecutive data cells, row-major over 14 columns). */
function bitCells(i: number): [[number, number], [number, number]] {
  const k = 2 * i;
  const at = (n: number): [number, number] => [1 + Math.floor(n / 14), 1 + (n % 14)];
  return [at(k), at(k + 1)];
}

interface GoldenFile { format: number; tokens: { token: number; cells: number[] }[] }

// ---- PD2: the pattern ----------------------------------------------------------------------------------------------

describe('PD2 slate pattern, format 1', () => {
  it('SLATE_FORMAT is 1', () => {
    expect(SLATE_FORMAT).toBe(1);
  });

  it('crc16CcittFalse gives the CRC-16/CCITT-FALSE check value 0x29B1 for "123456789"', () => {
    expect(crc16CcittFalse(new TextEncoder().encode('123456789'))).toBe(0x29b1);
    expect(referenceCrc(new TextEncoder().encode('123456789'))).toBe(0x29b1);
  });

  it.each([
    [0, 0x84c0],
    [1, 0x94e1],
    [0xffffffff, 0x1d0f],
    [0x12345678, 0x30ec],
    [0xa5a5a5a5, 0x835b],
  ])('crc16CcittFalse of token %d big-endian is %d', (token, crc) => {
    expect(crc16CcittFalse(bigEndian(token))).toBe(crc);
    expect(referenceCrc(bigEndian(token))).toBe(crc);
  });

  it.each([...GOLDEN_TOKENS, ...tokenSample(20, 7)])('slateCells(%d) follows the ring and data rules', (token) => {
    const cells = slateCells(token);
    expect(cells).toHaveLength(160);
    let ring = 0;
    for (let r = 0; r < ROWS; r += 1) {
      for (let c = 0; c < COLUMNS; c += 1) {
        expect([0, 1]).toContain(cellAt(cells, r, c));
        if (!isRing(r, c)) continue;
        ring += 1;
        expect(cellAt(cells, r, c)).toBe((r + c) % 2 === 1 ? 1 : 0);
      }
    }
    expect(ring).toBe(48);
    const bits = manchesterBits(cells);
    expect(bits).not.toBeNull();
    if (bits === null) return;
    expect(bits).toHaveLength(56);
    expect(bitsToNumber(bits.slice(0, 32))).toBe(token);
    expect(bitsToNumber(bits.slice(32, 48))).toBe(referenceCrc(bigEndian(token)));
    expect(bitsToNumber(bits.slice(48, 56))).toBe(0xa5);
  });

  it('slateCells of the five golden tokens equals host/tests/data/slate-pattern-golden.json', () => {
    const golden = JSON.parse(fs.readFileSync(GOLDEN_FILE, 'utf8')) as GoldenFile;
    expect(golden.format).toBe(SLATE_FORMAT);
    expect(golden.tokens.map((t) => t.token)).toEqual([...GOLDEN_TOKENS]);
    for (const entry of golden.tokens) {
      expect(entry.cells).toHaveLength(160);
      expect(entry.cells).toEqual(Array.from(slateCells(entry.token)));
    }
  });

  it('the golden file is byte-stable: UTF-8 without a BOM, LF only, one final newline', () => {
    const bytes = fs.readFileSync(GOLDEN_FILE);
    expect([bytes[0], bytes[1], bytes[2]]).not.toEqual([0xef, 0xbb, 0xbf]);
    expect(bytes.includes(0x0d)).toBe(false);
    expect(bytes[bytes.length - 1]).toBe(0x0a);
    expect(bytes[bytes.length - 2]).not.toBe(0x0a);
  });

  it('bgraToLimitedLuma maps black to 16, white to 235 and #808080 to 126 (PD2, measured)', () => {
    const bgra = Uint8Array.of(0, 0, 0, 255, 255, 255, 255, 255, 0x80, 0x80, 0x80, 255, 0x80, 0x80, 0x80, 0);
    expect(Array.from(bgraToLimitedLuma(bgra))).toEqual([16, 235, 126, 126]);
  });

  it.each([
    [600, 400],
    [960, 600],
    [128, 80],
  ])('renderSlateBgra at %d x %d tiles the frame with the cells, opaque black and white only', (width, height) => {
    const token = 0x12345678;
    const cells = slateCells(token);
    const bgra = renderSlateBgra(token, width, height);
    expect(bgra).toHaveLength(width * height * 4);
    for (let y = 0; y < height; y += 1) {
      const r = cellOfY(y, height);
      for (let x = 0; x < width; x += 1) {
        // The pixel's cell by PD2's span definition: floor(c*W/16) <= x < floor((c+1)*W/16).
        const v = cellAt(cells, r, cellOfX(x, width)) === 1 ? 255 : 0;
        const at = (y * width + x) * 4;
        if (bgra[at] !== v || bgra[at + 1] !== v || bgra[at + 2] !== v || bgra[at + 3] !== 255) {
          expect({ x, y, b: bgra[at], g: bgra[at + 1], r: bgra[at + 2], a: bgra[at + 3] }).toEqual({ x, y, b: v, g: v,
            r: v, a: 255 });
        }
      }
    }
  });
});

function cellOfX(x: number, width: number): number {
  for (let c = 0; c < COLUMNS; c += 1) if (x < Math.floor(((c + 1) * width) / COLUMNS)) return c;
  return -1;
}

function cellOfY(y: number, height: number): number {
  for (let r = 0; r < ROWS; r += 1) if (y < Math.floor(((r + 1) * height) / ROWS)) return r;
  return -1;
}

// ---- SC-003: decode at the zoom-step sizes -------------------------------------------------------------------------

describe('SC-003 the slate decodes back after the colour conversion', () => {
  const sample = tokenSample(1000, 0x51a7e);
  // The 1 000 tokens in four slices of 250 per size (tasks.md T012), so no case nears the 30 s testTimeout under the
  // gate's load; the first case below proves the slices still cover all 1 000 at every size.
  const SLICE = 250;
  const cases = ZOOM_SIZES.flatMap(([width, height]) =>
    [0, 1, 2, 3].map((slice) => [width, height, slice * SLICE, (slice + 1) * SLICE] as const));

  it('the sample holds 1 000 distinct tokens, and the slices cover it at every size', () => {
    expect(new Set(sample).size).toBe(1000);
    for (const [width, height] of ZOOM_SIZES) {
      const covered = cases.filter((c) => c[0] === width && c[1] === height).flatMap(([, , from, to]) =>
        sample.slice(from, to));
      expect(covered).toEqual(sample);
    }
  });

  it.each(cases)('seeded tokens decode at %d x %d, tokens [%d, %d) of 1 000', (width, height, from, to) => {
    for (const token of sample.slice(from, to)) {
      const hit = findSlate(lumaOf(token, width, height), width, height, 'full');
      if (!hit.found || hit.token !== token || hit.purityOk !== true || hit.position?.x !== 0 ||
        hit.position.y !== 0 || hit.size?.width !== width || hit.size.height !== height) {
        expect({ token, hit }).toEqual({ token, hit: { found: true, token, position: { x: 0, y: 0 },
          size: { width, height }, purityOk: true } });
      }
    }
  });

  it('100 of them decode at 600 x 400 (the fixture editor) as a full-frame hit at (0, 0), size 600 x 400', () => {
    for (const token of sample.slice(0, 100)) {
      const hit = findSlate(lumaOf(token, 600, 400), 600, 400, 'locate');
      expect(hit).toEqual({ found: true, token, position: { x: 0, y: 0 }, size: { width: 600, height: 400 },
        purityOk: true });
    }
  });
});

// ---- SC-003: the error check ---------------------------------------------------------------------------------------

describe('SC-003 the error check', () => {
  const [width, height] = [960, 600];
  const token = 0x0badf00d;
  let cached: Uint8Array | undefined;
  const slateLuma = (): Uint8Array => (cached ??= lumaOf(token, width, height));

  it('the unflipped frame decodes (the control of the flip cases)', () => {
    expect(findSlate(slateLuma(), width, height, 'full')).toMatchObject({ found: true, token });
  });

  it('every single flipped cell of the 160 fails the error check', () => {
    for (let r = 0; r < ROWS; r += 1) {
      for (let c = 0; c < COLUMNS; c += 1) {
        const hit = findSlate(flipCell(slateLuma(), width, height, r, c), width, height, 'full');
        if (hit.found) expect({ r, c, hit }).toEqual({ r, c, hit: { found: false } });
      }
    }
  });

  it('a flipped ring cell and a flipped data cell also fail in locate mode', () => {
    expect(findSlate(flipCell(slateLuma(), width, height, 0, 5), width, height, 'locate').found).toBe(false);
    expect(findSlate(flipCell(slateLuma(), width, height, 4, 7), width, height, 'locate').found).toBe(false);
  });

  it('every one of the 56 bits flipped as a whole Manchester pair fails (token by CRC, CRC, marker)', () => {
    for (let i = 0; i < 56; i += 1) {
      const [[r1, c1], [r2, c2]] = bitCells(i);
      const frame = flipCell(flipCell(slateLuma(), width, height, r1, c1), width, height, r2, c2);
      const hit = findSlate(frame, width, height, 'full');
      if (hit.found) expect({ bit: i, hit }).toEqual({ bit: i, hit: { found: false } });
    }
  });

  it('a slate of another token is found with its own token: "not this take\'s slate"', () => {
    const takeToken = 0x12345678;
    const hit = findSlate(lumaOf(0xa5a5a5a5, width, height), width, height, 'full');
    expect(hit.found).toBe(true);
    expect(hit.token).toBe(0xa5a5a5a5);
    expect(hit.token).not.toBe(takeToken);
  });

  it('content frames (flat grey, seeded noise) are not a slate in either mode', () => {
    const grey = new Uint8Array(width * height).fill(126);
    const next = mulberry32(99);
    const noise = Uint8Array.from({ length: width * height }, () => next() & 0xff);
    for (const frame of [grey, noise]) {
      expect(findSlate(frame, width, height, 'full')).toEqual({ found: false });
      expect(findSlate(frame, width, height, 'locate')).toEqual({ found: false });
    }
  });
});

// ---- SC-003: location and classification (PD7 steps 2 and 3, FR-035) ---------------------------------------------

describe('SC-003 location and classification', () => {
  const W = 960;
  const H = 600;
  const token = 0x600df00d;
  const frame = { width: W, height: H };
  const locate = (slate: { width: number; height: number; x: number; y: number },
    background: 'grey' | 'noise' = 'grey'): SlateHit =>
    findSlate(composedLuma(frame, { token, ...slate }, background), W, H, 'locate');
  const fullFrame = (): SlateHit => locate({ width: W, height: H, x: 0, y: 0 });

  it('a slate covering the whole frame is found at (0, 0) with the size of the frame', () => {
    const full = fullFrame();
    expect(full).toEqual({ found: true, token, position: { x: 0, y: 0 }, size: { width: W, height: H },
      purityOk: true });
    expect(classifySlate(full, null, W, H)).toBeNull();
    expect(classifySlate(full, full, W, H)).toBeNull();
  });

  it('the fixture size: a full-frame slate at 600 x 400 classifies as kept', () => {
    const hit = findSlate(lumaOf(token, 600, 400), 600, 400, 'locate');
    expect(classifySlate(hit, hit, 600, 400)).toBeNull();
  });

  it('a pre-roll slate shifted 10 px right and 6 px down (clipped) is located there: window_moved', () => {
    for (const background of ['grey', 'noise'] as const) {
      const pre = locate({ width: W, height: H, x: 10, y: 6 }, background);
      expect(pre).toMatchObject({ found: true, token, position: { x: 10, y: 6 }, size: { width: W, height: H } });
      expect(classifySlate(pre, null, W, H)).toBe('window_moved');
    }
  });

  it('a pre-roll slate covering less than the frame (shifted out to the top left) is window_moved', () => {
    const pre = locate({ width: W, height: H, x: -8, y: -5 });
    expect(pre).toMatchObject({ found: true, token, position: { x: -8, y: -5 }, size: { width: W, height: H } });
    expect(classifySlate(pre, null, W, H)).toBe('window_moved');
  });

  it('the full-frame decode alone sees a 10 px shift only as an impure hit without a position', () => {
    const hit = findSlate(composedLuma(frame, { token, width: W, height: H, x: 10, y: 0 }), W, H, 'full');
    expect(hit).toEqual({ found: true, token, purityOk: false });
  });

  it.each([
    [768, 480, 0, 0],
    [720, 450, 40, 30],
  ])('a pre-roll slate of another size (%d x %d at %d, %d) is window_resized', (width, height, x, y) => {
    const pre = locate({ width, height, x, y });
    expect(pre).toMatchObject({ found: true, token, position: { x, y }, size: { width, height } });
    expect(classifySlate(pre, null, W, H)).toBe('window_resized');
  });

  it('a post-roll slate 10 px right of the pre-roll slate (clipped by the frame edge) is window_moved', () => {
    const post = locate({ width: W, height: H, x: 10, y: 0 });
    expect(post).toMatchObject({ found: true, token, position: { x: 10, y: 0 }, size: { width: W, height: H } });
    expect(classifySlate(fullFrame(), post, W, H)).toBe('window_moved');
  });

  it('a post-roll slate of another size than the pre-roll slate is window_resized', () => {
    const post = locate({ width: 864, height: 540, x: 0, y: 0 });
    expect(post).toMatchObject({ found: true, token, position: { x: 0, y: 0 }, size: { width: 864, height: 540 } });
    expect(classifySlate(fullFrame(), post, W, H)).toBe('window_resized');
  });
});
