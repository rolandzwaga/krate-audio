// The staleness evaluation at module level (specs/krate-demo-phase4/spec.md FR-043 to FR-049, FR-053 to FR-055; plan
// section 3.6 and PD10; tasks.md T021). Manifests are built in memory: part fingerprints from parts.ts's
// partFingerprint over a DemoDocument, set fingerprints from canonical.ts's setFingerprint, file hashes as
// repeated-digit strings in the `hashes` map. Every input record and every expected state and reason is written by
// hand below from FR-046's input order and FR-049's wording, never derived from the rules table under test.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { setFingerprint } from '../../src/project/canonical.ts';
import { expectedPath, ruleOf } from '../../src/project/kinds.ts';
import type { ArtifactKind } from '../../src/project/kinds.ts';
import type { ArtifactEntry, InputRecord, Manifest } from '../../src/project/manifest.ts';
import { partFingerprint, readDemoDocument } from '../../src/project/parts.ts';
import type { DemoDocument } from '../../src/project/parts.ts';
import { evaluate, firstProblem } from '../../src/project/staleness.ts';
import type { EntryVerdict, EvaluationContext } from '../../src/project/staleness.ts';

const h = (digit: string): string => digit.repeat(64);
/** A content hash no entry was recorded with. */
const OTHER = h('9').slice(0, 32) + h('8').slice(0, 32);

const docOf = (value: unknown): DemoDocument => readDemoDocument(Buffer.from(JSON.stringify(value, null, 2), 'utf8'));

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
const DOC = docOf(BASE);
const UNREADABLE: DemoDocument = readDemoDocument(Buffer.from('this is not JSON {', 'utf8'));

/** The recorded hash of each entry (one hex digit each). */
const SHA: Readonly<Record<string, string>> = {
  'demo-file': h('0'),
  'plugin-build': h('1'),
  'plugin-metadata': h('2'),
  'validation-report': h('3'),
  'execution-log:s1': h('4'),
  'execution-log:s2': h('5'),
  'screen-recording:s1': h('6'),
  'screen-recording:s2': h('7'),
  'plugin-audio:s1': h('8'),
  'plugin-audio:s2': h('a'),
  'voice-audio:n1': h('b'),
  'voice-audio:n2': h('c'),
  'narration-track': h('d'),
  subtitles: h('e'),
  'assembly-config': h('f'),
  'final-video': h('7').slice(0, 32) + h('6').slice(0, 32),
};

function sha(id: string): string {
  const value = SHA[id];
  if (value === undefined) throw new Error(`test table: no hash for ${id}`);
  return value;
}

const whole = (kind: ArtifactKind): InputRecord => ({ kind, sha256: sha(kind) });
const setOf = (kind: ArtifactKind, keys: readonly string[]): InputRecord => ({
  kind,
  set: true,
  fingerprint: setFingerprint(keys.map((key) => ({ key, sha256: sha(`${kind}:${key}`) }))),
});
const partOf = (part: string, doc: DemoDocument = DOC): InputRecord => ({
  kind: 'demo-file',
  part,
  fingerprint: partFingerprint(doc, part),
  demoFileSha256: sha('demo-file'),
});

function entry(
  kind: ArtifactKind,
  key: string | undefined,
  inputs: readonly InputRecord[],
  sha256: string = sha(key === undefined ? kind : `${kind}:${key}`),
): ArtifactEntry {
  const base = {
    kind,
    path: expectedPath(kind, key),
    sha256,
    bytes: 10,
    recordedAt: '2026-12-17T00:00:00.000Z',
    recordedBy: { name: 'krate-demo', version: '0.1.0' },
    formatVersion: null,
    inputs,
  } as const;
  return key === undefined ? base : { ...base, key };
}

const replayInputs = (key: string): readonly InputRecord[] => [
  partOf(`segment-replay:${key}`),
  whole('plugin-metadata'),
  whole('plugin-build'),
];

