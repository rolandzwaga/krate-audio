// Demo-file parts (FR-036, FR-047), implied keys (FR-101, PD13) and provenance bounds (FR-040): plan §3.2.4.
// Expected fingerprints are node:crypto digests of canonical strings written by hand here.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import {
  checkProvenanceBounds,
  extractProvenance,
  impliedKeys,
  partFingerprint,
  readDemoDocument,
  snapshotPartFingerprint,
} from '../../src/project/parts.ts';
import type { DemoDocument } from '../../src/project/parts.ts';

const sha = (text: string): string => createHash('sha256').update(Buffer.from(text, 'utf8')).digest('hex');
const docOf = (value: unknown, indent: number | string = 2): DemoDocument =>
  readDemoDocument(Buffer.from(JSON.stringify(value, null, indent), 'utf8'));

const BASE = {
  title: 'Fixture demo',
  segments: [
    { id: 's1', title: 'Opening', startTimeMs: 0, actions: [{ atMs: 0, set: 'p.level', value: 0.25 }] },
    { id: 's2', title: 'Second', startTimeMs: 12000, actions: [{ atMs: 0, set: 'p.level', value: 0.75 }] },
  ],
  narration: [
    { id: 'n1', demoSegmentId: 's1', text: 'First sentence.' },
    { id: 'n2', demoSegmentId: 's2', text: 'Second sentence.' },
  ],
};

describe('readDemoDocument', () => {
  it('parses UTF-8 JSON', () => {
    expect(readDemoDocument(Buffer.from('{"a":[1]}', 'utf8'))).toEqual({ readable: true, value: { a: [1] } });
  });

  it.each([
    ['not JSON', Buffer.from('this is not json', 'utf8')],
    ['truncated JSON', Buffer.from('{"segments": [', 'utf8')],
    ['empty', Buffer.alloc(0)],
    ['invalid UTF-8', Buffer.from([0x7b, 0xff, 0xfe, 0x7d])],
  ])('%s is unreadable', (_name, bytes) => {
    expect(readDemoDocument(bytes)).toEqual({ readable: false });
  });
});

