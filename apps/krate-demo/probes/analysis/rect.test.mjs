// Tests for analysis/rect.mjs: control rects in client-area pixels (specs/krate-demo-phase1, T022, FR-034, SC-033).
// The expected rects are plan §1.1's control table, whose origins are plugins/profundum/resources/editor.uidesc
// lines 135, 138, 148, 149, 166, 174, 184, 191, 193 and 199.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { clientRect } from './rect.mjs';

const header = { name: 'header', x: 0, y: 0, source: 'editor.uidesc:135' };
const pageMain = { name: 'page-main', x: 0, y: 56, source: 'editor.uidesc:148' };
const massGroup = { name: 'mass-group', x: 8, y: 8, source: 'editor.uidesc:149' };
const morphAnchor = { name: 'morph-anchor', x: 8, y: 332, source: 'editor.uidesc:174' };
const morphBand = { name: 'morph-band', x: 308, y: 0, source: 'editor.uidesc:184' };
const morphChain = [pageMain, morphAnchor, morphBand];

const controls = [
  {
    label: 'VoiceMode',
    chain: [header, { name: 'VoiceMode', x: 170, y: 24, source: 'editor.uidesc:138' }],
    size: { w: 120, h: 24 },
    rect: [170, 24, 120, 24],
  },
  {
    label: 'MacroWeight',
    chain: [pageMain, massGroup, { name: 'MacroWeight', x: 640, y: 46, source: 'editor.uidesc:166' }],
    size: { w: 40, h: 40 },
    rect: [648, 110, 40, 40],
  },
  {
    label: 'MorphPosition slider',
    chain: [...morphChain, { name: 'MorphPosition slider', x: 28, y: 70, source: 'editor.uidesc:191' }],
    size: { w: 476, h: 24 },
    rect: [344, 458, 476, 24],
  },
  {
    label: 'MorphPosition read-out',
    chain: [...morphChain, { name: 'MorphPosition read-out', x: 532, y: 72, source: 'editor.uidesc:193' }],
    size: { w: 96, h: 20 },
    rect: [848, 460, 96, 20],
  },
  {
    label: 'MorphEditTarget',
    chain: [...morphChain, { name: 'MorphEditTarget', x: 8, y: 172, source: 'editor.uidesc:199' }],
    size: { w: 120, h: 24 },
    rect: [324, 560, 120, 24],
  },
];

for (const c of controls) {
  test(`clientRect ${c.label} at zoom 1, scale 1`, () => {
    const r = clientRect({ chain: c.chain, size: c.size, zoom: 1, scale: 1 });
    assert.deepEqual([r.x, r.y, r.w, r.h], c.rect);
  });
}

test('clientRect MacroWeight at zoom 1.5, scale 2', () => {
  const r = clientRect({ chain: controls[1].chain, size: controls[1].size, zoom: 1.5, scale: 2 });
  assert.deepEqual([r.x, r.y, r.w, r.h], [1944, 330, 120, 120]);
});

test('clientRect arithmetic names every factor', () => {
  const c = controls[3];
  const r = clientRect({ chain: c.chain, size: c.size, zoom: 1.5, scale: 2 });
  assert.equal(typeof r.arithmetic, 'string');
  for (const o of c.chain) {
    assert.ok(r.arithmetic.includes(o.name), `names ${o.name}`);
    assert.ok(r.arithmetic.includes(`(${o.x},${o.y})`), `gives ${o.name}'s origin`);
    assert.ok(r.arithmetic.includes(o.source), `cites ${o.source}`);
  }
  assert.ok(r.arithmetic.includes('size (96,20)'));
  assert.ok(r.arithmetic.includes('zoom 1.5'));
  assert.ok(r.arithmetic.includes('scale 2'));
});

test('clientRect rounds only at the end', () => {
  // 0.25 + 0.25 summed first is 0.5, times 3 = 1.5 -> 2; rounding each origin first would give 0.
  const r = clientRect({ chain: [{ name: 'a', x: 0.25, y: 0 }, { name: 'b', x: 0.25, y: 0 }], size: { w: 1, h: 1 }, zoom: 3, scale: 1 });
  assert.equal(r.x, 2);
});

test('clientRect refuses an empty chain or a non-positive factor', () => {
  const size = { w: 1, h: 1 };
  assert.throws(() => clientRect({ chain: [], size, zoom: 1, scale: 1 }), /chain/);
  assert.throws(() => clientRect({ chain: [header], size, zoom: 0, scale: 1 }), /zoom/);
  assert.throws(() => clientRect({ chain: [header], size, zoom: 1, scale: -1 }), /scale/);
});
