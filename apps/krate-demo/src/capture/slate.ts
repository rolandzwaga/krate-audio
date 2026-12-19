// The sync slate, format 1 (specs/krate-demo-phase9/plan.md section 3.8, PD2, PD7; FR-030, FR-031, FR-035, SC-003).
//
// PD2: a 16 x 10 grid over the whole client area (column c spans [floor(c*W/16), floor((c+1)*W/16)), rows likewise),
// black and white only. The 48 ring cells are white when (r + c) is odd; the 112 interior cells, row-major, carry 56
// Manchester bits (1 = white then black): the 32-bit token, CRC-16/CCITT-FALSE over its four bytes big-endian, and the
// format marker 0xA5, most significant bit first. `host/tests/data/slate-pattern-golden.json` holds slateCells of five
// tokens; the C++ encoder (`host/src/slate_pattern.h`) reads the same file.
//
// PD7: the finder reads one limited-range luma frame. Step 1 decodes the full-frame grid (inner-half cell means
// against 126, the measured Y of mid-grey); step 2 fits the grid lines to the frame when step 1 did not give a pure
// full-frame hit and the frame may hold a displaced or resized slate. Positions live in memory and in the take log
// only (DS9).

import type { FailureCategory } from './types.ts';

export const SLATE_FORMAT = 1;

const COLUMNS = 16;
const ROWS = 10;
const CELL_COUNT = COLUMNS * ROWS;
const DATA_COLUMNS = COLUMNS - 2;
const DATA_BITS = 56;
const FORMAT_MARKER = 0xa5;
/** PD2: white when the cell's mean Y is at least this (the measured Y of #808080; the 16 / 235 midpoint is 125.5). */
const WHITE_THRESHOLD = 126;
/** PD7 step 1: every cell's share of pixels on its decided side. */
const MIN_PURITY = 0.98;
/** PD7 step 2: a fitted grid decodes only with every data cell and this many ring cells at least half inside. */
const MIN_RING_INSIDE = 40;
/** PD7 cost rule: step 2 runs on a failed step 1 only with this many ring cells matching. */
const MIN_RING_MATCHES_TO_LOCATE = 32;
/** `mayHoldResizedSlate`: near black and near white, 4 code values inside PD2's measured 16 and 235. */
const NEAR_BLACK = 20;
const NEAR_WHITE = 231;
const MIN_EXTREME_SHARE = 0.1;

function isRing(r: number, c: number): boolean {
  return r === 0 || r === ROWS - 1 || c === 0 || c === COLUMNS - 1;
}

function ringColour(r: number, c: number): number {
  return (r + c) % 2 === 1 ? 1 : 0;
}

function checkToken(token: number): void {
  if (!Number.isInteger(token) || token < 0 || token > 0xffffffff) {
    throw new RangeError(`slate token ${String(token)} is not an unsigned 32-bit integer`);
  }
}

function checkSize(width: number, height: number): void {
  if (!Number.isInteger(width) || !Number.isInteger(height) || width < COLUMNS || height < ROWS) {
    throw new RangeError(`slate size ${String(width)} x ${String(height)} is not integer or below ${String(COLUMNS)} x ` +
      String(ROWS));
  }
}

function tokenBytes(token: number): Uint8Array {
  return Uint8Array.of((token >>> 24) & 0xff, (token >>> 16) & 0xff, (token >>> 8) & 0xff, token & 0xff);
}

/** CRC-16/CCITT-FALSE: polynomial 0x1021, initial 0xFFFF, no reflection, no final XOR (check value 0x29B1). */
export function crc16CcittFalse(bytes: Uint8Array): number {
  let crc = 0xffff;
  for (const byte of bytes) {
    crc ^= byte << 8;
    for (let i = 0; i < 8; i += 1) crc = (crc & 0x8000) !== 0 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
  }
  return crc;
}

/** The cell index of data cell k (0..111), row-major over the 14 x 8 interior. */
function dataCellIndex(k: number): number {
  return (1 + Math.floor(k / DATA_COLUMNS)) * COLUMNS + 1 + (k % DATA_COLUMNS);
}