describe('FR-047 part fingerprints', () => {
  const doc = docOf(BASE);

  it('segment-replay:<id> is { id, actions } of that segment', () => {
    expect(partFingerprint(doc, 'segment-replay:s1')).toBe(
      sha('{"actions":[{"atMs":0,"set":"p.level","value":0.25}],"id":"s1"}'),
    );
    expect(partFingerprint(doc, 'segment-replay:s2')).toBe(
      sha('{"actions":[{"atMs":0,"set":"p.level","value":0.75}],"id":"s2"}'),
    );
  });

  it('narration-text:<id> is { text } of that narration element', () => {
    expect(partFingerprint(doc, 'narration-text:n1')).toBe(sha('{"text":"First sentence."}'));
    expect(partFingerprint(doc, 'narration-text:n2')).toBe(sha('{"text":"Second sentence."}'));
  });

  it('narration is { narration }, the whole member', () => {
    expect(partFingerprint(doc, 'narration')).toBe(
      sha(
        '{"narration":[{"demoSegmentId":"s1","id":"n1","text":"First sentence."},' +
          '{"demoSegmentId":"s2","id":"n2","text":"Second sentence."}]}',
      ),
    );
  });

  it('titles is { title, segments: [{ id, title }] }', () => {
    expect(partFingerprint(doc, 'titles')).toBe(
      sha('{"segments":[{"id":"s1","title":"Opening"},{"id":"s2","title":"Second"}],"title":"Fixture demo"}'),
    );
  });

  it('timeline is { segments: [{ id, startTimeMs }] }', () => {
    expect(partFingerprint(doc, 'timeline')).toBe(
      sha('{"segments":[{"id":"s1","startTimeMs":0},{"id":"s2","startTimeMs":12000}]}'),
    );
  });

  it('titles and timeline keep a non-object segment element as it is and a non-array segments as it is', () => {
    const odd = docOf({ title: 'T', segments: [7, null, [1], { id: 'a', title: 'x', startTimeMs: 5, more: 1 }] });
    expect(partFingerprint(odd, 'titles')).toBe(sha('{"segments":[7,null,[1],{"id":"a","title":"x"}],"title":"T"}'));
    expect(partFingerprint(odd, 'timeline')).toBe(sha('{"segments":[7,null,[1],{"id":"a","startTimeMs":5}]}'));
    const scalar = docOf({ segments: 'none' });
    expect(partFingerprint(scalar, 'titles')).toBe(sha('{"segments":"none"}'));
    expect(partFingerprint(scalar, 'timeline')).toBe(sha('{"segments":"none"}'));
  });

  it('re-indenting the document changes no fingerprint', () => {
    const tabbed = docOf(BASE, '\t');
    const compact = readDemoDocument(Buffer.from(JSON.stringify(BASE), 'utf8'));
    for (const part of [
      'segment-replay:s1',
      'segment-replay:s2',
      'narration-text:n1',
      'narration-text:n2',
      'narration',
      'titles',
      'timeline',
    ]) {
      expect(partFingerprint(tabbed, part), part).toBe(partFingerprint(doc, part));
      expect(partFingerprint(compact, part), part).toBe(partFingerprint(doc, part));
    }
  });

  // Phase 7 FR-063 (specs/krate-demo-phase7/spec.md DS5; plan 3.17; tasks.md T016).
  it('FR-063 segment-replay includes entry', () => {
    const entered: { segments: Record<string, unknown>[] } = structuredClone(BASE);
    const s2 = entered.segments[1];
    if (s2 === undefined) throw new Error('fixture');
    s2.entry = { presetId: 'preset.one', parameters: [{ parameterId: 'p.level', value: 0.5 }] };
    expect(partFingerprint(docOf(entered), 'segment-replay:s2')).toBe(
      sha(
        '{"actions":[{"atMs":0,"set":"p.level","value":0.75}],' +
          '"entry":{"parameters":[{"parameterId":"p.level","value":0.5}],"presetId":"preset.one"},"id":"s2"}',
      ),
    );
    // Segment s1 has no entry: its part is unchanged.
    expect(partFingerprint(docOf(entered), 'segment-replay:s1')).toBe(partFingerprint(doc, 'segment-replay:s1'));
    // Without entry the hash is today's { actions, id }, so no recorded manifest changes.
    expect(partFingerprint(doc, 'segment-replay:s2')).toBe(
      sha('{"actions":[{"atMs":0,"set":"p.level","value":0.75}],"id":"s2"}'),
    );
    // A changed entry changes that segment's part only.
    const changed = structuredClone(entered);
    const c2 = changed.segments[1];
    if (c2 === undefined) throw new Error('fixture');
    c2.entry = { presetId: 'preset.two' };
    expect(partFingerprint(docOf(changed), 'segment-replay:s2')).not.toBe(
      partFingerprint(docOf(entered), 'segment-replay:s2'),
    );
    expect(partFingerprint(docOf(changed), 'segment-replay:s1')).toBe(partFingerprint(doc, 'segment-replay:s1'));
  });

  it('a segment start time is not part of segment-replay', () => {
    const shifted = structuredClone(BASE);
    const s1 = shifted.segments[0];
    if (s1 === undefined) throw new Error('fixture');
    s1.startTimeMs = 500;
    expect(partFingerprint(docOf(shifted), 'segment-replay:s1')).toBe(partFingerprint(doc, 'segment-replay:s1'));
    expect(partFingerprint(docOf(shifted), 'timeline')).not.toBe(partFingerprint(doc, 'timeline'));
  });

  it('an absent member and a null member differ', () => {
    const absent = docOf({ segments: [{ id: 's1' }] });
    const nulled = docOf({ segments: [{ id: 's1', actions: null }] });
    expect(partFingerprint(absent, 'segment-replay:s1')).toBe(sha('{"id":"s1"}'));
    expect(partFingerprint(nulled, 'segment-replay:s1')).toBe(sha('{"actions":null,"id":"s1"}'));
    expect(partFingerprint(docOf({}), 'narration')).toBe(sha('{}'));
    expect(partFingerprint(docOf({ narration: null }), 'narration')).toBe(sha('{"narration":null}'));
    expect(partFingerprint(docOf({ narration: [{ id: 'n1' }] }), 'narration-text:n1')).toBe(sha('{}'));
  });

  it('the first matching element counts', () => {
    const twice = docOf({ segments: [{ id: 's1', actions: [1] }, { id: 's1', actions: [2] }] });
    expect(partFingerprint(twice, 'segment-replay:s1')).toBe(sha('{"actions":[1],"id":"s1"}'));
  });

  it('a missing keyed element is absent', () => {
    expect(partFingerprint(doc, 'segment-replay:s9')).toBe('absent');
    expect(partFingerprint(doc, 'narration-text:n9')).toBe('absent');
    expect(partFingerprint(docOf({ segments: [{ id: 'S1' }] }), 'segment-replay:s1')).toBe('absent');
    expect(partFingerprint(docOf({ segments: [['s1']] }), 'segment-replay:s1')).toBe('absent');
    expect(partFingerprint(docOf({ segments: [{ id: 1 }] }), 'segment-replay:1')).toBe('absent');
  });

  it('segments or narration not an array is absent for a keyed part', () => {
    expect(partFingerprint(docOf({ segments: { s1: { id: 's1' } } }), 'segment-replay:s1')).toBe('absent');
    expect(partFingerprint(docOf({ narration: 'n1' }), 'narration-text:n1')).toBe('absent');
    expect(partFingerprint(docOf({}), 'segment-replay:s1')).toBe('absent');
  });

  it('a top-level value that is not an object reads as an object with every member absent', () => {
    for (const value of [[BASE], 'text', 3, null]) {
      const d = docOf(value);
      expect(partFingerprint(d, 'segment-replay:s1')).toBe('absent');
      expect(partFingerprint(d, 'titles')).toBe(sha('{}'));
      expect(partFingerprint(d, 'timeline')).toBe(sha('{}'));
      expect(partFingerprint(d, 'narration')).toBe(sha('{}'));
    }
  });

  it('an unreadable document is unreadable for every part', () => {
    const bad = readDemoDocument(Buffer.from('not json', 'utf8'));
    for (const part of ['segment-replay:s1', 'narration-text:n1', 'narration', 'titles', 'timeline']) {
      expect(partFingerprint(bad, part)).toBe('unreadable');
    }
  });

  it('refuses a part name it does not know', () => {
    expect(() => partFingerprint(doc, 'actions')).toThrow(Error);
    expect(() => partFingerprint(doc, 'segment-replay')).toThrow(Error);
    expect(() => partFingerprint(doc, 'titles:s1')).toThrow(Error);
    // replay-map is the snapshot's part, never a demo-file one (Phase 6 PD4).
    expect(() => partFingerprint(doc, 'replay-map')).toThrow(Error);
  });
});