/** Every kind recorded once against DOC, all current: 16 entries, inputs written out per FR-046. */
function baseline(): ArtifactEntry[] {
  return [
    entry('demo-file', undefined, []),
    entry('plugin-metadata', undefined, [whole('plugin-build')]),
    entry('plugin-build', undefined, []),
    entry('validation-report', undefined, [whole('demo-file'), whole('plugin-metadata'), whole('plugin-build')]),
    entry('execution-log', 's1', replayInputs('s1')),
    entry('execution-log', 's2', replayInputs('s2')),
    entry('screen-recording', 's1', replayInputs('s1')),
    entry('screen-recording', 's2', replayInputs('s2')),
    entry('plugin-audio', 's1', replayInputs('s1')),
    entry('plugin-audio', 's2', replayInputs('s2')),
    entry('voice-audio', 'n1', [partOf('narration-text:n1')]),
    entry('voice-audio', 'n2', [partOf('narration-text:n2')]),
    entry('narration-track', undefined, [
      setOf('voice-audio', ['n1', 'n2']),
      partOf('narration'),
      partOf('timeline'),
      setOf('execution-log', ['s1', 's2']),
    ]),
    entry('subtitles', undefined, [partOf('narration'), partOf('timeline'), whole('narration-track')]),
    entry('assembly-config', undefined, [
      partOf('titles'),
      partOf('timeline'),
      setOf('execution-log', ['s1', 's2']),
      setOf('screen-recording', ['s1', 's2']),
      setOf('plugin-audio', ['s1', 's2']),
      whole('narration-track'),
      whole('subtitles'),
    ]),
    entry('final-video', undefined, [
      whole('assembly-config'),
      setOf('screen-recording', ['s1', 's2']),
      setOf('plugin-audio', ['s1', 's2']),
      whole('narration-track'),
      whole('subtitles'),
    ]),
  ];
}

const idOf = (e: Pick<ArtifactEntry, 'kind' | 'key'>): string => (e.key === undefined ? e.kind : `${e.kind}:${e.key}`);

function manifestOf(artifacts: readonly ArtifactEntry[]): Manifest {
  return {
    schemaVersion: 1,
    tool: { name: 'krate-demo', version: '0.1.0' },
    createdAt: '2026-12-17T00:00:00.000Z',
    plugin: { module: 'C:\\build\\Fixture.vst3' },
    artifacts,
  };
}

interface ContextOptions {
  readonly demo?: DemoDocument | null;
  /** Per entry id: the hash the file has now, or 'missing'; every other entry's file still has its recorded hash. */
  readonly files?: Readonly<Record<string, string>>;
}

function contextOf(artifacts: readonly ArtifactEntry[], options: ContextOptions = {}): EvaluationContext {
  const hashes = new Map<string, { sha256: string } | 'missing'>();
  for (const e of artifacts) {
    const now = options.files?.[idOf(e)] ?? e.sha256;
    hashes.set(idOf(e), now === 'missing' ? 'missing' : { sha256: now });
  }
  return {
    projectDir: 'C:\\projects\\demo',
    manifest: manifestOf(artifacts),
    demo: options.demo === undefined ? DOC : options.demo,
    hashes,
  };
}

/** Replaces the entry with the given id (kind and key kept). */
function replaced(artifacts: readonly ArtifactEntry[], id: string, change: Partial<ArtifactEntry>): ArtifactEntry[] {
  return artifacts.map((e) => (idOf(e) === id ? { ...e, ...change } : e));
}

/** Exactly these verdicts; every other entry current with no reason. */
function expectVerdicts(
  verdicts: ReadonlyMap<string, EntryVerdict>,
  artifacts: readonly ArtifactEntry[],
  expected: Readonly<Record<string, EntryVerdict>>,
): void {
  const actual = Object.fromEntries([...verdicts].map(([id, v]) => [id, v]));
  const wanted = Object.fromEntries(
    artifacts.map((e) => [idOf(e), expected[idOf(e)] ?? { state: 'current' }]),
  );
  expect(actual).toEqual(wanted);
}