/** 160 entries, 1 = white, row-major. */
export function slateCells(token: number): Uint8Array {
  checkToken(token);
  const cells = new Uint8Array(CELL_COUNT);
  for (let r = 0; r < ROWS; r += 1) {
    for (let c = 0; c < COLUMNS; c += 1) if (isRing(r, c)) cells[r * COLUMNS + c] = ringColour(r, c);
  }
  const crc = crc16CcittFalse(tokenBytes(token));
  const bits: number[] = [];
  for (let i = 31; i >= 0; i -= 1) bits.push(Math.floor(token / 2 ** i) % 2);
  for (let i = 15; i >= 0; i -= 1) bits.push((crc >>> i) & 1);
  for (let i = 7; i >= 0; i -= 1) bits.push((FORMAT_MARKER >>> i) & 1);
  bits.forEach((bit, i) => {
    cells[dataCellIndex(2 * i)] = bit;
    cells[dataCellIndex(2 * i + 1)] = 1 - bit;
  });
  return cells;
}

/** Tests and SC-010: the pattern as opaque BGRA, W x H, row-major. */
export function renderSlateBgra(token: number, width: number, height: number): Uint8Array {
  checkSize(width, height);
  const cells = slateCells(token);
  const stride = width * 4;
  const out = new Uint8Array(stride * height);
  const line = new Uint8Array(stride);
  for (let r = 0; r < ROWS; r += 1) {
    for (let c = 0; c < COLUMNS; c += 1) {
      const v = cells[r * COLUMNS + c] === 1 ? 255 : 0;
      for (let x = Math.floor((c * width) / COLUMNS); x < Math.floor(((c + 1) * width) / COLUMNS); x += 1) {
        line.fill(v, x * 4, x * 4 + 3);
        line[x * 4 + 3] = 255;
      }
    }
    for (let y = Math.floor((r * height) / ROWS); y < Math.floor(((r + 1) * height) / ROWS); y += 1) {
      out.set(line, y * stride);
    }
  }
  return out;
}

// BT.601 luma into the limited range: Y = 16 + 219 * (0.299 R + 0.587 G + 0.114 B) / 255.
const K_R = (219 * 0.299) / 255;
const K_G = (219 * 0.587) / 255;
const K_B = (219 * 0.114) / 255;

/** BT.601 limited, rounded (SC-003, amendment A-2): BGRA in, one Y byte per pixel out; alpha is ignored. */
export function bgraToLimitedLuma(bgra: Uint8Array): Uint8Array {
  if (bgra.length % 4 !== 0) throw new RangeError(`BGRA length ${String(bgra.length)} is not a multiple of 4`);
  const out = new Uint8Array(bgra.length / 4);
  const n = out.length;
  for (let i = 0, p = 0; i < n; i += 1, p += 4) {
    // Rounded half up: the sum is positive, so truncating sum + 0.5 equals Math.round.
    out[i] = (16.5 + K_R * (bgra[p + 2] ?? 0) + K_G * (bgra[p + 1] ?? 0) + K_B * (bgra[p] ?? 0)) | 0;
  }
  return out;
}

export interface SlateHit { readonly found: boolean; readonly token?: number;
  readonly position?: { readonly x: number; readonly y: number }; readonly size?: { readonly width: number; readonly height: number };
  readonly purityOk?: boolean }

/** A grid placed in the frame: its top-left corner (may be outside the frame) and its size. */
interface Grid { readonly x: number; readonly y: number; readonly width: number; readonly height: number }

interface GridRead {
  /** Ring cells whose decided colour matches PD2 (only cells at least half inside count). */
  readonly ringMatches: number;
  /** The token when the error check passed, else null. */
  readonly token: number | null;
  /** Every counted cell's purity is at least 0.98 (computed only when the error check passed). */
  readonly purityOk: boolean;
}

function span(index: number, divisions: number, origin: number, extent: number): [number, number] {
  return [origin + Math.floor((index * extent) / divisions), origin + Math.floor(((index + 1) * extent) / divisions)];
}

/**
 * PD7's decode on any grid: each cell at least half inside the frame is decided by its inner-half mean (clipped to the
 * frame) against 126; the error check needs every data cell and at least 40 ring cells inside, every inside ring cell
 * matching, every Manchester pair differing, the marker and the CRC.
 */