// Phase 6 PD5 (specs/krate-demo-phase6/plan.md; FR-053, FR-056; tasks.md T026): the snapshot's replay-map part.
describe('snapshotPartFingerprint', () => {
  const ADAPTER = { parameters: [{ semanticId: 'output.gain', vstId: 0, title: 'Gain' }], presets: [] };
  const PATTERNS = [
    { id: 'pattern.one', events: [{ timeMs: 0, type: 'noteOn', channel: 0, note: 60, velocity: 100 }] },
  ];
  const SNAPSHOT = {
    schemaVersion: 1,
    plugin: { id: 'fixture' },
    authoring: { parameters: [{ id: 'output.gain', description: 'The output level.' }] },
    adapter: ADAPTER,
    patterns: PATTERNS,
  };
  const snapshotOf = (value: unknown): DemoDocument => readDemoDocument(Buffer.from(JSON.stringify(value), 'utf8'));
  const without = (name: string): Record<string, unknown> =>
    Object.fromEntries(Object.entries(SNAPSHOT).filter(([member]) => member !== name));

  it('is the SHA-256 of the canonical JSON of { adapter, patterns }', () => {
    expect(snapshotPartFingerprint(snapshotOf(SNAPSHOT), 'replay-map')).toBe(
      sha(
        '{"adapter":{"parameters":[{"semanticId":"output.gain","title":"Gain","vstId":0}],"presets":[]},' +
          '"patterns":[{"events":[{"channel":0,"note":60,"timeMs":0,"type":"noteOn","velocity":100}],"id":"pattern.one"}]}',
      ),
    );
  });

  it('a member outside adapter and patterns changes nothing; one inside does', () => {
    const before = snapshotPartFingerprint(snapshotOf(SNAPSHOT), 'replay-map');
    const described = { ...SNAPSHOT, authoring: { parameters: [{ id: 'output.gain', description: 'Changed.' }] } };
    expect(snapshotPartFingerprint(snapshotOf(described), 'replay-map')).toBe(before);
    const retitled = {
      ...SNAPSHOT,
      adapter: { ...ADAPTER, parameters: [{ semanticId: 'output.gain', vstId: 0, title: 'Level' }] },
    };
    expect(snapshotPartFingerprint(snapshotOf(retitled), 'replay-map')).not.toBe(before);
  });

  // Phase 12 SC-009: the snapshot's only part, so a stored presentation schema makes no recording stale.
  it('is the same with and without `presentation`, whatever the schema holds', () => {
    const file = new URL('../../contracts/plugin-metadata/fixtures/valid/snapshot-with-presentation.json', import.meta.url);
    const { presentation, ...rest } = JSON.parse(fs.readFileSync(file, 'utf8')) as Record<string, unknown>;
    expect(presentation).toBeDefined();
    const without = snapshotPartFingerprint(snapshotOf(rest), 'replay-map');
    expect(without).toMatch(/^[0-9a-f]{64}$/);
    for (const stored of [presentation, {}]) {
      expect(snapshotPartFingerprint(snapshotOf({ ...rest, presentation: stored }), 'replay-map')).toBe(without);
    }
  });

  it('a missing patterns member is left out of the hashed value', () => {
    expect(snapshotPartFingerprint(snapshotOf(without('patterns')), 'replay-map')).toBe(
      sha('{"adapter":{"parameters":[{"semanticId":"output.gain","title":"Gain","vstId":0}],"presets":[]}}'),
    );
  });

  it('bytes that are not JSON are unreadable', () => {
    expect(snapshotPartFingerprint(readDemoDocument(Buffer.from('not json', 'utf8')), 'replay-map')).toBe('unreadable');
  });

  it('a top level that is not an object, or one without adapter, is absent', () => {
    for (const value of [[SNAPSHOT], 'snapshot', 1, null]) {
      expect(snapshotPartFingerprint(snapshotOf(value), 'replay-map')).toBe('absent');
    }
    expect(snapshotPartFingerprint(snapshotOf(without('adapter')), 'replay-map')).toBe('absent');
  });

  it.each([
    ['version 2', 2, 'version 2'],
    ['version "1"', '1', 'version "1"'],
  ])('a schemaVersion of %s is named, with a valid adapter (no fingerprint computed)', (_name, version, expected) => {
    expect(snapshotPartFingerprint(snapshotOf({ ...SNAPSHOT, schemaVersion: version }), 'replay-map')).toBe(expected);
  });

  it('a missing schemaVersion is version absent, with a valid adapter', () => {
    expect(snapshotPartFingerprint(snapshotOf(without('schemaVersion')), 'replay-map')).toBe('version absent');
  });

  it('the version is checked before the adapter', () => {
    expect(snapshotPartFingerprint(snapshotOf({ ...without('adapter'), schemaVersion: 2 }), 'replay-map')).toBe(
      'version 2',
    );
  });

  it('refuses a part name it does not know', () => {
    expect(() => snapshotPartFingerprint(snapshotOf(SNAPSHOT), 'segment-replay' as 'replay-map')).toThrow(Error);
  });
});

