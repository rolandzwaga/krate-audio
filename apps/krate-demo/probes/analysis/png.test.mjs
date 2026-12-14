// Tests for png.mjs: encodePng (specs/krate-demo-phase1 plan §3.7, task T019). The file is taken apart with
// zlib.crc32 and zlib.inflateSync, so the check does not depend on the encoder's own helpers.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import zlib from 'node:zlib';

import { encodePng } from './png.mjs';

const SIGNATURE = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
const W = 4;
const H = 3;
const RGBA = Uint8Array.from({ length: W * H * 4 }, (_, i) => (i * 37 + 11) & 0xff);

function chunks(png) {
  const out = [];
  let p = 8;
  while (p < png.length) {
    const len = png.readUInt32BE(p);
    const type = png.subarray(p + 4, p + 8).toString('latin1');
    const data = png.subarray(p + 8, p + 8 + len);
    const crc = png.readUInt32BE(p + 8 + len);
    out.push({ type, data, crc, typeAndData: png.subarray(p + 4, p + 8 + len) });
    p += 12 + len;
  }
  assert.equal(p, png.length, 'chunks end exactly at the end of the file');
  return out;
}

test('encodePng starts with the PNG signature', () => {
  const png = encodePng(RGBA, W, H);
  assert.deepEqual(Array.from(png.subarray(0, 8)), SIGNATURE);
});

test("each chunk's CRC equals zlib.crc32(type + data)", () => {
  const cs = chunks(encodePng(RGBA, W, H));
  assert.deepEqual(cs.map((c) => c.type), ['IHDR', 'IDAT', 'IEND']);
  for (const c of cs) assert.equal(c.crc, zlib.crc32(c.typeAndData), c.type);
});

test('IHDR is 4 x 3, bit depth 8, colour type 6', () => {
  const ihdr = chunks(encodePng(RGBA, W, H))[0];
  assert.equal(ihdr.data.length, 13);
  assert.equal(ihdr.data.readUInt32BE(0), 4);
  assert.equal(ihdr.data.readUInt32BE(4), 3);
  assert.equal(ihdr.data[8], 8);
  assert.equal(ihdr.data[9], 6);
  assert.deepEqual(Array.from(ihdr.data.subarray(10, 13)), [0, 0, 0]);
});

test('zlib.inflateSync(IDAT) gives the rows, each prefixed by filter byte 0, equal to the input', () => {
  const idat = chunks(encodePng(RGBA, W, H)).find((c) => c.type === 'IDAT');
  const raw = zlib.inflateSync(idat.data);
  const stride = W * 4;
  assert.equal(raw.length, H * (stride + 1));
  for (let y = 0; y < H; y++) {
    const row = raw.subarray(y * (stride + 1), (y + 1) * (stride + 1));
    assert.equal(row[0], 0, `filter byte of row ${y}`);
    assert.deepEqual(Array.from(row.subarray(1)), Array.from(RGBA.subarray(y * stride, (y + 1) * stride)));
  }
});

test('encodePng refuses a buffer whose length is not w * h * 4', () => {
  assert.throws(() => encodePng(RGBA.subarray(1), W, H), /length/);
});