function readGrid(luma: Uint8Array, width: number, height: number, grid: Grid): GridRead {
  const colour = new Int8Array(CELL_COUNT).fill(-1); // -1: less than half inside, not decided
  let ringMatches = 0;
  let ringInside = 0;
  let dataInside = true;
  for (let r = 0; r < ROWS; r += 1) {
    const [y0, y1] = span(r, ROWS, grid.y, grid.height);
    const cy0 = Math.max(y0, 0);
    const cy1 = Math.min(y1, height);
    for (let c = 0; c < COLUMNS; c += 1) {
      const [x0, x1] = span(c, COLUMNS, grid.x, grid.width);
      const cx0 = Math.max(x0, 0);
      const cx1 = Math.min(x1, width);
      const inside = cx1 > cx0 && cy1 > cy0 && 2 * (cx1 - cx0) * (cy1 - cy0) >= (x1 - x0) * (y1 - y0);
      if (!inside) {
        if (!isRing(r, c)) dataInside = false;
        continue;
      }
      // The inner half: the middle 50 % in each axis (at 60-px cells, [15, 45)), clipped to the frame.
      const ix0 = Math.max(x0 + Math.floor((x1 - x0) / 4), 0);
      const ix1 = Math.min(x1 - Math.floor((x1 - x0) / 4), width);
      const iy0 = Math.max(y0 + Math.floor((y1 - y0) / 4), 0);
      const iy1 = Math.min(y1 - Math.floor((y1 - y0) / 4), height);
      let sum = 0;
      for (let y = iy0; y < iy1; y += 1) {
        for (let x = ix0, i = y * width + ix0; x < ix1; x += 1, i += 1) sum += luma[i] ?? 0;
      }
      const count = Math.max(ix1 - ix0, 0) * Math.max(iy1 - iy0, 0);
      const decided = count > 0 && sum >= WHITE_THRESHOLD * count ? 1 : 0;
      colour[r * COLUMNS + c] = decided;
      if (isRing(r, c)) {
        ringInside += 1;
        if (decided === ringColour(r, c)) ringMatches += 1;
      }
    }
  }
  const failed: GridRead = { ringMatches, token: null, purityOk: false };
  if (!dataInside || ringInside < MIN_RING_INSIDE || ringMatches !== ringInside) return failed;

  let token = 0;
  let crc = 0;
  let marker = 0;
  for (let i = 0; i < DATA_BITS; i += 1) {
    const first = colour[dataCellIndex(2 * i)];
    const second = colour[dataCellIndex(2 * i + 1)];
    if (first === second) return failed;
    const bit = first === 1 ? 1 : 0;
    if (i < 32) token = token * 2 + bit;
    else if (i < 48) crc = crc * 2 + bit;
    else marker = marker * 2 + bit;
  }
  if (marker !== FORMAT_MARKER || crc !== crc16CcittFalse(tokenBytes(token))) return failed;

  return { ringMatches, token, purityOk: gridPurityOk(luma, width, height, grid, colour) };
}

/** PD7 step 1's purity: over each decided cell's whole area inside the frame, the share on its decided side. */
function gridPurityOk(luma: Uint8Array, width: number, height: number, grid: Grid, colour: Int8Array): boolean {
  for (let r = 0; r < ROWS; r += 1) {
    const [y0, y1] = span(r, ROWS, grid.y, grid.height);
    for (let c = 0; c < COLUMNS; c += 1) {
      const decided = colour[r * COLUMNS + c];
      if (decided === -1 || decided === undefined) continue;
      const [x0, x1] = span(c, COLUMNS, grid.x, grid.width);
      const cx0 = Math.max(x0, 0);
      const cx1 = Math.min(x1, width);
      let agree = 0;
      let total = 0;
      for (let y = Math.max(y0, 0); y < Math.min(y1, height); y += 1) {
        for (let x = cx0, i = y * width + cx0; x < cx1; x += 1, i += 1) {
          if (((luma[i] ?? 0) >= WHITE_THRESHOLD ? 1 : 0) === decided) agree += 1;
        }
        total += cx1 - cx0;
      }
      if (agree < MIN_PURITY * total) return false;
    }
  }
  return true;
}

interface AxisFit { readonly origin: number; readonly extent: number }

