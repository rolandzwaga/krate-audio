// Staleness: one flipped byte per kind and the staleness table (specs/krate-demo-phase4/spec.md SC-004, SC-005,
// FR-043 to FR-049, FR-053, FR-054, FR-097, FR-101; plan sections 3.5, 3.6 and section 7 rows SC-004, SC-005 and
// "FR-043, FR-045, FR-049 (missing)"; tasks.md T014). EXPECTED-RED until T023: every case fails with
// `not implemented yet (T023 ...)` while the fixture records its entries.
// Every expected set and reason is written by hand below from FR-046's input order and FR-049's first-problem rule
// (plan section 3.2.1 table, section 3.6), never computed by the code under test. Each case asserts set equality for
// `modified`, `missing`, `stale` and `not-recorded`; every recorded entry not listed must be `current`.
// Phase 6 (specs/krate-demo-phase6/spec.md FR-054, SC-014; plan section 7.2; tasks.md T026): case 4 becomes 4a
// (outside adapter and patterns), 4b (the parameter map, a preset hash, a pattern event) and 4c (another version); the
// snapshot rows of SC-004 read the replay-map part. The Phase 4 demo-file reasons are unchanged.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import type { DemoPattern } from '../../src/metadata/types.ts';
import { openProject, ProjectError } from '../../src/project/index.ts';
import type { ArtifactKind, StatusLine, StatusReport, StatusState } from '../../src/project/index.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureDemo, FixtureOptions, FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** The sixteen entries the fixture records (plan section 7 "Helpers"), written by hand. */
const ALL_IDS: readonly string[] = [
  'demo-file',
  'plugin-metadata',
  'plugin-build',
  'validation-report',
  'execution-log:s1',
  'execution-log:s2',
  'screen-recording:s1',
  'screen-recording:s2',
  'plugin-audio:s1',
  'plugin-audio:s2',
  'voice-audio:n1',
  'voice-audio:n2',
  'narration-track',
  'subtitles',
  'assembly-config',
  'final-video',
];

const REPLAY_S1 = ['execution-log:s1', 'screen-recording:s1', 'plugin-audio:s1'] as const;
const REPLAY_S2 = ['execution-log:s2', 'screen-recording:s2', 'plugin-audio:s2'] as const;

/** `null`: the entry must be stale, and the spec names no reason for it in this case. */
type Reason = string | null;

interface Expected {
  readonly modified?: readonly string[];
  readonly missing?: readonly string[];
  readonly stale: Readonly<Record<string, Reason>>;
  readonly notRecorded?: readonly string[];
}

function idOf(line: Pick<StatusLine, 'kind' | 'key'>): string {
  return line.key === undefined ? line.kind : `${line.kind}:${line.key}`;
}

function sorted(ids: Iterable<string>): string[] {
  return [...ids].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
}

function staleAll<R extends Reason>(ids: readonly string[], reason: R): Record<string, R> {
  return Object.fromEntries(ids.map((id) => [id, reason]));
}

/** Set equality per state, every unlisted recorded entry current, the named reasons, and the counts. */
function assertStatus(report: StatusReport, expected: Expected): void {
  const byId = new Map<string, StatusLine>();
  for (const line of report.lines) {
    const id = idOf(line);
    expect(byId.has(id), `two status lines for ${id}`).toBe(false);
    byId.set(id, line);
  }
  const idsIn = (state: StatusState): string[] =>
    sorted([...byId.values()].filter((l) => l.state === state).map((l) => idOf(l)));

  const modified = expected.modified ?? [];
  const missing = expected.missing ?? [];
  const staleIds = Object.keys(expected.stale);
  const notRecorded = expected.notRecorded ?? [];
  const listed = new Set([...modified, ...missing, ...staleIds]);
  const current = ALL_IDS.filter((id) => !listed.has(id));

  expect(idsIn('modified'), 'modified').toEqual(sorted(modified));
  expect(idsIn('missing'), 'missing').toEqual(sorted(missing));
  expect(idsIn('stale'), 'stale').toEqual(sorted(staleIds));
  expect(idsIn('not-recorded'), 'not-recorded').toEqual(sorted(notRecorded));
  expect(idsIn('current'), 'current').toEqual(sorted(current));

  const wantReasons: Record<string, string> = {};
  const gotReasons: Record<string, string | undefined> = {};
  for (const [id, reason] of Object.entries(expected.stale)) {
    if (reason === null) continue;
    wantReasons[id] = reason;
    gotReasons[id] = byId.get(id)?.reason;
  }
  expect(gotReasons, 'stale reasons').toEqual(wantReasons);

  expect(report.counts).toEqual({
    current: current.length,
    modified: modified.length,
    missing: missing.length,
    stale: staleIds.length,
    'not-recorded': notRecorded.length,
  });
}