const stale = (reason: string): EntryVerdict => ({ state: 'stale', reason });

describe('evaluate: the four states (FR-043, FR-045)', () => {
  it('every entry of an untouched project is current, one verdict per entry in manifest order', () => {
    const artifacts = baseline();
    const verdicts = evaluate(contextOf(artifacts));
    expect([...verdicts.keys()]).toEqual(artifacts.map(idOf));
    expectVerdicts(verdicts, artifacts, {});
  });

  it('missing and modified win over stale (FR-045)', () => {
    const artifacts = baseline();
    // plugin-build modified makes plugin-metadata's input modified, but plugin-metadata's own file is missing;
    // validation-report's inputs are stale, but its own file changed.
    const verdicts = evaluate(
      contextOf(artifacts, { files: { 'plugin-build': OTHER, 'plugin-metadata': 'missing', 'validation-report': OTHER } }),
    );
    expect(verdicts.get('plugin-build')).toEqual({ state: 'modified' });
    expect(verdicts.get('plugin-metadata')).toEqual({ state: 'missing' });
    expect(verdicts.get('validation-report')).toEqual({ state: 'modified' });
  });

  it('a content change is modified whatever else is the same (FR-053: the hash decides)', () => {
    const artifacts = baseline();
    const verdicts = evaluate(contextOf(artifacts, { files: { 'voice-audio:n2': OTHER } }));
    expect(verdicts.get('voice-audio:n2')).toEqual({ state: 'modified' });
  });
});

