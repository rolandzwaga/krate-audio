// Tests for wav.mjs: readWav / writeWavFloat (specs/krate-demo-phase1, T017; FR-024, FR-015).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { readWav, writeWavFloat } from './wav.mjs';

function ramp(n, scale) {
  const out = new Array(n);
  for (let i = 0; i < n; ++i) out[i] = Math.sin(i * 0.01) * scale + 1e-3 * i / n;
  return out;
}

function chunkOffset(buf, id) {
  for (let off = 12; off + 8 <= buf.length; ) {
    const size = buf.readUInt32LE(off + 4);
    if (buf.toString('latin1', off, off + 4) === id) return off;
    off += 8 + size + (size & 1);
  }
  return -1;
}

test('round trip', () => {
  const L = ramp(1000, 0.5);
  const R = ramp(1000, -0.25);
  const w = readWav(writeWavFloat([L, R], 48000));
  assert.equal(w.sampleRate, 48000);
  assert.equal(w.channels, 2);
  assert.equal(w.formatTag, 3);
  assert.equal(w.bits, 32);
  assert.equal(w.frames, L.length);
  assert.equal(w.truncated, false);
  assert.equal(w.ch.length, 2);
  assert.deepEqual(w.ch[0], Float32Array.from(L));
  assert.deepEqual(w.ch[1], Float32Array.from(R));
});

test('writeWavFloat lays out fmt , fact, data in that order', () => {
  const buf = writeWavFloat([[0, 1], [2, 3]], 48000);
  const fmt = chunkOffset(buf, 'fmt ');
  const fact = chunkOffset(buf, 'fact');
  const data = chunkOffset(buf, 'data');
  assert.ok(fmt === 12 && fmt < fact && fact < data);
  assert.equal(buf.readUInt32LE(fact + 8), 2);
  assert.equal(buf.readUInt16LE(fmt + 8 + 12), 8); // block align
});

test('fact chunk tolerated', () => {
  const L = ramp(300, 0.1);
  const R = ramp(300, 0.2);
  const withFact = readWav(writeWavFloat([L, R], 48000));
  const without = readWav(writeWavFloat([L, R], 48000, { fact: false }));
  assert.equal(chunkOffset(writeWavFloat([L, R], 48000, { fact: false }), 'fact'), -1);
  assert.deepEqual(withFact, without);
});

test('truncated', () => {
  const n = 1000;
  const buf = writeWavFloat([ramp(n, 0.5), ramp(n, 0.5)], 48000);
  // A killed spike leaves the RIFF, fact and data sizes at 0 (FR-015, plan §3.2.5 "WAV").
  buf.writeUInt32LE(0, 4);
  buf.writeUInt32LE(0, chunkOffset(buf, 'fact') + 8);
  buf.writeUInt32LE(0, chunkOffset(buf, 'data') + 4);
  const w = readWav(buf);
  assert.equal(w.truncated, true);
  assert.equal(w.frames, 0);
  assert.equal(w.sampleRate, 48000);
  assert.equal(w.channels, 2);
});

test('rejects PCM', () => {
  const buf = writeWavFloat([[0], [0]], 48000);
  buf.writeUInt16LE(1, chunkOffset(buf, 'fmt ') + 8);
  assert.throws(() => readWav(buf), /IEEE float/);
});

test('rejects a buffer that is not RIFF/WAVE', () => {
  assert.throws(() => readWav(Buffer.from('not a wav file at all')), /RIFF/);
});