/** One byte of `file` changed in place: size kept, modification time restored (FR-053, SC-004). */
function changeByteInPlace(file: string, index: number, value: number): void {
  const before = fs.statSync(file);
  const bytes = fs.readFileSync(file);
  expect(index).toBeLessThan(bytes.length);
  expect(bytes[index]).not.toBe(value);
  bytes[index] = value;
  fs.writeFileSync(file, bytes);
  fs.utimesSync(file, before.atimeMs / 1000, before.mtimeMs / 1000);
  const after = fs.statSync(file);
  expect(after.size).toBe(before.size);
  expect(after.mtimeMs).toBeCloseTo(before.mtimeMs, 0);
}

/** SC-004's flip of (kind, key): for demo-file the `2` of s1's action value `0.25` becomes `3`; else a middle byte. */
function flipOneByte(f: FixtureProject, kind: ArtifactKind, key: string | undefined): void {
  const file = f.absPathOf(kind, key);
  if (kind === 'demo-file') {
    const text = fs.readFileSync(file, 'utf8');
    const at = text.indexOf('0.25');
    expect(at).toBeGreaterThanOrEqual(0);
    expect(text.indexOf('0.25', at + 1)).toBe(-1);
    changeByteInPlace(file, at + 2, '3'.charCodeAt(0));
    // The digit sits inside segments[s1].actions and nowhere else (so the expected set is SC-005 case 3).
    const changed = JSON.parse(fs.readFileSync(file, 'utf8')) as FixtureDemo;
    expect(changed.segments[0]?.id).toBe('s1');
    expect(changed.segments[0]?.actions[0]?.value).toBe(0.35);
    expect(changed.segments[1]?.actions[0]?.value).toBe(0.75);
    return;
  }
  if (kind === 'plugin-metadata') {
    // Phase 6: the `G` of the adapter's parameter title `Gain` becomes `F` (0x47 ^ 0x01), a byte inside the replay-map
    // part; the authoring view names the parameter with `"name":"Gain"`, so `"title":"Gain"` occurs once.
    const text = fs.readFileSync(file, 'utf8');
    const at = text.indexOf('"title":"Gain"');
    expect(at).toBeGreaterThanOrEqual(0);
    expect(text.indexOf('"title":"Gain"', at + 1)).toBe(-1);
    changeByteInPlace(file, at + '"title":"'.length, 'F'.charCodeAt(0));
    const changed = JSON.parse(fs.readFileSync(file, 'utf8')) as { adapter: { parameters: { title: string }[] } };
    expect(changed.adapter.parameters[0]?.title).toBe('Fain');
    return;
  }
  const bytes = fs.readFileSync(file);
  const index = Math.floor(bytes.length / 2);
  const old = bytes[index];
  if (old === undefined) throw new Error(`${file} is empty`);
  changeByteInPlace(file, index, old ^ 0x01);
}

interface FlipRow {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly stale: Readonly<Record<string, string>>;
}

/**
 * SC-004's expected table (tasks.md T014), derived by hand: an entry's reason is its first input in FR-046 order
 * (plan section 3.2.1) that is modified, missing or stale; `<id> modified` only where the flipped entry is that input.
 */
