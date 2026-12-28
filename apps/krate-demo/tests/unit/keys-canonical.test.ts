// Keys (FR-019, PD13), canonical JSON (FR-036) and the set fingerprint (FR-037): plan §3.2.2 and §3.2.3.
// Expected values are literal strings or node:crypto digests computed here, never the code under test.

import { createHash } from 'node:crypto';
import { describe, expect, it } from 'vitest';

import { canonicalJson, setFingerprint } from '../../src/project/canonical.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { KEY_PATTERN, isSafeKey, sameKeyOnDisk } from '../../src/project/keys.ts';

const sha = (text: string): string => createHash('sha256').update(Buffer.from(text, 'utf8')).digest('hex');

describe('FR-019 keys', () => {
  it.each(['s1', 'S1', 'a.b-c_d', 'n2', '0', 'a'.repeat(64)])('accepts %s', (key) => {
    expect(isSafeKey(key)).toBe(true);
  });

  it.each([
    '',
    '.x',
    'x.',
    'a/b',
    'a\\b',
    'a b',
    '-x',
    'a'.repeat(65),
    'con',
    'CON.txt',
    'Prn',
    'aux.x.y',
    'nul',
    'com1',
    'COM9',
    'lpt9.x',
  ])('refuses "%s"', (key) => {
    expect(isSafeKey(key)).toBe(false);
  });

  it('a reserved name only matches as the whole stem', () => {
    expect(isSafeKey('console')).toBe(true);
    expect(isSafeKey('com10')).toBe(true);
    expect(isSafeKey('com0')).toBe(true);
    expect(isSafeKey('xcon')).toBe(true);
  });

  it('KEY_PATTERN is the FR-019 grammar', () => {
    expect(KEY_PATTERN.source).toBe('^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$');
  });

  it('sameKeyOnDisk ignores ASCII letter case only', () => {
    expect(sameKeyOnDisk('S1', 's1')).toBe(true);
    expect(sameKeyOnDisk('Intro', 'intro')).toBe(true);
    expect(sameKeyOnDisk('s1', 's1')).toBe(true);
    expect(sameKeyOnDisk('s1', 's2')).toBe(false);
    expect(sameKeyOnDisk('s1', 's1.')).toBe(false);
  });
});

describe('FR-036 canonical JSON', () => {
  it('sorts object keys at every level, keeps array order, writes no whitespace', () => {
    expect(canonicalJson({ b: 1, a: [2, { d: 1, c: 0 }] })).toBe('{"a":[2,{"c":0,"d":1}],"b":1}');
    expect(canonicalJson(JSON.parse('{ "z" : [ 3 , 2 , 1 ] , "y" : { } , "x" : [ ] }'))).toBe(
      '{"x":[],"y":{},"z":[3,2,1]}',
    );
  });

  it('orders keys by UTF-16 code unit, not by code point or locale', () => {
    // U+1F600 is the surrogate pair D83D DE00: by code unit it sorts before U+FFFF, by code point after it.
    const value = { b: 0, a: 0, B: 0, 'é': 0, '\u{1F600}': 0, '￿': 0 };
    expect(canonicalJson(value)).toBe('{"B":0,"a":0,"b":0,"é":0,"\u{1F600}":0,"￿":0}');
  });

  it('writes strings, numbers and literals as JSON.stringify does', () => {
    const text = 'quote " backslash \\ newline \n tab \t control \u0001 line sep   é';
    expect(canonicalJson({ s: text })).toBe(`{"s":${JSON.stringify(text)}}`);
    expect(canonicalJson([1e21, -0, 0.1, 1.5e-7, -3])).toBe('[1e+21,0,0.1,1.5e-7,-3]');
    expect(canonicalJson([true, false, null])).toBe('[true,false,null]');
    expect(canonicalJson('x')).toBe('"x"');
    expect(canonicalJson(42)).toBe('42');
    expect(canonicalJson(null)).toBe('null');
  });

  it('two indentations of one document give one canonical text', () => {
    const doc = { title: 'T', segments: [{ id: 's1', actions: [{ atMs: 0, value: 0.25 }] }] };
    const twoSpace = JSON.parse(JSON.stringify(doc, null, 2)) as unknown;
    const tabbed = JSON.parse(JSON.stringify(doc, null, '\t')) as unknown;
    expect(canonicalJson(twoSpace)).toBe(canonicalJson(tabbed));
    expect(canonicalJson(twoSpace)).toBe('{"segments":[{"actions":[{"atMs":0,"value":0.25}],"id":"s1"}],"title":"T"}');
  });
});

describe('FR-037 set fingerprint', () => {
  it('an empty set is the SHA-256 of []', () => {
    expect(setFingerprint([])).toBe(sha('[]'));
  });

  it('is the SHA-256 of the key-sorted [key, sha256] list, whatever the member order', () => {
    const one = '1'.repeat(64);
    const two = '2'.repeat(64);
    const three = '3'.repeat(64);
    const expected = sha(`[["S1","${three}"],["s1","${one}"],["s2","${two}"]]`);
    const members = Object.freeze([
      { key: 's2', sha256: two },
      { key: 's1', sha256: one },
      { key: 'S1', sha256: three },
    ]);
    expect(setFingerprint(members)).toBe(expected);
    expect(setFingerprint([members[1], members[2], members[0]].filter((m) => m !== undefined))).toBe(expected);
    expect(members.map((m) => m.key)).toEqual(['s2', 's1', 'S1']);
  });

  it('a changed member hash changes the fingerprint', () => {
    const a = setFingerprint([{ key: 's1', sha256: '1'.repeat(64) }]);
    const b = setFingerprint([{ key: 's1', sha256: '4'.repeat(64) }]);
    expect(a).not.toBe(b);
  });
});

describe('sha256Hex', () => {
  it('is lower-case hex of node:crypto SHA-256', () => {
    expect(sha256Hex('[]')).toBe(sha('[]'));
    expect(sha256Hex('[]')).toMatch(/^[0-9a-f]{64}$/);
  });
});