/**
 * PD7 step 2's fit along one axis: the (origin, extent) maximizing the profile summed over the grid's inner lines
 * origin + floor(k * extent / divisions), k = 1 .. divisions - 1, with origin in (-n, n) and extent `n` alone or every
 * extent of [ceil(n/2), 2n]. A tie goes to the fit whose outer edges (origin and origin + extent) carry more changes
 * (that settles extent against extent + 1, whose inner lines coincide when divisions divides extent), then to the
 * origin nearest 0 (a slate at the frame's edge has no edge change there: (0, 768) and (1, 767) share their inner
 * lines), then to the first found.
 */
function fitAxis(profile: Int32Array, n: number, divisions: number, extents: 'same' | 'all'): AxisFit {
  // The profile padded with zeros so origin + offset never needs a bounds check: index i of the frame is padded[i + n].
  const padded = new Int32Array(4 * n + 1);
  padded.set(profile, n);
  const offsets = new Int32Array(divisions - 1);
  let best = { origin: 0, extent: n, score: -1, edges: -1 };
  const first = extents === 'same' ? n : Math.ceil(n / 2);
  const last = extents === 'same' ? n : 2 * n;
  for (let extent = first; extent <= last; extent += 1) {
    for (let k = 1; k < divisions; k += 1) offsets[k - 1] = Math.floor((k * extent) / divisions);
    for (let origin = 1 - n; origin < n; origin += 1) {
      const base = origin + n;
      let score = 0;
      for (const offset of offsets) score += padded[base + offset] ?? 0;
      if (score < best.score) continue;
      const edges = (padded[base] ?? 0) + (padded[base + extent] ?? 0);
      if (score > best.score || edges > best.edges ||
        (edges === best.edges && Math.abs(origin) < Math.abs(best.origin))) best = { origin, extent, score, edges };
    }
  }
  return { origin: best.origin, extent: best.extent };
}

/**
 * The fit and its one-cell aliases. With equal cells a grid one cell off scores like the true one (it trades its last
 * inner line for the slate's outer edge), so the error check, not the score, picks among them.
 */
function axisCandidates(fit: AxisFit, divisions: number): number[] {
  const steps = [Math.floor(fit.extent / divisions), Math.ceil(fit.extent / divisions)];
  return [...new Set([fit.origin, ...steps.flatMap((s) => [fit.origin - s, fit.origin + s])])];
}

/** P(x) and Q(y) of PD7 step 2 over the frame binarized at 126. */
function changeProfiles(luma: Uint8Array, width: number, height: number): { columns: Int32Array; rows: Int32Array } {
  const columns = new Int32Array(width); // P(x): rows where (x, y) differs from (x - 1, y)
  const rows = new Int32Array(height); // Q(y): columns where (x, y) differs from (x, y - 1)
  let previous = new Uint8Array(width);
  let current = new Uint8Array(width);
  for (let y = 0; y < height; y += 1) {
    const row = y * width;
    let changes = 0;
    for (let x = 0; x < width; x += 1) {
      const b = (luma[row + x] ?? 0) >= WHITE_THRESHOLD ? 1 : 0;
      current[x] = b;
      if (x > 0 && b !== current[x - 1]) columns[x] = (columns[x] ?? 0) + 1;
      if (y > 0 && b !== previous[x]) changes += 1;
    }
    rows[y] = changes;
    [previous, current] = [current, previous];
  }
  return { columns, rows };
}

/**
 * PD7 step 2: fit the grid lines at the frame's own size first and decode on the fit (and its aliases); only when no
 * same-size grid decodes, fit over every extent of [W/2, 2W] x [H/2, 2H] and decode on that. The error check of PD2
 * (ring, Manchester, marker, CRC) decides; a fitted grid needs every data cell and 40 ring cells at least half inside.
 */