describe('evaluate: FR-049 reasons', () => {
  it('K modified, then K stale one level further (FR-049 example)', () => {
    const artifacts = baseline();
    const verdicts = evaluate(contextOf(artifacts, { files: { 'plugin-build': OTHER } }));
    expectVerdicts(verdicts, artifacts, {
      'plugin-build': { state: 'modified' },
      'plugin-metadata': stale('plugin-build modified'),
      // demo-file is current, so its next input, plugin-metadata, is the first problem.
      'validation-report': stale('plugin-metadata stale'),
      'execution-log:s1': stale('plugin-metadata stale'),
      'execution-log:s2': stale('plugin-metadata stale'),
      'screen-recording:s1': stale('plugin-metadata stale'),
      'screen-recording:s2': stale('plugin-metadata stale'),
      'plugin-audio:s1': stale('plugin-metadata stale'),
      'plugin-audio:s2': stale('plugin-metadata stale'),
      // set voice-audio, part narration, part timeline current; set execution-log's first member in key order.
      'narration-track': stale('execution-log:s1 stale'),
      subtitles: stale('narration-track stale'),
      // part titles, part timeline current; set execution-log next.
      'assembly-config': stale('execution-log:s1 stale'),
      'final-video': stale('assembly-config stale'),
    });
  });

  it('K missing', () => {
    const artifacts = baseline();
    const verdicts = evaluate(contextOf(artifacts, { files: { 'plugin-build': 'missing' } }));
    expect(verdicts.get('plugin-build')).toEqual({ state: 'missing' });
    expect(verdicts.get('plugin-metadata')).toEqual(stale('plugin-build missing'));
  });

  it('K changed: the current entry was re-recorded with another hash', () => {
    const artifacts = replaced(baseline(), 'plugin-build', { sha256: OTHER });
    // The file holds the new recorded hash, so plugin-build itself is current.
    const verdicts = evaluate(contextOf(artifacts));
    expect(verdicts.get('plugin-build')).toEqual({ state: 'current' });
    expect(verdicts.get('plugin-metadata')).toEqual(stale('plugin-build changed'));
    expect(verdicts.get('validation-report')).toEqual(stale('plugin-metadata stale'));
  });

  it('K changed: a whole input whose entry is gone (PD10)', () => {
    const artifacts = baseline().filter((e) => e.kind !== 'narration-track');
    const verdicts = evaluate(contextOf(artifacts));
    expect(verdicts.has('narration-track')).toBe(false);
    expect(verdicts.get('subtitles')).toEqual(stale('narration-track changed'));
    // assembly-config: part titles, part timeline and the three sets are current; whole narration-track is next.
    expect(verdicts.get('assembly-config')).toEqual(stale('narration-track changed'));
  });

  it('set K changed: a member added', () => {
    // A narration segment n3 added and its voice recorded: n3 is current itself, and set voice-audio, the first input
    // of narration-track, is the first problem (before part narration, which changed too).
    const withN3 = docOf({ ...BASE, narration: [...BASE.narration, { id: 'n3', demoSegmentId: 's2', text: 'Third.' }] });
    const artifacts = [...baseline(), entry('voice-audio', 'n3', [partOf('narration-text:n3', withN3)], OTHER)];
    const verdicts = evaluate(contextOf(artifacts, { demo: withN3, files: { 'demo-file': OTHER } }));
    expect(verdicts.get('voice-audio:n3')).toEqual({ state: 'current' });
    expect(verdicts.get('narration-track')).toEqual(stale('set voice-audio changed'));
  });

  it('set K changed: a member re-recorded with another hash', () => {
    const artifacts = replaced(baseline(), 'execution-log:s2', { sha256: OTHER });
    const verdicts = evaluate(contextOf(artifacts));
    expect(verdicts.get('execution-log:s2')).toEqual({ state: 'current' });
    // set voice-audio, part narration and part timeline current; set execution-log is the fourth input.
    expect(verdicts.get('narration-track')).toEqual(stale('set execution-log changed'));
    expect(verdicts.get('assembly-config')).toEqual(stale('set execution-log changed'));
  });

  it('K:<key> <state>: the first set member in key order that is not current', () => {
    const artifacts = baseline();
    // n2 modified and n1 missing: n1 comes first in key order whatever the manifest order.
    const reordered = [...artifacts].reverse();
    const verdicts = evaluate(
      contextOf(reordered, { files: { 'voice-audio:n2': OTHER, 'voice-audio:n1': 'missing' } }),
    );
    expect(verdicts.get('narration-track')).toEqual(stale('voice-audio:n1 missing'));
    const onlyN2 = evaluate(contextOf(artifacts, { files: { 'voice-audio:n2': OTHER } }));
    expect(onlyN2.get('narration-track')).toEqual(stale('voice-audio:n2 modified'));
  });

  it('K:<key> stale and part P changed: a narration text changed (FR-048 case 1)', () => {
    const artifacts = baseline();
    const edited = docOf({
      ...BASE,
      narration: [BASE.narration[0], { id: 'n2', demoSegmentId: 's2', text: 'Another sentence.' }],
    });
    const verdicts = evaluate(contextOf(artifacts, { demo: edited, files: { 'demo-file': OTHER } }));
    expectVerdicts(verdicts, artifacts, {
      'demo-file': { state: 'modified' },
      'validation-report': stale('demo-file modified'),
      'voice-audio:n2': stale('part narration-text:n2 changed'),
      'narration-track': stale('voice-audio:n2 stale'),
      subtitles: stale('part narration changed'),
      // part titles, part timeline, the sets current; whole narration-track is next.
      'assembly-config': stale('narration-track stale'),
      'final-video': stale('assembly-config stale'),
    });
  });

  it('part P changed: one segment\'s actions changed (FR-048 case 3), staleness transitive through two levels', () => {
    const artifacts = baseline();
    const edited = docOf({
      ...BASE,
      segments: [{ ...BASE.segments[0], actions: [{ atMs: 0, set: 'p.level', value: 0.5 }] }, BASE.segments[1]],
    });
    const verdicts = evaluate(contextOf(artifacts, { demo: edited, files: { 'demo-file': OTHER } }));
    expectVerdicts(verdicts, artifacts, {
      'demo-file': { state: 'modified' },
      'validation-report': stale('demo-file modified'),
      'execution-log:s1': stale('part segment-replay:s1 changed'),
      'screen-recording:s1': stale('part segment-replay:s1 changed'),
      'plugin-audio:s1': stale('part segment-replay:s1 changed'),
      'narration-track': stale('execution-log:s1 stale'),
      subtitles: stale('narration-track stale'),
      'assembly-config': stale('execution-log:s1 stale'),
      'final-video': stale('assembly-config stale'),
    });
  });

  it('part P absent: the segment left the demo file (FR-054)', () => {
    const artifacts = baseline();
    const edited = docOf({ ...BASE, segments: [BASE.segments[0]] });
    const verdicts = evaluate(contextOf(artifacts, { demo: edited, files: { 'demo-file': OTHER } }));
    expect(verdicts.get('execution-log:s2')).toEqual(stale('part segment-replay:s2 absent'));
    expect(verdicts.get('screen-recording:s2')).toEqual(stale('part segment-replay:s2 absent'));
    expect(verdicts.get('plugin-audio:s2')).toEqual(stale('part segment-replay:s2 absent'));
    expect(verdicts.get('execution-log:s1')).toEqual({ state: 'current' });
    expect(verdicts.get('narration-track')).toEqual(stale('part timeline changed'));
    expect(verdicts.get('assembly-config')).toEqual(stale('part titles changed'));
  });

  it('part P unreadable: demo.json is not JSON', () => {
    const artifacts = baseline();
    const verdicts = evaluate(contextOf(artifacts, { demo: UNREADABLE, files: { 'demo-file': OTHER } }));
    expect(verdicts.get('execution-log:s1')).toEqual(stale('part segment-replay:s1 unreadable'));
    expect(verdicts.get('voice-audio:n1')).toEqual(stale('part narration-text:n1 unreadable'));
    expect(verdicts.get('narration-track')).toEqual(stale('voice-audio:n1 stale'));
    expect(verdicts.get('subtitles')).toEqual(stale('part narration unreadable'));
    expect(verdicts.get('assembly-config')).toEqual(stale('part titles unreadable'));
  });

  it('a part input ignores the demo-file entry\'s own state (FR-044)', () => {
    const artifacts = baseline();
    // Re-indented: every part fingerprint is the same, the demo file's bytes are not.
    const reindented = readDemoDocument(Buffer.from(JSON.stringify(BASE, null, 4), 'utf8'));
    const verdicts = evaluate(contextOf(artifacts, { demo: reindented, files: { 'demo-file': OTHER } }));
    expectVerdicts(verdicts, artifacts, {
      'demo-file': { state: 'modified' },
      'validation-report': stale('demo-file modified'),
    });
  });

  it('the first problem follows FR-046 order', () => {
    const artifacts = baseline();
    // titles changed (assembly-config's first input) and screen-recording:s1 missing (its fourth input).
    const edited = docOf({ ...BASE, title: 'Retitled' });
    const verdicts = evaluate(
      contextOf(artifacts, { demo: edited, files: { 'demo-file': OTHER, 'screen-recording:s1': 'missing' } }),
    );
    expect(verdicts.get('assembly-config')).toEqual(stale('part titles changed'));
    // final-video: whole assembly-config (stale) comes before set screen-recording (member missing).
    expect(verdicts.get('final-video')).toEqual(stale('assembly-config stale'));
    // Without the title change, set execution-log is current and set screen-recording names its missing member.
    const only = evaluate(contextOf(artifacts, { files: { 'screen-recording:s1': 'missing' } }));
    expect(only.get('assembly-config')).toEqual(stale('screen-recording:s1 missing'));
    // whole assembly-config, now stale, is final-video's first input, before its own set screen-recording.
    expect(only.get('final-video')).toEqual(stale('assembly-config stale'));
  });

  it('re-recording an input makes it current; its dependents stay stale until re-recorded (FR-055)', () => {
    // voice-audio:n2 re-recorded with a new file: current itself, but narration-track recorded the old set.
    const artifacts = replaced(baseline(), 'voice-audio:n2', { sha256: OTHER });
    const verdicts = evaluate(contextOf(artifacts));
    expect(verdicts.get('voice-audio:n2')).toEqual({ state: 'current' });
    expect(verdicts.get('narration-track')).toEqual(stale('set voice-audio changed'));
    expect(verdicts.get('subtitles')).toEqual(stale('narration-track stale'));
  });
});