describe('FR-101 implied keys', () => {
  it('lists segment and narration ids in array order', () => {
    expect(impliedKeys(docOf(BASE))).toEqual({ demoSegments: ['s1', 's2'], narrationSegments: ['n1', 'n2'] });
    expect(impliedKeys(docOf({ segments: [{ id: 'b' }, { id: 'a' }] })).demoSegments).toEqual(['b', 'a']);
  });

  it('drops non-string ids, unsafe ids and non-object elements', () => {
    const doc = docOf({
      segments: [{ id: 1 }, { id: 'con' }, { id: 'a/b' }, 'x', null, ['s0'], { title: 'no id' }, { id: 's3' }],
      narration: [{ id: null }, { id: '.n' }, { id: 'n1' }],
    });
    expect(impliedKeys(doc)).toEqual({ demoSegments: ['s3'], narrationSegments: ['n1'] });
  });

  it('keeps only the first of ids that differ in letter case', () => {
    const doc = docOf({ segments: [{ id: 'Intro' }, { id: 'intro' }, { id: 'INTRO' }, { id: 's1' }] });
    expect(impliedKeys(doc).demoSegments).toEqual(['Intro', 's1']);
  });

  it('implies nothing for an unreadable document or missing members', () => {
    const none = { demoSegments: [], narrationSegments: [] };
    expect(impliedKeys(readDemoDocument(Buffer.from('nope', 'utf8')))).toEqual(none);
    expect(impliedKeys(docOf({}))).toEqual(none);
    expect(impliedKeys(docOf([BASE]))).toEqual(none);
    expect(impliedKeys(docOf({ segments: 's1', narration: { id: 'n1' } }))).toEqual(none);
  });
});