const FLIP_ROWS: readonly FlipRow[] = [
  {
    kind: 'demo-file',
    stale: {
      'validation-report': 'demo-file modified',
      ...staleAll(REPLAY_S1, 'part segment-replay:s1 changed'),
      'narration-track': 'execution-log:s1 stale',
      subtitles: 'narration-track stale',
      'assembly-config': 'execution-log:s1 stale',
      'final-video': 'assembly-config stale',
    },
  },
  {
    // Phase 6: the flipped byte lies in the replay-map part, so the replay rows name the part (SC-014's reason).
    kind: 'plugin-metadata',
    stale: {
      'validation-report': 'plugin-metadata modified',
      ...staleAll([...REPLAY_S1, ...REPLAY_S2], 'plugin-metadata part replay-map changed'),
      'narration-track': 'execution-log:s1 stale',
      subtitles: 'narration-track stale',
      'assembly-config': 'execution-log:s1 stale',
      'final-video': 'assembly-config stale',
    },
  },
  {
    // Phase 6: the replay rows read the snapshot's part from its bytes (not its entry's state, FR-044), which are as
    // recorded; their next input is the whole plugin-build.
    kind: 'plugin-build',
    stale: {
      'plugin-metadata': 'plugin-build modified',
      'validation-report': 'plugin-metadata stale',
      ...staleAll([...REPLAY_S1, ...REPLAY_S2], 'plugin-build modified'),
      'narration-track': 'execution-log:s1 stale',
      subtitles: 'narration-track stale',
      'assembly-config': 'execution-log:s1 stale',
      'final-video': 'assembly-config stale',
    },
  },
  // No row takes validation-report as an input; it is only `gatedBy` (FR-037).
  { kind: 'validation-report', stale: {} },
  {
    kind: 'execution-log',
    key: 's1',
    stale: {
      'narration-track': 'execution-log:s1 modified',
      subtitles: 'narration-track stale',
      'assembly-config': 'execution-log:s1 modified',
      'final-video': 'assembly-config stale',
    },
  },
  {
    kind: 'screen-recording',
    key: 's1',
    stale: { 'assembly-config': 'screen-recording:s1 modified', 'final-video': 'assembly-config stale' },
  },
  {
    kind: 'plugin-audio',
    key: 's1',
    stale: { 'assembly-config': 'plugin-audio:s1 modified', 'final-video': 'assembly-config stale' },
  },
  {
    kind: 'voice-audio',
    key: 'n1',
    stale: {
      'narration-track': 'voice-audio:n1 modified',
      subtitles: 'narration-track stale',
      'assembly-config': 'narration-track stale',
      'final-video': 'assembly-config stale',
    },
  },
  {
    kind: 'narration-track',
    stale: {
      subtitles: 'narration-track modified',
      'assembly-config': 'narration-track modified',
      'final-video': 'assembly-config stale',
    },
  },
  {
    kind: 'subtitles',
    stale: { 'assembly-config': 'subtitles modified', 'final-video': 'assembly-config stale' },
  },
  { kind: 'assembly-config', stale: { 'final-video': 'assembly-config modified' } },
  { kind: 'final-video', stale: {} },
];

describe('SC-004 one byte', () => {
  const temp = useTempDir();


  it.each(FLIP_ROWS)('$kind flipped', async (row) => {
    const f = await buildFixtureProject(temp.path);
    flipOneByte(f, row.kind, row.key);
    const flipped = row.key === undefined ? row.kind : `${row.kind}:${row.key}`;
    assertStatus(await f.pm.status(), { modified: [flipped], stale: row.stale });
  });
});

/** The common part of every SC-005 case that edits demo.json (spec SC-005). */
function demoEdited(stale: Readonly<Record<string, Reason>>, notRecorded: readonly string[] = []): Expected {
  return {
    modified: ['demo-file'],
    stale: { 'validation-report': 'demo-file modified', ...stale },
    notRecorded,
  };
}

function segmentOf(doc: FixtureDemo, id: string): FixtureDemo['segments'][number] {
  const segment = doc.segments.find((s) => s.id === id);
  if (segment === undefined) throw new Error(`fixture demo has no segment ${id}`);
  return segment;
}

const RENDER_STALE: Readonly<Record<string, Reason>> = {
  'narration-track': null,
  subtitles: null,
  'assembly-config': null,
  'final-video': null,
};

interface TableCase {
  readonly name: string;
  /** The fixture's options, when the case needs a snapshot other than the default one. */
  readonly fixture?: FixtureOptions;
  readonly edit: (f: FixtureProject) => void;
  readonly expected: Expected;
}

/** What the replay rows read below the whole snapshot, every one stale for the same reason (written by hand). */
function replayRowsStale(reason: string): Readonly<Record<string, Reason>> {
  return {
    ...staleAll([...REPLAY_S1, ...REPLAY_S2], reason),
    'narration-track': 'execution-log:s1 stale',
    subtitles: 'narration-track stale',
    'assembly-config': 'execution-log:s1 stale',
    'final-video': 'assembly-config stale',
  };
}

