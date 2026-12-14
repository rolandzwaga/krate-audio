// Tests for image.mjs: readBmp (32 bpp, both row orders) and crop (specs/krate-demo-phase1 plan §3.7, task T019).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { readBmp, crop } from './image.mjs';

// 3 x 2 pixels, rows top to bottom, RGBA. Every channel value is distinct so a swapped row or channel shows.
const W = 3;
const H = 2;
const RGBA = Uint8Array.from([
  10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255,
  110, 120, 130, 255, 140, 150, 160, 255, 170, 180, 190, 255,
]);

// A BITMAPFILEHEADER + BITMAPINFOHEADER, 32 bpp, BI_RGB file, pixels stored as BGRA with the unused byte 0 (as GDI
// writes it). topDown stores a negative biHeight and the rows in display order; otherwise the rows are reversed.
function makeBmp(rgba, w, h, topDown) {
  const off = 14 + 40;
  const stride = w * 4;
  const buf = Buffer.alloc(off + stride * h);
  buf.write('BM', 0, 'latin1');
  buf.writeUInt32LE(buf.length, 2);
  buf.writeUInt32LE(off, 10);
  buf.writeUInt32LE(40, 14);
  buf.writeInt32LE(w, 18);
  buf.writeInt32LE(topDown ? -h : h, 22);
  buf.writeUInt16LE(1, 26);
  buf.writeUInt16LE(32, 28);
  buf.writeUInt32LE(0, 30);
  buf.writeUInt32LE(stride * h, 34);
  for (let y = 0; y < h; y++) {
    const fileRow = topDown ? y : h - 1 - y;
    for (let x = 0; x < w; x++) {
      const s = (y * w + x) * 4;
      const d = off + fileRow * stride + x * 4;
      buf[d] = rgba[s + 2];
      buf[d + 1] = rgba[s + 1];
      buf[d + 2] = rgba[s];
      buf[d + 3] = 0;
    }
  }
  return buf;
}

test('readBmp top-down 32 bpp', () => {
  const img = readBmp(makeBmp(RGBA, W, H, true));
  assert.equal(img.w, W);
  assert.equal(img.h, H);
  assert.deepEqual(Array.from(img.rgba), Array.from(RGBA));
});

test('readBmp bottom-up 32 bpp', () => {
  const img = readBmp(makeBmp(RGBA, W, H, false));
  assert.equal(img.w, W);
  assert.equal(img.h, H);
  assert.deepEqual(Array.from(img.rgba), Array.from(RGBA));
});

test('readBmp refuses a file that is not a 32 bpp BMP or is truncated', () => {
  const good = makeBmp(RGBA, W, H, true);
  const notBmp = Buffer.from(good);
  notBmp.write('XX', 0, 'latin1');
  assert.throws(() => readBmp(notBmp), /BMP/);
  const bpp24 = Buffer.from(good);
  bpp24.writeUInt16LE(24, 28);
  assert.throws(() => readBmp(bpp24), /32/);
  assert.throws(() => readBmp(good.subarray(0, good.length - 1)), /truncated/);
});

test('crop of a rect returns the expected bytes', () => {
  const img = { w: W, h: H, rgba: RGBA };
  const c = crop(img, { x: 1, y: 0, w: 2, h: 2 });
  assert.equal(c.w, 2);
  assert.equal(c.h, 2);
  assert.deepEqual(Array.from(c.rgba), [
    40, 50, 60, 255, 70, 80, 90, 255,
    140, 150, 160, 255, 170, 180, 190, 255,
  ]);
  const one = crop(img, { x: 0, y: 1, w: 1, h: 1 });
  assert.deepEqual(Array.from(one.rgba), [110, 120, 130, 255]);
});

test('crop refuses a rect outside the image', () => {
  const img = { w: W, h: H, rgba: RGBA };
  assert.throws(() => crop(img, { x: 2, y: 0, w: 2, h: 1 }), /outside/);
  assert.throws(() => crop(img, { x: 0, y: -1, w: 1, h: 1 }), /outside/);
});
