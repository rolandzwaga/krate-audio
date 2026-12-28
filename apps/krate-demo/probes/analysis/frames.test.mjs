// Tests for frames.mjs: the FR-035 frame-difference detector, frame statistics and content shares
// (specs/krate-demo-phase1 plan §3.7, task T020, SC-003). All noise comes from a seeded PRNG, so every case is
// deterministic.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import {
  frameDiff,
  calibrateThreshold,
  firstChangedFrame,
  identicalShare,
  frameStats,
  contentShares,
} from './frames.mjs';

function mulberry32(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function gaussian(rnd) {
  let u = 0;
  while (u === 0) u = rnd();
  const v = rnd();
  return Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * v);
}

const clamp8 = (v) => Math.max(0, Math.min(255, v));

// 300 gray 32 x 32 frames at 128 with Gaussian noise (sigma 2 per pixel); from frame `stepFrame` a +40 step on the
// top-left `block` x `block` square. `diffs[i]` is frame i against frame i - 1; diffs[0] is null.
function noisySequence({ seed, stepFrame, block }) {
  const rnd = mulberry32(seed);
  const size = 32;
  const frames = [];
  for (let f = 0; f < 300; f++) {
    const px = new Uint8Array(size * size);
    for (let y = 0; y < size; y++) {
      for (let x = 0; x < size; x++) {
        const step = stepFrame !== null && f >= stepFrame && x < block && y < block ? 40 : 0;
        px[y * size + x] = clamp8(128 + step + Math.round(gaussian(rnd) * 2));
      }
    }
    frames.push(px);
  }
  const diffs = [null];
  for (let i = 1; i < frames.length; i++) diffs.push(frameDiff(frames[i - 1], frames[i]));
  return diffs;
}

// The step block is 16 x 16, not the 8 x 8 the task text names: with sigma 2 over 1024 pixels the no-change diff sums
// to about 2300 and 3 x p99 to about 7300, while an 8 x 8 +40 step adds only about 2560
// (frame 137 measured 4681 to 4776 over three seeds), so FR-035's threshold cannot see it. A 16 x 16 step adds about
// 10240 (measured 11948 to 12013). Reported in the task notes.
const STEP_BLOCK = 16;

test('frameDiff is the sum of absolute channel differences', () => {
  assert.equal(frameDiff(Uint8Array.of(0, 10, 200), Uint8Array.of(5, 4, 255)), 5 + 6 + 55);
  assert.equal(frameDiff(Uint8Array.of(1, 2), Uint8Array.of(1, 2)), 0);
  assert.throws(() => frameDiff(new Uint8Array(2), new Uint8Array(3)), /length/);
});

test('calibrateThreshold is 3 x the nearest-rank 99th percentile', () => {
  const values = Array.from({ length: 100 }, (_, i) => i + 1); // 1..100: rank ceil(99) = 99 -> 99
  assert.equal(calibrateThreshold(values), 3 * 99);
  assert.equal(calibrateThreshold([7]), 21);
  assert.throws(() => calibrateThreshold([]), /empty/);
});

test('step at 137', () => {
  const diffs = noisySequence({ seed: 12345, stepFrame: 137, block: STEP_BLOCK });
  const thr = calibrateThreshold(diffs.slice(1, 101));
  assert.equal(firstChangedFrame(diffs, 101, thr), 137);
});

test('noise only -> none', () => {
  const diffs = noisySequence({ seed: 12345, stepFrame: null, block: STEP_BLOCK });
  const thr = calibrateThreshold(diffs.slice(1, 101));
  assert.equal(firstChangedFrame(diffs, 101, thr), null);
});

test('repeats counted', () => {
  const frames = [new Uint8Array(16).fill(100)];
  const copies = new Set([3, 4, 9, 12, 17, 20, 21, 22, 30, 38, 44, 49]);
  for (let i = 1; i < 50; i++) {
    const prev = frames[i - 1];
    frames.push(copies.has(i) ? prev.slice() : prev.map((v) => (v + 40) & 0xff));
  }
  const diffs = [null];
  for (let i = 1; i < frames.length; i++) diffs.push(frameDiff(frames[i - 1], frames[i]));
  assert.equal(identicalShare(diffs, 0), 12 / 49);
});

test('frameStats against the wall clock', () => {
  const s = frameStats(3600, 60.0, 60);
  assert.equal(s.expected, 3600);
  assert.equal(s.deviationPercent, 0);
  assert.equal(frameStats(3618, 60.0, 60).deviationPercent, 0.5);
});

function lumaFrame(w, h, fill) {
  const data = new Uint8Array(w * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) data[y * w + x] = fill(x, y);
  return { w, h, data };
}

const texture = (x, y) => 40 + ((x * 37 + y * 91) % 200);

test('contentShares, whole frame', () => {
  const frames = [
    ...Array.from({ length: 3 }, () => lumaFrame(64, 64, () => 0)),
    ...Array.from({ length: 2 }, () => lumaFrame(64, 64, () => 128)),
    ...Array.from({ length: 5 }, () => lumaFrame(64, 64, texture)),
  ];
  assert.deepEqual(contentShares(frames), { frames: 10, black: 3, uniform: 5 });
});

test('contentShares, rect', () => {
  const patch = { x: 100, y: 60, w: 16, h: 16 };
  const inPatch = (x, y) => x >= patch.x && x < patch.x + patch.w && y >= patch.y && y < patch.y + patch.h;
  const frames = Array.from({ length: 10 }, () => lumaFrame(200, 200, (x, y) => (inPatch(x, y) ? texture(x, y) : 0)));
  assert.deepEqual(contentShares(frames), { frames: 10, black: 10, uniform: 0 });
  assert.deepEqual(contentShares(frames, { rect: patch }), { frames: 10, black: 0, uniform: 0 });
});