/** The test's own canonical writer for a flat object of string members (FR-036). */
function flatCanonical(value: Readonly<Record<string, string>>): string {
  const keys = Object.keys(value).sort();
  return `{${keys.map((k) => `${JSON.stringify(k)}:${JSON.stringify(value[k])}`).join(',')}}`;
}

function membersObject(count: number): Record<string, number> {
  const out: Record<string, number> = {};
  for (let i = 0; i < count; i++) out[`m${String(i)}`] = i;
  return out;
}

/** An object nested `depth` levels deep counting itself as level 1, innermost holding `leaf`. */
function nested(depth: number, leaf: unknown = 1): Record<string, unknown> {
  let value: Record<string, unknown> = { leaf };
  for (let level = 1; level < depth; level++) value = { inner: value };
  return value;
}

describe('FR-040 provenance', () => {
  it('is none without a provenance object', () => {
    expect(extractProvenance(docOf({ title: 'x' }))).toEqual({ kind: 'none' });
    expect(extractProvenance(docOf({ provenance: 'a string' }))).toEqual({ kind: 'none' });
    expect(extractProvenance(docOf({ provenance: null }))).toEqual({ kind: 'none' });
    expect(extractProvenance(docOf({ provenance: [{ a: 1 }] }))).toEqual({ kind: 'none' });
    expect(extractProvenance(docOf([{ provenance: { a: 1 } }]))).toEqual({ kind: 'none' });
    expect(extractProvenance(docOf('provenance'))).toEqual({ kind: 'none' });
    expect(extractProvenance(readDemoDocument(Buffer.from('nope', 'utf8')))).toEqual({ kind: 'none' });
  });

  it('copies a provenance object as it was parsed', () => {
    const provenance = { manualUrl: 'manual.html', model: 'm', note: { z: 1, a: [true, null, 'x'] } };
    const result = extractProvenance(docOf({ ...BASE, provenance }));
    expect(result).toStrictEqual({ kind: 'copy', provenance });
    if (result.kind !== 'copy') throw new Error('expected a copy');
    expect(Object.keys(result.provenance)).toEqual(['manualUrl', 'model', 'note']);
  });

  it('32 members at any level is within bounds, 33 at the top or one level down is not', () => {
    expect(extractProvenance(docOf({ provenance: membersObject(32) })).kind).toBe('copy');
    expect(extractProvenance(docOf({ provenance: { inner: membersObject(32) } })).kind).toBe('copy');
    const top = extractProvenance(docOf({ provenance: membersObject(33) }));
    expect(top).toMatchObject({ kind: 'out-of-bounds', bound: 'members' });
    if (top.kind === 'out-of-bounds') expect(top.detail).toContain('33');
    expect(extractProvenance(docOf({ provenance: { inner: membersObject(33) } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'members',
    });
    expect(extractProvenance(docOf({ provenance: { list: [1, membersObject(33)] } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'members',
    });
  });

  it('depth 4 is within bounds, depth 5 is not; arrays add a level', () => {
    expect(extractProvenance(docOf({ provenance: nested(4) })).kind).toBe('copy');
    const deep = extractProvenance(docOf({ provenance: nested(5) }));
    expect(deep).toMatchObject({ kind: 'out-of-bounds', bound: 'depth' });
    if (deep.kind === 'out-of-bounds') expect(deep.detail).toContain('5');
    expect(extractProvenance(docOf({ provenance: { a: [[[]]] } })).kind).toBe('copy');
    expect(extractProvenance(docOf({ provenance: { a: [[[[]]]] } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'depth',
    });
  });

  it('16384 canonical bytes is within bounds, 16385 is not', () => {
    const base = { a: 'x', b: 'y', c: '' };
    const overhead = Buffer.byteLength(flatCanonical(base), 'utf8');
    const at = { ...base, c: 'z'.repeat(16384 - overhead) };
    const over = { ...base, c: 'z'.repeat(16385 - overhead) };
    expect(Buffer.byteLength(flatCanonical(at), 'utf8')).toBe(16384);
    expect(Buffer.byteLength(flatCanonical(over), 'utf8')).toBe(16385);
    expect(extractProvenance(docOf({ provenance: at }))).toStrictEqual({ kind: 'copy', provenance: at });
    expect(extractProvenance(docOf({ provenance: over }))).toMatchObject({ kind: 'out-of-bounds', bound: 'size' });
  });

  it('counts the size in UTF-8 bytes, not characters', () => {
    const base = { a: '' };
    const overhead = Buffer.byteLength(flatCanonical(base), 'utf8');
    // 'é' is two UTF-8 bytes: (16384 - overhead + 1) / 2 characters are 16385 - overhead or more bytes.
    const value = { a: 'é'.repeat(Math.ceil((16385 - overhead) / 2)) };
    expect(Buffer.byteLength(flatCanonical(value), 'utf8')).toBeGreaterThan(16384);
    expect(flatCanonical(value).length).toBeLessThan(16384);
    expect(extractProvenance(docOf({ provenance: value }))).toMatchObject({ kind: 'out-of-bounds', bound: 'size' });
  });

  it('an array of 40 short strings is within bounds', () => {
    const provenance = { sources: Array.from({ length: 40 }, (_v, i) => `source ${String(i)}`) };
    expect(extractProvenance(docOf({ provenance }))).toStrictEqual({ kind: 'copy', provenance });
  });

  it('checks members, then depth, then size', () => {
    const bigLeaf = 'z'.repeat(17000);
    expect(extractProvenance(docOf({ provenance: { ...membersObject(33), deep: nested(6, bigLeaf) } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'members',
    });
    expect(extractProvenance(docOf({ provenance: { deep: nested(6, bigLeaf) } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'depth',
    });
    expect(extractProvenance(docOf({ provenance: { deep: nested(3, bigLeaf) } }))).toMatchObject({
      kind: 'out-of-bounds',
      bound: 'size',
    });
  });

  it('checkProvenanceBounds judges a value directly', () => {
    expect(checkProvenanceBounds({ a: 1 })).toStrictEqual({ kind: 'copy', provenance: { a: 1 } });
    expect(checkProvenanceBounds(membersObject(33))).toMatchObject({ kind: 'out-of-bounds', bound: 'members' });
  });
});