describe('firstProblem at record time (recorded = null)', () => {
  const atRecordTime = (
    kind: ArtifactKind,
    key: string | undefined,
    artifacts: readonly ArtifactEntry[],
    options: ContextOptions = {},
  ): string | undefined => {
    const ctx = contextOf(artifacts, options);
    const verdicts = evaluate(ctx);
    return firstProblem(ruleOf(kind), key, null, ctx, (id) => {
      const v = verdicts.get(id);
      if (v === undefined) throw new Error(`no verdict for ${id}`);
      return v;
    });
  };
  const roots = (): ArtifactEntry[] =>
    baseline().filter((e) => ['demo-file', 'plugin-build', 'plugin-metadata', 'validation-report'].includes(e.kind));

  it('a whole input with no entry is <kind> not recorded', () => {
    expect(atRecordTime('plugin-metadata', undefined, [])).toBe('plugin-build not recorded');
    const noMetadata = roots().filter((e) => e.kind !== 'plugin-metadata' && e.kind !== 'validation-report');
    expect(atRecordTime('validation-report', undefined, noMetadata)).toBe('plugin-metadata not recorded');
  });

  it('a whole input that is not current names its state', () => {
    expect(atRecordTime('plugin-metadata', undefined, roots(), { files: { 'plugin-build': OTHER } })).toBe(
      'plugin-build modified',
    );
    expect(atRecordTime('validation-report', undefined, roots(), { files: { 'plugin-build': OTHER } })).toBe(
      'plugin-metadata stale',
    );
  });

  it('an empty set is recorded (FR-037): narration-track with no voice-audio and no execution-log entries', () => {
    expect(atRecordTime('narration-track', undefined, roots())).toBeUndefined();
  });

  it('a set member that is not current names it, in key order', () => {
    const artifacts = baseline();
    expect(
      atRecordTime('narration-track', undefined, artifacts, { files: { 'voice-audio:n2': 'missing' } }),
    ).toBe('voice-audio:n2 missing');
  });

  it('a part whose demo-file entry is modified is demo-file modified', () => {
    expect(atRecordTime('execution-log', 's1', roots(), { files: { 'demo-file': OTHER } })).toBe('demo-file modified');
  });

  it('a part with no demo-file entry is demo-file not recorded', () => {
    const noDemo = roots().filter((e) => e.kind !== 'demo-file');
    expect(atRecordTime('voice-audio', 'n1', noDemo)).toBe('demo-file not recorded');
  });

  it('a part that is absent or unreadable is named', () => {
    expect(atRecordTime('screen-recording', 's9', roots())).toBe('part segment-replay:s9 absent');
    expect(atRecordTime('voice-audio', 'n9', roots())).toBe('part narration-text:n9 absent');
    expect(atRecordTime('execution-log', 's1', roots(), { demo: UNREADABLE })).toBe(
      'part segment-replay:s1 unreadable',
    );
  });

  it('every input recorded, current and usable gives no problem', () => {
    expect(atRecordTime('execution-log', 's1', roots())).toBeUndefined();
    expect(atRecordTime('final-video', undefined, baseline())).toBeUndefined();
  });
});

describe('staleness.ts does no file I/O', () => {
  it('imports no node:fs module', () => {
    const source = fs.readFileSync(fileURLToPath(new URL('../../src/project/staleness.ts', import.meta.url)), 'utf8');
    expect(source).not.toMatch(/from\s+['"](?:node:)?fs(?:\/promises)?['"]/);
  });
});
