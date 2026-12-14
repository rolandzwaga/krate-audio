// Tests for image-pair.mjs: countDiff and the controlled image pair verdict of FR-031 checks 3 and 4
// (specs/krate-demo-phase1 plan §3.7, task T019).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { countDiff, judgeImagePair } from './image-pair.mjs';

function solid(w, h, v) {
  const rgba = new Uint8Array(w * h * 4);
  for (let i = 0; i < rgba.length; i += 4) {
    rgba[i] = v;
    rgba[i + 1] = v;
    rgba[i + 2] = v;
    rgba[i + 3] = 255;
  }
  return { w, h, rgba };
}

function clone(img) {
  return { w: img.w, h: img.h, rgba: Uint8Array.from(img.rgba) };
}

// Adds delta to channel `ch` of every pixel in the rect.
function paint(img, rect, ch, delta) {
  for (let y = rect.y; y < rect.y + rect.h; y++) {
    for (let x = rect.x; x < rect.x + rect.w; x++) img.rgba[(y * img.w + x) * 4 + ch] += delta;
  }
}

const RECT = { x: 4, y: 4, w: 8, h: 8 };

test('countDiff counts a pixel when any channel differs by more than 8 (9 counts, 8 does not)', () => {
  const a = solid(4, 4, 100);
  const b8 = clone(a);
  b8.rgba[0] += 8;
  assert.equal(countDiff(a, b8), 0);
  const b9 = clone(a);
  b9.rgba[(1 * 4 + 2) * 4 + 1] -= 9; // pixel (2, 1), green channel down by 9
  assert.equal(countDiff(a, b9), 1);
  // Several channels of one pixel differing still count that pixel once.
  const many = clone(a);
  many.rgba[4] += 20;
  many.rgba[5] += 20;
  many.rgba[6] += 20;
  assert.equal(countDiff(a, many), 1);
});

test('countDiff counts only inside the rect when one is given', () => {
  const a = solid(16, 16, 50);
  const b = clone(a);
  paint(b, { x: 0, y: 0, w: 2, h: 2 }, 0, 30); // outside RECT
  paint(b, { x: 5, y: 5, w: 3, h: 1 }, 2, 30); // inside RECT
  assert.equal(countDiff(a, b), 7);
  assert.equal(countDiff(a, b, RECT), 3);
});

test('countDiff refuses images of different size', () => {
  assert.throws(() => countDiff(solid(4, 4, 0), solid(4, 3, 0)), /size/);
});

test('change inside rect, clean no-change → pass', () => {
  const nc1 = solid(16, 16, 60);
  const nc2 = clone(nc1);
  const after = clone(nc2);
  paint(after, { x: 4, y: 4, w: 5, h: 4 }, 1, 40); // 20 pixels
  const r = judgeImagePair(nc1, nc2, after, RECT);
  assert.deepEqual(r, { noChangeCount: 0, changeCount: 20, verdict: 'pass' });
});

test('change of fewer than 20 pixels → fail', () => {
  const nc1 = solid(16, 16, 60);
  const after = clone(nc1);
  paint(after, { x: 4, y: 4, w: 8, h: 2 }, 1, 40); // 16 pixels
  const r = judgeImagePair(nc1, clone(nc1), after, RECT);
  assert.equal(r.changeCount, 16);
  assert.equal(r.verdict, 'fail');
});

test('change only outside rect → fail', () => {
  const nc1 = solid(16, 16, 60);
  const nc2 = clone(nc1);
  const after = clone(nc2);
  paint(after, { x: 0, y: 0, w: 16, h: 4 }, 0, 40);
  const r = judgeImagePair(nc1, nc2, after, RECT);
  assert.deepEqual(r, { noChangeCount: 0, changeCount: 0, verdict: 'fail' });
});

test('no-change pair differs → inconclusive, with both counts', () => {
  const nc1 = solid(16, 16, 60);
  const nc2 = clone(nc1);
  paint(nc2, { x: 6, y: 6, w: 2, h: 1 }, 2, 12); // 2 pixels, a redraw inside the rect
  const after = clone(nc2);
  paint(after, { x: 4, y: 8, w: 8, h: 4 }, 0, 40); // 32 pixels
  const r = judgeImagePair(nc1, nc2, after, RECT);
  assert.deepEqual(r, { noChangeCount: 2, changeCount: 32, verdict: 'inconclusive' });
});