/** Phase 6 FR-054 (b): the snapshot modified, the report stale, every replay row and its dependents stale. */
function replayMapChanged(): Expected {
  return {
    modified: ['plugin-metadata'],
    stale: {
      'validation-report': 'plugin-metadata modified',
      ...replayRowsStale('plugin-metadata part replay-map changed'),
    },
  };
}

/** One adapter preset; its hash is a repeated digit (FR-012). */
const FIXTURE_PRESET = { presetId: 'preset.fixture.one', path: 'C:\\KrateDemo\\One.vstpreset', sha256: '2'.repeat(64) };

/** One pattern: a note on and off (the midi-pattern event forms). */
const FIXTURE_PATTERN: DemoPattern = {
  id: 'pattern.one',
  name: 'One note',
  description: 'One note, held half a second.',
  durationMs: 1000,
  events: [
    { timeMs: 0, type: 'noteOn', channel: 0, note: 60, velocity: 100 },
    { timeMs: 500, type: 'noteOff', channel: 0, note: 60 },
  ],
};

const TABLE_CASES: readonly TableCase[] = [
  {
    name: 'case 1: narration[n1].text changed',
    edit: (f) => {
      const doc = f.demo();
      const n1 = doc.narration.find((n) => n.id === 'n1');
      if (n1 === undefined) throw new Error('fixture demo has no narration n1');
      n1.text = 'A different first sentence.';
      f.writeDemo(doc);
    },
    expected: demoEdited({ 'voice-audio:n1': null, ...RENDER_STALE }),
  },
  {
    name: 'case 2: voice/n1.wav changed',
    edit: (f) => {
      f.writeArtifact('voice-audio', 'n1', 'voice-audio n1 new take\n');
    },
    expected: { modified: ['voice-audio:n1'], stale: RENDER_STALE },
  },
  {
    name: 'case 3: segments[s1].actions changed',
    edit: (f) => {
      const doc = f.demo();
      const s1 = segmentOf(doc, 's1');
      s1.actions = [{ atMs: 0, set: 'p.level', value: 0.5 }];
      f.writeDemo(doc);
    },
    expected: demoEdited({ ...staleAll(REPLAY_S1, null), ...RENDER_STALE }),
  },
  // Case 4 is Phase 6 FR-054's (a) and (b) (specs/krate-demo-phase6/plan.md section 7.2; SC-014): the replay rows read
  // the snapshot's replay-map part, `{adapter, patterns}`, and no longer the whole snapshot.
  {
    name: 'case 4a: a parameter description changed in the snapshot',
    edit: (f) => {
      const snapshot = f.snapshot();
      const [gain] = snapshot.authoring.parameters;
      if (gain === undefined) throw new Error('fixture snapshot has no parameter');
      const described = { ...gain, description: 'The fixture output, described anew.' };
      f.writeSnapshot({ ...snapshot, authoring: { ...snapshot.authoring, parameters: [described] } });
    },
    // Every replay entry stays current; only the report, which takes the whole snapshot, is stale.
    expected: { modified: ['plugin-metadata'], stale: { 'validation-report': 'plugin-metadata modified' } },
  },
  {
    name: 'case 4b: the parameter map changed in the snapshot',
    edit: (f) => {
      const snapshot = f.snapshot();
      f.writeSnapshot({
        ...snapshot,
        adapter: { ...snapshot.adapter, parameters: [{ semanticId: 'output.gain', vstId: 5, title: 'Gain' }] },
      });
    },
    expected: replayMapChanged(),
  },
  {
    name: 'case 4b: a preset file hash changed in the snapshot',
    fixture: { snapshot: (s) => ({ ...s, adapter: { ...s.adapter, presets: [FIXTURE_PRESET] } }) },
    edit: (f) => {
      const snapshot = f.snapshot();
      expect(snapshot.adapter.presets).toEqual([FIXTURE_PRESET]);
      const rehashed = { ...FIXTURE_PRESET, sha256: '3'.repeat(64) };
      f.writeSnapshot({ ...snapshot, adapter: { ...snapshot.adapter, presets: [rehashed] } });
    },
    expected: replayMapChanged(),
  },
  {
    name: 'case 4b: a pattern event changed in the snapshot',
    fixture: {
      snapshot: (s) => ({
        ...s,
        authoring: { ...s.authoring, patterns: [FIXTURE_PATTERN] },
        patterns: [FIXTURE_PATTERN],
      }),
    },
    edit: (f) => {
      const snapshot = f.snapshot();
      expect(snapshot.patterns).toEqual([FIXTURE_PATTERN]);
      const higher = {
        ...FIXTURE_PATTERN,
        events: FIXTURE_PATTERN.events.map((e) => ({ ...e, note: 64 })),
      };
      f.writeSnapshot({ ...snapshot, authoring: { ...snapshot.authoring, patterns: [higher] }, patterns: [higher] });
    },
    expected: replayMapChanged(),
  },
  {
    name: 'case 5: demo.json re-indented only',
    edit: (f) => {
      f.writeDemo(f.demo(), 4);
    },
    expected: demoEdited({}),
  },
  {
    name: 'case 6: segments[s1].title changed only',
    edit: (f) => {
      const doc = f.demo();
      segmentOf(doc, 's1').title = 'A new opening';
      f.writeDemo(doc);
    },
    expected: demoEdited({ 'assembly-config': null, 'final-video': null }),
  },
  {
    name: 'case 7: segment s2 removed, its narration element untouched',
    edit: (f) => {
      const doc = f.demo();
      doc.segments = doc.segments.filter((s) => s.id !== 's2');
      f.writeDemo(doc);
    },
    expected: demoEdited({
      ...staleAll(REPLAY_S2, 'part segment-replay:s2 absent'),
      'narration-track': 'part timeline changed',
      subtitles: 'part timeline changed',
      'assembly-config': 'part titles changed',
      'final-video': 'assembly-config stale',
    }),
  },
  {
    name: 'case 8: demo.json made invalid JSON',
    edit: (f) => {
      f.writeArtifact('demo-file', undefined, '{ "title": "Fixture demo", "segments": [\n');
    },
    expected: demoEdited({
      'execution-log:s1': 'part segment-replay:s1 unreadable',
      'execution-log:s2': 'part segment-replay:s2 unreadable',
      'screen-recording:s1': 'part segment-replay:s1 unreadable',
      'screen-recording:s2': 'part segment-replay:s2 unreadable',
      'plugin-audio:s1': 'part segment-replay:s1 unreadable',
      'plugin-audio:s2': 'part segment-replay:s2 unreadable',
      'voice-audio:n1': 'part narration-text:n1 unreadable',
      'voice-audio:n2': 'part narration-text:n2 unreadable',
      'narration-track': 'voice-audio:n1 stale',
      subtitles: 'part narration unreadable',
      'assembly-config': 'part titles unreadable',
      'final-video': 'assembly-config stale',
    }),
  },
  {
    name: 'case 9: segments[s1].actions lengthened and segments[s2].startTimeMs moved later by the same amount',
    edit: (f) => {
      const doc = f.demo();
      segmentOf(doc, 's1').actions.push({ atMs: 4000, set: 'p.level', value: 0.5 });
      segmentOf(doc, 's2').startTimeMs += 4000;
      f.writeDemo(doc);
    },
    // DS6: s2's three replay entries stay current.
    expected: demoEdited({ ...staleAll(REPLAY_S1, null), ...RENDER_STALE }),
  },
  {
    name: 'case 10: segments[s2].startTimeMs moved only',
    edit: (f) => {
      const doc = f.demo();
      segmentOf(doc, 's2').startTimeMs += 3000;
      f.writeDemo(doc);
    },
    expected: demoEdited({ ...RENDER_STALE, 'narration-track': 'part timeline changed' }),
  },
  {
    name: 'case 11: a third demo segment s3 added, nothing recorded for it',
    edit: (f) => {
      const doc = f.demo();
      doc.segments.push({
        id: 's3',
        title: 'Third',
        startTimeMs: 24000,
        actions: [{ atMs: 0, set: 'p.level', value: 0.5 }],
      });
      f.writeDemo(doc);
    },
    // FR-101: the three keyed replay kinds of s3 and no unkeyed kind.
    expected: demoEdited(
      {
        ...RENDER_STALE,
        'narration-track': 'part timeline changed',
        'assembly-config': 'part titles changed',
      },
      ['execution-log:s3', 'screen-recording:s3', 'plugin-audio:s3'],
    ),
  },
];

