// Tests for snapshot-diff.mjs (specs/krate-demo-phase25 tasks.md T022; plan 8.5; FR-052).
// Run: node --test specs/krate-demo-phase25/evidence/snapshot-diff.test.mjs
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { main } from './snapshot-diff.mjs';

const OUTSIDE = ' (outside /midi and /build)';

/** Writes the two texts below the temporary directory and returns their paths. */
function plant(t, oldText, newText) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p25-diff-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const files = [path.join(dir, 'old.json'), path.join(dir, 'new.json')];
  fs.writeFileSync(files[0], oldText);
  fs.writeFileSync(files[1], newText);
  return files;
}

function run(argv) {
  const lines = [];
  const code = main({ argv, print: (line) => lines.push(line) });
  return { code, lines };
}

const diff = (t, before, after) => run(plant(t, JSON.stringify(before), JSON.stringify(after)));

test('added, removed and changed members under /midi and /build: each path once, sorted, exit 0', (t) => {
  const { code, lines } = diff(t,
    { plugin: { name: 'P' }, midi: { gone: 1 }, build: { version: '1', same: true, sdk: 'a' } },
    { plugin: { name: 'P' }, midi: { controllers: [{ cc: 1 }] }, build: { version: '2', same: true, sdk: 'a' } });
  assert.equal(code, 0);
  assert.deepEqual(lines, [
    '/build/version changed',
    '/midi/controllers added',
    '/midi/gone removed',
    'snapshot-diff: 3 paths differ, 0 outside /midi and /build',
  ]);
});

test('a member that is new as a whole is one path, not one for each value in it', (t) => {
  const { code, lines } = diff(t, { build: {} }, { build: {}, midi: { a: [1, 2], b: { c: 3 } } });
  assert.equal(code, 0);
  assert.deepEqual(lines, ['/midi added', 'snapshot-diff: 1 path differs, 0 outside /midi and /build']);
});

test('a path outside the two is named as such and gives 1, also beside allowed ones', (t) => {
  const { code, lines } = diff(t, { build: { v: 1 }, parameters: [{ id: 1 }] }, { build: { v: 2 }, parameters: [{ id: 2 }] });
  assert.equal(code, 1);
  assert.deepEqual(lines, [
    '/build/v changed',
    `/parameters/0/id changed${OUTSIDE}`,
    'snapshot-diff: 2 paths differ, 1 outside /midi and /build',
  ]);
});

test('/midi and /build are whole top-level members, no text prefixes and no deeper names', (t) => {
  const { code, lines } = diff(t, { midiMap: 1, builder: 1, x: { midi: 1 } }, { midiMap: 2, builder: 2, x: { midi: 2 } });
  assert.equal(code, 1);
  assert.deepEqual(lines.slice(0, -1),
    [`/builder changed${OUTSIDE}`, `/midiMap changed${OUTSIDE}`, `/x/midi changed${OUTSIDE}`]);
});

test('array items are compared by index, longer and shorter arrays included', (t) => {
  const { code, lines } = diff(t,
    { midi: { grow: [1, 2], shrink: [1, 2, 3], shift: ['a', 'b'] } },
    { midi: { grow: [1, 2, 3, 4], shrink: [1], shift: ['b', 'a'] } });
  assert.equal(code, 0);
  assert.deepEqual(lines.slice(0, -1), [
    '/midi/grow/2 added', '/midi/grow/3 added',
    '/midi/shift/0 changed', '/midi/shift/1 changed',
    '/midi/shrink/1 removed', '/midi/shrink/2 removed',
  ]);
});

test('a value of another type is changed: null, array, object, string and number', (t) => {
  const { code, lines } = diff(t,
    { midi: { a: null, b: [], c: '1', d: { 0: 'x' } } },
    { midi: { a: {}, b: {}, c: 1, d: ['x'] } });
  assert.equal(code, 0);
  assert.deepEqual(lines.slice(0, -1), ['/midi/a changed', '/midi/b changed', '/midi/c changed', '/midi/d changed']);
});

test('a member name is escaped as RFC 6901 says, and an inherited name is no member', (t) => {
  const { lines } = diff(t, { midi: {} }, { midi: { 'a/b~c': 1, toString: 1 } });
  assert.deepEqual(lines.slice(0, -1), ['/midi/a~1b~0c added', '/midi/toString added']);
});

test('the order of members and the white space are no difference', (t) => {
  const { code, lines } = run(plant(t, '{"a":1,"b":[1,{"c":null,"d":2}]}', '{\n  "b": [1, {"d": 2, "c": null}],\n  "a": 1\n}\n'));
  assert.equal(code, 0);
  assert.deepEqual(lines, ['snapshot-diff: 0 paths differ, 0 outside /midi and /build']);
});

test('wrong arguments give 2 and the usage', (t) => {
  const [before, after] = plant(t, '{}', '{}');
  for (const argv of [[], [before], [before, after, after]]) {
    const { code, lines } = run(argv);
    assert.equal(code, 2);
    assert.deepEqual(lines, ['usage: node snapshot-diff.mjs <old.json> <new.json>']);
  }
});

test('a missing file and a file that is no JSON give 2 and name the file', (t) => {
  const [good, bad] = plant(t, '{}', '{ "a": ');
  const missing = path.join(path.dirname(good), 'missing.json');
  for (const [argv, name] of [[[good, bad], 'new.json'], [[bad, good], 'new.json'], [[missing, good], 'missing.json']]) {
    const { code, lines } = run(argv);
    assert.equal(code, 2);
    assert.equal(lines.length, 1);
    assert.ok(lines[0].startsWith('snapshot-diff: cannot read ') && lines[0].includes(name), lines[0]);
  }
});

test('the command line prints the list and ends with the exit code', (t) => {
  const script = fileURLToPath(new URL('./snapshot-diff.mjs', import.meta.url));
  const command = (before, after) => spawnSync(process.execPath, [script, ...plant(t, before, after)], { encoding: 'utf8' });
  const outside = command('{"a":1}', '{"a":2}');
  assert.equal(outside.status, 1);
  assert.equal(outside.stdout, `/a changed${OUTSIDE}\nsnapshot-diff: 1 path differs, 1 outside /midi and /build\n`);
  assert.equal(command('{"a":1}', '{"a":1}').status, 0);
  assert.equal(command('{"a":1}', 'x').status, 2);
});