function locateSlate(luma: Uint8Array, width: number, height: number): SlateHit | null {
  const { columns, rows } = changeProfiles(luma, width, height);
  for (const extents of ['same', 'all'] as const) {
    const fx = fitAxis(columns, width, COLUMNS, extents);
    const fy = fitAxis(rows, height, ROWS, extents);
    for (const y of axisCandidates(fy, ROWS)) {
      for (const x of axisCandidates(fx, COLUMNS)) {
        const grid: Grid = { x, y, width: fx.extent, height: fy.extent };
        const read = readGrid(luma, width, height, grid);
        if (read.token === null) continue;
        return { found: true, token: read.token, position: { x, y }, size: { width: grid.width, height: grid.height },
          purityOk: read.purityOk };
      }
    }
  }
  return null;
}

/**
 * A frame that may hold a slate of another size: at least a tenth of its pixels near black (Y <= 20) and a tenth near
 * white (Y >= 231). A slate the size search can find covers at least a quarter of the frame, half of its cells black
 * and half white (PD2: 24 of the 48 ring cells, and every Manchester pair one of each), so each share is near an
 * eighth or more. PD7's ring rule cannot flag it: a resized slate leaves 22 to 26 of the full-frame grid's 48 ring
 * cells matching, the same as content (seeded noise or flat grey: 24).
 */
function mayHoldResizedSlate(luma: Uint8Array): boolean {
  let dark = 0;
  let light = 0;
  for (const y of luma) {
    if (y <= NEAR_BLACK) dark += 1;
    else if (y >= NEAR_WHITE) light += 1;
  }
  return dark >= MIN_EXTREME_SHARE * luma.length && light >= MIN_EXTREME_SHARE * luma.length;
}

/**
 * PD7. `'full'`: step 1 only; a decoded frame is `found` with its token, and with position (0, 0) and the frame's size
 * only when every cell is pure (`purityOk`). `'locate'`: step 1, then step 2 when step 1 did not give a pure hit and
 * the frame is flagged: step 1 decoded with an impure cell, or failed with at least 32 ring cells matching (PD7's cost
 * rule), or `mayHoldResizedSlate`. The result carries the fitted position and size. A found token other than the
 * take's is "not this take's slate" (FR-035): the caller compares.
 */
export function findSlate(luma: Uint8Array, width: number, height: number, mode: 'full' | 'locate'): SlateHit {
  checkSize(width, height);
  if (luma.length !== width * height) {
    throw new RangeError(`luma length ${String(luma.length)} is not ${String(width)} x ${String(height)}`);
  }
  const step1 = readGrid(luma, width, height, { x: 0, y: 0, width, height });
  if (step1.token !== null && step1.purityOk) {
    return { found: true, token: step1.token, position: { x: 0, y: 0 }, size: { width, height }, purityOk: true };
  }
  const flagged = step1.token !== null || step1.ringMatches >= MIN_RING_MATCHES_TO_LOCATE || mayHoldResizedSlate(luma);
  if (mode === 'locate' && flagged) {
    const located = locateSlate(luma, width, height);
    if (located !== null) return located;
  }
  return step1.token === null ? { found: false } : { found: true, token: step1.token, purityOk: false };
}

/**
 * PD7 step 3 (FR-035): the pre-roll slate must cover the whole W x H frame at (0, 0), and the post-roll slate (when
 * given) must sit where the pre-roll slate sat at its size. A size difference is `window_resized`, else a position
 * difference is `window_moved`; null when the slates are where they belong. Both hits must be found and located
 * (`findSlate` with a position and a size).
 */
export function classifySlate(pre: SlateHit, post: SlateHit | null, width: number, height: number):
  Extract<FailureCategory, 'window_moved' | 'window_resized'> | null {
  const placed = (hit: SlateHit, which: string): { x: number; y: number; width: number; height: number } => {
    if (!hit.found || hit.position === undefined || hit.size === undefined) {
      throw new Error(`classifySlate: the ${which} slate was not located`);
    }
    return { ...hit.position, ...hit.size };
  };
  const a = placed(pre, 'pre-roll');
  const compare = (b: { x: number; y: number; width: number; height: number }, w: number, h: number,
    x: number, y: number): 'window_moved' | 'window_resized' | null => {
    if (b.width !== w || b.height !== h) return 'window_resized';
    if (b.x !== x || b.y !== y) return 'window_moved';
    return null;
  };
  const preFault = compare(a, width, height, 0, 0);
  if (preFault !== null || post === null) return preFault;
  return compare(placed(post, 'post-roll'), a.width, a.height, a.x, a.y);
}
