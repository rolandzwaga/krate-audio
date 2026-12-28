// Tests for render-pair.mjs: the controlled render pair of FR-031 check 2 and the schedule-relative null of FR-037 /
// FR-042 (specs/krate-demo-phase1, T018; SC-003, SC-011, SC-012, PD15).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { judgeRenderPair, alignedNullDb } from './render-pair.mjs';

const SR = 48000;
const CHANGE = 30000; // schedule-relative change sample: more than the 500 ms (24000) pre window
const LEN = 60000; // schedule-relative length: the 500 ms post window ends at 54000

// Deterministic uniform noise in [-amp, amp) (mulberry32).
function noise(n, seed, amp = 0.1) {
  let s = seed >>> 0;
  const out = new Float32Array(n);
  for (let i = 0; i < n; i++) {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    out[i] = (((t ^ (t >>> 14)) >>> 0) / 4294967296 * 2 - 1) * amp;
  }
  return out;
}

// Puts `base` samples of unrelated noise in front of x (a render whose schedule starts at absolute sample `base`).
function padFront(x, base, seed) {
  const out = new Float32Array(base + x.length);
  out.set(noise(base, seed), 0);
  out.set(x, base);
  return out;
}

// Two channels, identical up to CHANGE; after it the "with" render carries a different signal.
function passPair() {
  const withCh = [noise(LEN, 11), noise(LEN, 12)];
  const withoutCh = withCh.map((ch, c) => {
    const other = noise(LEN, 21 + c);
    return Float32Array.from(ch, (v, n) => (n >= CHANGE ? other[n] : v));
  });
  return { withCh, withoutCh };
}

test('differs after only → pass', () => {
  const { withCh, withoutCh } = passPair();
  const r = judgeRenderPair({ withCh, withBase: 0, withoutCh, withoutBase: 0, changeOffset: CHANGE, sr: SR });
  assert.equal(r.verdict, 'pass');
  assert.equal(r.preNullDb, '>= 300');
  assert.equal(typeof r.postNullDb, 'number');
  assert.ok(r.postNullDb < 20, `post ${r.postNullDb}`);
});

test('differs before → fail', () => {
  const { withCh, withoutCh } = passPair();
  // A -30 dB difference over the whole "without" render: the pre window nulls at about 30 dB, below the 60 dB bar.
  const diff = noise(LEN, 31, 0.1 * 10 ** (-30 / 20));
  const dirty = withoutCh.map((ch) => Float32Array.from(ch, (v, n) => v + diff[n]));
  const r = judgeRenderPair({ withCh, withBase: 0, withoutCh: dirty, withoutBase: 0, changeOffset: CHANGE, sr: SR });
  assert.equal(r.verdict, 'fail');
  assert.equal(typeof r.preNullDb, 'number');
  assert.ok(r.preNullDb > 25 && r.preNullDb < 35, `pre ${r.preNullDb}`);
});

test('no difference after the change → fail', () => {
  const { withCh } = passPair();
  const same = withCh.map((ch) => Float32Array.from(ch));
  const r = judgeRenderPair({ withCh, withBase: 0, withoutCh: same, withoutBase: 0, changeOffset: CHANGE, sr: SR });
  assert.equal(r.verdict, 'fail');
  assert.equal(r.postNullDb, '>= 300');
});

test('the worse channel is reported', () => {
  const { withCh, withoutCh } = passPair();
  // Channel 0 is clean before the change; channel 1 differs there by -40 dB: the pair fails on channel 1.
  const diff = noise(LEN, 41, 0.1 * 10 ** (-40 / 20));
  const mixed = [withoutCh[0], Float32Array.from(withoutCh[1], (v, n) => v + diff[n])];
  const r = judgeRenderPair({ withCh, withBase: 0, withoutCh: mixed, withoutBase: 0, changeOffset: CHANGE, sr: SR });
  assert.equal(r.verdict, 'fail');
  assert.equal(typeof r.preNullDb, 'number');
  assert.ok(r.preNullDb > 35 && r.preNullDb < 45, `pre ${r.preNullDb}`);
});

test('bases differ by 7 × 256', () => {
  const { withCh, withoutCh } = passPair();
  const withBase = 256;
  const withoutBase = withBase + 7 * 256;
  const withPadded = withCh.map((ch, c) => padFront(ch, withBase, 51 + c));
  const withoutPadded = withoutCh.map((ch, c) => padFront(ch, withoutBase, 61 + c));
  const r = judgeRenderPair({
    withCh: withPadded, withBase, withoutCh: withoutPadded, withoutBase, changeOffset: CHANGE, sr: SR,
  });
  assert.equal(r.verdict, 'pass');
  assert.equal(r.preNullDb, '>= 300');
  assert.ok(r.postNullDb < 20, `post ${r.postNullDb}`);
  assert.equal(r.withBase, withBase);
  assert.equal(r.withoutBase, withoutBase);
  // Teeth: the same padded renders read at absolute samples (both bases taken as equal) do not null before the change.
  const wrong = judgeRenderPair({
    withCh: withPadded, withBase, withoutCh: withoutPadded, withoutBase: withBase, changeOffset: CHANGE, sr: SR,
  });
  assert.equal(wrong.verdict, 'fail');
});

test('judgeRenderPair rejects a pre window that starts before the render', () => {
  const { withCh, withoutCh } = passPair();
  assert.throws(
    () => judgeRenderPair({ withCh, withBase: 0, withoutCh, withoutBase: 0, changeOffset: 1000, sr: SR }),
    RangeError,
  );
});

test('judgeRenderPair rejects renders with different channel counts', () => {
  const { withCh, withoutCh } = passPair();
  assert.throws(
    () => judgeRenderPair({ withCh, withBase: 0, withoutCh: [withoutCh[0]], withoutBase: 0, changeOffset: CHANGE, sr: SR }),
    RangeError,
  );
});

test('alignedNullDb of a signal against itself shifted by a known base difference', () => {
  const s = noise(SR, 71);
  const aBase = 3 * 256;
  const bBase = 10 * 256;
  const a = padFront(s, aBase, 72);
  const b = padFront(s, bBase, 73);
  assert.equal(alignedNullDb({ a, aBase, b, bBase, startOffset: 0, len: s.length }), '>= 300');
  assert.equal(alignedNullDb({ a, aBase, b, bBase, startOffset: 1000, len: 4800 }), '>= 300');
  // Teeth: read with equal bases, the same two signals are misaligned and null poorly.
  const misaligned = alignedNullDb({ a, aBase, b, bBase: aBase, startOffset: 0, len: s.length });
  assert.equal(typeof misaligned, 'number');
  assert.ok(misaligned < 10, `misaligned ${misaligned}`);
});

test('alignedNullDb rejects a window past the end of either signal', () => {
  const a = noise(1000, 81);
  const b = noise(1200, 82);
  assert.throws(() => alignedNullDb({ a, aBase: 0, b, bBase: 300, startOffset: 0, len: 1000 }), RangeError);
});