describe('SC-005 staleness table', () => {
  const temp = useTempDir();

  it.each(TABLE_CASES)('$name', async ({ fixture, edit, expected }) => {
    const f = await buildFixtureProject(temp.path, fixture);
    edit(f);
    assertStatus(await f.pm.status(), expected);
  });

  it('case 4c: a version 2 snapshot, same adapter and patterns, names both versions; recording is refused', async () => {
    const f = await buildFixtureProject(temp.path);
    f.writeSnapshot({ ...f.snapshot(), schemaVersion: 2 });
    assertStatus(await f.pm.status(), {
      modified: ['plugin-metadata'],
      stale: {
        'validation-report': 'plugin-metadata modified',
        ...replayRowsStale('plugin-metadata part replay-map version 2, reads 1'),
      },
    });

    // The record check refuses a version 2 snapshot (metadata-record.test.ts), so a current entry for one exists only
    // in a project.json written by another hand: the test writes it, with the file's own hash and size.
    const bytes = fs.readFileSync(f.absPathOf('plugin-metadata'));
    const manifestFile = path.join(f.dir, 'project.json');
    const manifest = JSON.parse(fs.readFileSync(manifestFile, 'utf8')) as { artifacts: Record<string, unknown>[] };
    const entry = manifest.artifacts.find((e) => e.kind === 'plugin-metadata');
    if (entry === undefined) throw new Error('fixture: no plugin-metadata entry');
    entry.sha256 = createHash('sha256').update(bytes).digest('hex');
    entry.bytes = bytes.length;
    fs.writeFileSync(manifestFile, `${JSON.stringify(manifest, null, 2)}\n`);

    const pm = await openProject(f.dir, { env: f.env });
    const before = f.manifestBytes();
    let caught: unknown;
    try {
      await pm.record({ kind: 'execution-log', key: 's1', path: f.pathOf('execution-log', 's1') });
    } catch (error) {
      caught = error;
    }
    expect(caught).toBeInstanceOf(ProjectError);
    const error = caught as ProjectError;
    expect(error.code).toBe('E_PART_UNUSABLE');
    expect(error.message).toContain('plugin-metadata part replay-map version 2, reads 1');
    expect(error.subject).toBe('plugin-metadata part replay-map');
    expect(f.manifestBytes()).toEqual(before);
  });

  // Phase 7 SC-016 (specs/krate-demo-phase7/spec.md FR-063, DS5; tasks.md T016): segment-replay picks id, entry, actions.
  it("SC-016 changing segment B's entry stales segment-replay:B only", async () => {
    const f = await buildFixtureProject(temp.path, { record: 'none' });
    const withEntry = (presetId: string): unknown => {
      const doc = f.demo();
      return {
        ...doc,
        segments: doc.segments.map((s) =>
          s.id === 's2' ? { ...s, entry: { presetId, parameters: [{ parameterId: 'p.level', value: 0.5 }] } } : s,
        ),
      };
    };
    f.writeDemo(withEntry('preset.one'));
    await f.recordAll();
    f.writeDemo(withEntry('preset.two'));
    assertStatus(
      await f.pm.status(),
      demoEdited({ ...staleAll(REPLAY_S2, 'part segment-replay:s2 changed'), ...RENDER_STALE }),
    );
  });

  it('case 12: deleted files are missing, dependents stale', async () => {
    const f = await buildFixtureProject(temp.path);
    fs.rmSync(f.absPathOf('voice-audio', 'n1'));
    fs.rmSync(f.absPathOf('screen-recording', 's1'));

    const out: string[] = [];
    const err: string[] = [];
    const code = await runCli(['status', f.dir], {
      cwd: f.root,
      env: f.env,
      stdout: (text) => out.push(text),
      stderr: (text) => err.push(text),
    });
    expect(err.join('')).toBe('');
    expect(code).toBe(0);
    const printed = out.join('').split('\n');
    expect(printed).toContain('missing voice-audio:n1 voice/n1.wav');
    expect(printed).toContain('missing screen-recording:s1 media/segments/s1/screen-recording.mkv');

    assertStatus(await f.pm.status(), {
      missing: ['voice-audio:n1', 'screen-recording:s1'],
      stale: {
        // set voice-audio is narration-track's first input: fingerprint unchanged, n1 first in key order.
        'narration-track': 'voice-audio:n1 missing',
        subtitles: 'narration-track stale',
        // part titles, part timeline and set execution-log are current; set screen-recording is next (FR-046).
        'assembly-config': 'screen-recording:s1 missing',
        'final-video': 'assembly-config stale',
      },
    });
  });
});
