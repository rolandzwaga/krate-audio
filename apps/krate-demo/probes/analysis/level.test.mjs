// Tests for level.mjs: RMS, onset detection and null depth (specs/krate-demo-phase1, T018; SC-003, FR-036, FR-037).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { rmsDb, findOnset, nullDepthDb } from './level.mjs';

const SR = 48000;

// Deterministic uniform noise in [-1, 1) (mulberry32), so every run sees the same samples.
function noise(n, seed) {
  let s = seed >>> 0;
  const out = new Float64Array(n);
  for (let i = 0; i < n; i++) {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    out[i] = ((t ^ (t >>> 14)) >>> 0) / 4294967296 * 2 - 1;
  }
  return out;
}

// Scales x so its RMS is exactly `target`.
function scaleToRms(x, target) {
  let sum = 0;
  for (const v of x) sum += v * v;
  const k = target / Math.sqrt(sum / x.length);
  return x.map((v) => v * k);
}

// A sine of `freq` Hz and amplitude `amp` written into a Float32Array of `total` samples from sample `from`.
function sineFrom(total, from, freq, amp) {
  const x = new Float32Array(total);
  for (let n = from; n < total; n++) x[n] = amp * Math.sin((2 * Math.PI * freq * (n - from)) / SR);
  return x;
}

test('rms of a sine', () => {
  // 1 kHz at 48 kHz: 48 samples per period, so one second holds whole periods; RMS 0.1 = amplitude 0.1 * sqrt(2).
  const x = sineFrom(SR, 0, 1000, 0.1 * Math.SQRT2);
  const db = rmsDb(x, 0, SR);
  assert.ok(Math.abs(db - -20) <= 0.01, `rmsDb ${db}`);
});

test('rms of silence is null, never -Infinity', () => {
  assert.equal(rmsDb(new Float32Array(480), 0, 480), null);
});

test('rmsDb rejects a window outside the signal', () => {
  assert.throws(() => rmsDb(new Float32Array(10), 5, 10), RangeError);
});

test('onset exact', () => {
  const x = sineFrom(SR, 4800, 1000, 0.5);
  assert.equal(findOnset(x, 4800, SR), 4800);
});

test('onset on 1 ms grid', () => {
  // Event at 0, sound from 4800 = 100 windows of 48 samples.
  const x = sineFrom(SR, 4800, 1000, 0.5);
  assert.equal(findOnset(x, 0, SR), 4800);
});

test('onset is quantised to the window that first exceeds the threshold', () => {
  // Sound from 4810: the window [4800, 4848) already holds 38 samples of it, well above the -60 dB threshold.
  const x = sineFrom(SR, 4810, 1000, 0.5);
  assert.equal(findOnset(x, 0, SR), 4800);
});

test('denormal ignored', () => {
  const x = sineFrom(SR, 4800, 1000, 0.5);
  x[2400] = 1e-38; // below float32's smallest normal: the -100 dBFS floor keeps it from being an onset
  assert.ok(x[2400] > 0, 'the fixture really holds a non-zero denormal-level sample');
  assert.equal(findOnset(x, 0, SR), 4800);
});

test('onset needs a 40 dB rise over a non-silent pre-event reference', () => {
  // A -20 dBFS tone runs throughout; at 9600 a +30 dB louder tone starts: below the 40 dB rise, so no onset.
  const quiet = sineFrom(SR, 0, 1000, 0.1 * Math.SQRT2);
  const x30 = Float32Array.from(quiet, (v, n) => (n >= 9600 ? v * 10 ** (30 / 20) : v));
  assert.equal(findOnset(x30, 9600, SR), null);
  // The same with a +50 dB jump is found at the event.
  const x50 = Float32Array.from(quiet, (v, n) => (n >= 9600 ? v * 10 ** (50 / 20) : v));
  assert.equal(findOnset(x50, 9600, SR), 9600);
});

test('no onset', () => {
  assert.equal(findOnset(new Float32Array(SR), 0, SR), null);
  assert.equal(findOnset(new Float32Array(SR), 4800, SR), null);
});

test('null depth 70', () => {
  const n = SR;
  const x = scaleToRms(noise(n, 1), 0.1);
  const e = scaleToRms(noise(n, 2), 0.1 * 10 ** (-70 / 20));
  const a = Float32Array.from(x);
  const b = Float32Array.from(x, (v, i) => v + e[i]);
  const depth = nullDepthDb(a, b, 0, n);
  assert.equal(typeof depth, 'number');
  assert.ok(Math.abs(depth - 70) <= 1, `null depth ${depth}`);
});

test('null of identical', () => {
  const a = Float32Array.from(scaleToRms(noise(4800, 3), 0.1));
  const depth = nullDepthDb(a, Float32Array.from(a), 0, a.length);
  assert.equal(depth, '>= 300');
  assert.notEqual(depth, Infinity);
});

test('null depth of a silent reference is null', () => {
  const b = Float32Array.from(noise(480, 4));
  assert.equal(nullDepthDb(new Float32Array(480), b, 0, 480), null);
});

test('null depth reads only its window', () => {
  // Identical in [0, 1000), different after: the window before the difference nulls fully, the one after does not.
  const a = Float32Array.from(scaleToRms(noise(2000, 5), 0.1));
  const b = Float32Array.from(a, (v, i) => (i >= 1000 ? -v : v));
  assert.equal(nullDepthDb(a, b, 0, 1000), '>= 300');
  const after = nullDepthDb(a, b, 1000, 1000);
  assert.ok(Math.abs(after - -20 * Math.log10(2)) < 1e-6, `after ${after}`);
});
