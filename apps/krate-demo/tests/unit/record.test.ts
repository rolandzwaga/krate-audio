// Recording: the twelve kinds, the replay gate, the fixed paths, the fixed plugin selection and the record refusals
// (specs/krate-demo-phase4/spec.md SC-003, SC-028, SC-030, SC-031, FR-024, FR-039, FR-040, FR-100, FR-102, FR-103;
// plan section 3.3, PD6, PD9 and section 7 rows SC-003, SC-028, SC-030, SC-031 and "FR-024, FR-102, PD9";
// tasks.md T013). EXPECTED-RED until T023: every runtime case fails with `not implemented yet (T023 ...)`.
// Expected hashes come from node:crypto over the bytes on disk, expected paths from this file's own copy of the
// FR-020 table, the provenance size from this file's own canonical writer: never from the code under test.
// Phase 6 (specs/krate-demo-phase6/plan.md PD7, PD8, section 7.2; tasks.md T026): snapshots are written through the
// fixture's snapshot helper, never as literals; a replay entry records the replay-map part.
// Phase 7 (specs/krate-demo-phase7/plan.md section 3.17, PD12; tasks.md T033): reports are the fixture's own
// schema-valid report, and the record check binds them to their inputs.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, expectTypeOf, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { openProject, ProjectError } from '../../src/project/index.ts';
import type {
  ArtifactEntry,
  ArtifactKind,
  ProjectErrorCode,
  ProjectManager,
  RecordRequest,
  StatusLine,
} from '../../src/project/index.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** FR-020, copied by hand (spec.md FR-020); `<key>` is the entry's key. */
const TEST_PATHS: Readonly<Record<ArtifactKind, string>> = {
  'demo-file': 'demo.json',
  'plugin-metadata': 'metadata/plugin-metadata.json',
  'plugin-build': 'metadata/plugin-build.json',
  'validation-report': 'validation/validation-report.json',
  'execution-log': 'execution/segments/<key>/execution-log.json',
  'screen-recording': 'media/segments/<key>/screen-recording.mkv',
  'plugin-audio': 'media/segments/<key>/plugin-audio.wav',
  'element-areas': 'execution/segments/<key>/element-areas.json',
  'voice-audio': 'voice/<key>.wav',
  'narration-track': 'media/narration.wav',
  subtitles: 'media/subtitles.srt',
  'assembly-config': 'render/assembly.json',
  'final-video': 'render/final-demo.mp4',
  'published-assembly': 'publish/<key>/assembly.json',
  'published-subtitles': 'publish/<key>/subtitles.srt',
  'published-thumbnail': 'publish/<key>/thumbnail.jpg',
  'published-video': 'publish/<key>/video.mp4',
};

const KINDS = Object.keys(TEST_PATHS) as ArtifactKind[];
const REPLAY_KINDS: readonly ArtifactKind[] = ['execution-log', 'screen-recording', 'plugin-audio'];
/** What a validation report gates: the three, and the element areas (Phase 23 T032), of which the fixture has no file. */
const GATED_KINDS: readonly ArtifactKind[] = [...REPLAY_KINDS, 'element-areas'];
const DEMO_SEGMENTS = ['s1', 's2'] as const;

function testPath(kind: ArtifactKind, key?: string): string {
  const template = TEST_PATHS[kind];
  if (!template.includes('<key>')) return template;
  if (key === undefined) throw new Error(`test: ${kind} is keyed and needs a key`);
  return template.replace('<key>', key);
}

/** The keys SC-003 records per kind: s1 and s2 for the gated kinds, n1 for voice, a preset for the published kinds, none for the unkeyed. */
function keysOf(kind: ArtifactKind): readonly (string | undefined)[] {
  if (GATED_KINDS.includes(kind)) return DEMO_SEGMENTS;
  if (kind === 'voice-audio') return ['n1'];
  if (kind.startsWith('published-')) return ['web'];
  return [undefined];
}

function packageVersion(): string {
  const file = fileURLToPath(new URL('../../package.json', import.meta.url));
  const pkg: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
    throw new Error('package.json has no string version');
  }
  return pkg.version;
}

function sha256Of(file: string): string {
  return createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

/** A kind name outside the table, typed as a kind so the call compiles (the refusal is the runtime check). */
function foreignKind(name: string): ArtifactKind {
  return name as ArtifactKind;
}

function pluginBuildText(module: string, pluginVersion = '1.0.0', bundleSha256 = '1'.repeat(64)): string {
  return `${JSON.stringify({ schemaVersion: 1, module, pluginVersion, bundleSha256 }, null, 2)}\n`;
}

/** The single entry of (kind, key) in `pm.entries()`. */
function entryOf(pm: ProjectManager, kind: ArtifactKind, key?: string): ArtifactEntry {
  const matches = pm.entries().filter((e) => e.kind === kind && e.key === key);
  expect(matches).toHaveLength(1);
  const entry = matches[0];
  if (entry === undefined) throw new Error(`no entry ${kind}${key === undefined ? '' : `:${key}`}`);
  return entry;
}

function lineOf(lines: readonly StatusLine[], kind: ArtifactKind, key?: string): StatusLine {
  const line = lines.find((l) => l.kind === kind && l.key === key);
  if (line === undefined) throw new Error(`no status line ${kind}${key === undefined ? '' : `:${key}`}`);
  return line;
}

function manifestObject(bytes: Buffer): Record<string, unknown> {
  const value: unknown = JSON.parse(bytes.toString('utf8'));
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error('project.json: no object');
  return value as Record<string, unknown>;
}

/** Runs `action`, expects a ProjectError with `code`, and returns it. */
async function refusal(action: () => Promise<unknown>, code: ProjectErrorCode): Promise<ProjectError> {
  let caught: unknown;
  try {
    await action();
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code).toBe(code);
  return error;
}

/** As `refusal`, and project.json is byte-identical before and after (FR-024, plan section 3.9). */
async function refusedUnchanged(
  f: FixtureProject,
  action: () => Promise<unknown>,
  code: ProjectErrorCode,
): Promise<ProjectError> {
  const before = f.manifestBytes();
  const error = await refusal(action, code);
  expect(f.manifestBytes()).toEqual(before);
  return error;
}

/** Canonical JSON of a flat object of strings, written here (sorted by code unit, no whitespace; FR-036). */
function canonicalFlat(value: Readonly<Record<string, string>>): string {
  const members = Object.entries(value).sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0));
  return `{${members.map(([k, v]) => `${JSON.stringify(k)}:${JSON.stringify(v)}`).join(',')}}`;
}

/** A flat 3-member provenance whose canonical JSON is exactly `size` UTF-8 bytes. */
function provenanceOfSize(size: number): Record<string, string> {
  const shape = (n: number): Record<string, string> => ({ a: 'x'.repeat(n), b: 'b', c: 'c' });
  const base = Buffer.byteLength(canonicalFlat(shape(0)), 'utf8');
  const value = shape(size - base);
  expect(Buffer.byteLength(canonicalFlat(value), 'utf8')).toBe(size);
  return value;
}

function membersProvenance(count: number): Record<string, number> {
  return Object.fromEntries(Array.from({ length: count }, (_, i) => [`m${String(i)}`, i]));
}

async function recordDemoWithProvenance(f: FixtureProject, provenance: unknown): Promise<ArtifactEntry> {
  f.writeDemo({ ...f.demo(), provenance });
  return f.record('demo-file');
}

/**
 * A schema-valid snapshot whose one parameter has another description (Phase 6: written through the fixture's
 * snapshot helper, `minimalSnapshot()` with the fixture's build, so the record check passes).
 */
function writeDescribedSnapshot(f: FixtureProject, description: string): void {
  const snapshot = f.snapshot();
  const [gain] = snapshot.authoring.parameters;
  if (gain === undefined) throw new Error('fixture snapshot has no parameter');
  f.writeSnapshot({ ...snapshot, authoring: { ...snapshot.authoring, parameters: [{ ...gain, description }] } });
}

/** New bytes for SC-003's re-record of (kind, key); plugin-build stays valid. */
function newBytes(f: FixtureProject, kind: ArtifactKind, key: string | undefined): void {
  switch (kind) {
    case 'demo-file':
      f.writeDemo(f.demo(), 4); // re-indented
      return;
    case 'plugin-build':
      f.writeArtifact(kind, key, pluginBuildText(f.module, '1.0.1'));
      return;
    case 'plugin-metadata':
      writeDescribedSnapshot(f, 'The output level of the fixture, regenerated.');
      return;
    case 'validation-report': {
      // Phase 7 PD12: the record check reads the report (FR-062), so the new bytes are the fixture's report re-indented.
      const report: unknown = JSON.parse(f.fixtureReport(sha256Of(f.absPathOf('demo-file'))));
      f.writeArtifact(kind, key, `${JSON.stringify(report, null, 2)}\n`);
      return;
    }
    default:
      f.writeArtifact(kind, key, key === undefined ? `${kind} v2\n` : `${kind} ${key} v2\n`);
  }
}

describe('SC-003 twelve kinds', () => {
  const temp = useTempDir();

  it.each(KINDS)('records %s', async (kind) => {
    const f = await buildFixtureProject(temp.path);
    const version = packageVersion();
    for (const key of keysOf(kind)) {
      newBytes(f, kind, key);
      const returned = await f.record(kind, key);
      const file = f.absPathOf(kind, key);
      const entry = entryOf(f.pm, kind, key);
      expect(returned).toEqual(entry);
      expect(entry.kind).toBe(kind);
      expect(entry.key).toBe(key);
      expect(entry.path).toBe(testPath(kind, key));
      expect(entry.bytes).toBe(fs.statSync(file).size);
      expect(entry.sha256).toBe(sha256Of(file));
      expect(entry.recordedBy).toEqual({ name: 'krate-demo', version });
      // Phase 6 FR-052: a plugin-metadata entry's formatVersion is the snapshot's schemaVersion.
      expect(entry.formatVersion).toBe(kind === 'plugin-build' || kind === 'plugin-metadata' ? 1 : null);
      if (GATED_KINDS.includes(kind)) {
        const report = entryOf(f.pm, 'validation-report');
        expect(report.sha256).toBe(sha256Of(f.absPathOf('validation-report')));
        expect(entry.gatedBy).toBe(report.sha256);
      } else {
        expect(entry.gatedBy).toBeUndefined();
      }
    }
    // Re-recording replaced the entries: still one per (kind, key) of the fixture, which has no published file and no areas.
    const added = kind.startsWith('published-') ? 1 : kind === 'element-areas' ? 2 : 0;
    expect(f.pm.entries()).toHaveLength(16 + added);
  });

  it('refuses parsed-documentation and approved-plan', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    for (const name of ['parsed-documentation', 'approved-plan']) {
      const error = await refusedUnchanged(f, () => f.pm.record({ kind: foreignKind(name), path: 'demo.json' }), 'E_KIND_UNKNOWN');
      expect(error.message).toContain(name);
    }
  });

  it('refuses plugin-build: array, no bundleSha256, schemaVersion 2', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const noHash = `${JSON.stringify({ schemaVersion: 1, module: f.module, pluginVersion: '1.0.0' }, null, 2)}\n`;
    const version2 = `${JSON.stringify(
      { schemaVersion: 2, module: f.module, pluginVersion: '1.0.0', bundleSha256: '1'.repeat(64) },
      null,
      2,
    )}\n`;
    const cases: readonly (readonly [string, ProjectErrorCode])[] = [
      ['[]\n', 'E_PLUGIN_BUILD_INVALID'],
      [noHash, 'E_PLUGIN_BUILD_INVALID'],
      [version2, 'E_PLUGIN_BUILD_VERSION'],
    ];
    for (const [bytes, code] of cases) {
      f.writeArtifact('plugin-build', undefined, bytes);
      const error = await refusedUnchanged(f, () => f.record('plugin-build'), code);
      if (code === 'E_PLUGIN_BUILD_VERSION') expect(error.message).toContain('found 2, this build reads 1');
    }
  });

  it('refuses a plugin-build whose module is not an absolute path (FR-039)', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const bundle = path.win32.basename(f.module);
    // Relative, drive-relative and root-relative: each resolves against the working directory or its drive.
    for (const module of [bundle, `bundles\\${bundle}`, `C:${bundle}`, `\\${bundle}`]) {
      f.writeArtifact('plugin-build', undefined, pluginBuildText(module));
      const error = await refusedUnchanged(f, () => f.record('plugin-build'), 'E_PLUGIN_BUILD_INVALID');
      expect(error.message).toContain('at /module: pattern');
    }
  });

  it('refuses provenance with 33 members or depth 5', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const members = await refusedUnchanged(
      f,
      () => recordDemoWithProvenance(f, membersProvenance(33)),
      'E_PROVENANCE_BOUNDS',
    );
    expect(members.message).toContain('members');
    // provenance is depth 1; a, b, c and d each add one level: the object under d is depth 5.
    const depth = await refusedUnchanged(
      f,
      () => recordDemoWithProvenance(f, { a: { b: { c: { d: { e: 1 } } } } }),
      'E_PROVENANCE_BOUNDS',
    );
    expect(depth.message).toContain('depth');
    // The bounds themselves record.
    await recordDemoWithProvenance(f, membersProvenance(32));
    await recordDemoWithProvenance(f, { a: { b: { c: { d: 1 } } } });
    expect(manifestObject(f.manifestBytes()).provenance).toStrictEqual({ a: { b: { c: { d: 1 } } } });
  });

  it('refuses provenance over 16384 canonical bytes', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const error = await refusedUnchanged(
      f,
      () => recordDemoWithProvenance(f, provenanceOfSize(16385)),
      'E_PROVENANCE_BOUNDS',
    );
    expect(error.message).toContain('size');
    const atBound = provenanceOfSize(16384);
    await recordDemoWithProvenance(f, atBound);
    expect(manifestObject(f.manifestBytes()).provenance).toStrictEqual(atBound);
  });

  it('accepts a provenance array of 40 elements', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const provenance = { sources: Array.from({ length: 40 }, (_, i) => `source ${String(i)}`) };
    await recordDemoWithProvenance(f, provenance);
    expect(manifestObject(f.manifestBytes()).provenance).toStrictEqual(provenance);
  });

  it('re-recording demo-file without provenance removes it', async () => {
    const provenance = { author: 'fixture', sources: ['manual'] };
    const f = await buildFixtureProject(temp.path, { provenance, record: 'roots' });
    expect(manifestObject(f.manifestBytes()).provenance).toStrictEqual(provenance);
    const doc = f.demo();
    delete doc.provenance;
    f.writeDemo(doc);
    await f.record('demo-file');
    expect(manifestObject(f.manifestBytes())).not.toHaveProperty('provenance');
  });
});

/** The four report situations of SC-028; each leaves the replay kinds' own inputs current. */
const REPORT_SITUATIONS = ['no report', 'a stale report', 'a modified report', 'a report for an earlier demo file'] as const;
type ReportSituation = (typeof REPORT_SITUATIONS)[number];

async function arrangeReport(f: FixtureProject, situation: ReportSituation): Promise<void> {
  if (situation === 'no report') {
    expect(f.pm.entries().some((e) => e.kind === 'validation-report')).toBe(false);
    return;
  }
  await f.record('validation-report');
  if (situation === 'a stale report') {
    writeDescribedSnapshot(f, 'The output level of the fixture, after the report.');
    await f.record('plugin-metadata');
  } else if (situation === 'a modified report') {
    f.writeArtifact('validation-report', undefined, '{"verdict":"pass","edited":true}');
  } else {
    f.writeDemo(f.demo(), 4); // the same parts, another hash
    await f.record('demo-file');
  }
  const expected = situation === 'a modified report' ? 'modified' : 'stale';
  expect(lineOf((await f.pm.status()).lines, 'validation-report').state).toBe(expected);
}

describe('SC-028 replay gate', () => {
  const temp = useTempDir();

  const refusedCases = GATED_KINDS.flatMap((kind) => REPORT_SITUATIONS.map((situation) => [kind, situation] as const));

  it.each(refusedCases)('%s:s1 is refused with %s', async (kind, situation) => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    await arrangeReport(f, situation);
    newBytes(f, kind, 's1');
    const error = await refusedUnchanged(f, () => f.record(kind, 's1'), 'E_NOT_GATED');
    expect(error.message).toContain('validation-report');
  });

  it.each(GATED_KINDS)('%s records with a current report and is gated by it', async (kind) => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    newBytes(f, kind, 's1');
    const report = await f.record('validation-report');
    expect(report.sha256).toBe(sha256Of(f.absPathOf('validation-report')));
    const entry = await f.record(kind, 's1');
    expect(entry.gatedBy).toBe(report.sha256);
    expect(entryOf(f.pm, kind, 's1').gatedBy).toBe(report.sha256);
    // Phase 6 PD7: the second input is the snapshot's replay-map part, bound to the snapshot's recorded hash.
    const replayMap = entry.inputs[1];
    if (replayMap === undefined) throw new Error(`${kind}:s1 has no second input`);
    expect(Object.keys(replayMap)).toEqual(['kind', 'part', 'fingerprint', 'snapshotSha256']);
    expect(replayMap).toMatchObject({
      kind: 'plugin-metadata',
      part: 'replay-map',
      snapshotSha256: sha256Of(f.absPathOf('plugin-metadata')),
    });
    expect('fingerprint' in replayMap ? replayMap.fingerprint : '').toMatch(/^[0-9a-f]{64}$/);
  });

  it.each(GATED_KINDS)('%s with a changed demo.json and no report names demo-file first', async (kind) => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    newBytes(f, kind, 's1');
    f.writeDemo({ ...f.demo(), title: 'Changed on disk' });
    const error = await refusedUnchanged(f, () => f.record(kind, 's1'), 'E_INPUT_NOT_CURRENT');
    expect(error.message).toContain('demo-file modified');
  });
});

/** The fixture's report for the current demo.json, parsed, changed by `edit` and written as JSON (Phase 7 PD12). */
function writeEditedReport(f: FixtureProject, edit: (report: Record<string, unknown>) => void): void {
  const report = manifestObject(Buffer.from(f.fixtureReport(sha256Of(f.absPathOf('demo-file')))));
  edit(report);
  f.writeArtifact('validation-report', undefined, `${JSON.stringify(report)}\n`);
}

/** The object member `name` of `report` (the fixture's report has `snapshot` and `pluginBuild` objects). */
function memberObject(report: Record<string, unknown>, name: string): Record<string, unknown> {
  const value = report[name];
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error(`report.${name}: no object`);
  return value as Record<string, unknown>;
}

// Phase 7 (specs/krate-demo-phase7/plan.md section 3.17, PD12; tasks.md T033): the report's content binds it to the
// inputs recorded for it, and only a report with `valid: true` gates a replay record.
describe('SC-015 and FR-062 report content', () => {
  const temp = useTempDir();

  it('SC-015 a report with valid false does not gate', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    f.writeArtifact('validation-report', undefined, f.fixtureReport(sha256Of(f.absPathOf('demo-file')), false));
    await f.record('validation-report');
    expect(lineOf((await f.pm.status()).lines, 'validation-report').state).toBe('current');
    const error = await refusedUnchanged(f, () => f.record('execution-log', 's1'), 'E_NOT_GATED');
    expect(error.message).toContain('validation-report has errors');
    expect(error.subject).toBe('validation-report');
  });

  it('SC-015 a report for another demo file is E_REPORT_INVALID', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const other = '2'.repeat(64);
    f.writeArtifact('validation-report', undefined, f.fixtureReport(other));
    const error = await refusedUnchanged(f, () => f.record('validation-report'), 'E_REPORT_INVALID');
    expect(error.subject).toBe('validation-report');
    expect(error.message).toContain('demoFile.sha256');
    expect(error.message).toContain(other);
    expect(error.message).toContain(sha256Of(f.absPathOf('demo-file')));
  });

  it('FR-062 a report of another schemaVersion is E_REPORT_INVALID naming it', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    writeEditedReport(f, (report) => {
      report.schemaVersion = 2;
    });
    const error = await refusedUnchanged(f, () => f.record('validation-report'), 'E_REPORT_INVALID');
    expect(error.message).toContain('found 2, this build reads 1');
  });

  it('FR-062 a report of schemaVersion 1 with outline removed is E_REPORT_INVALID', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    writeEditedReport(f, (report) => {
      delete report.outline;
    });
    const error = await refusedUnchanged(f, () => f.record('validation-report'), 'E_REPORT_INVALID');
    expect(error.message).toContain('outline');
  });

  it('FR-062 a report naming another snapshot hash is E_REPORT_INVALID', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const other = '3'.repeat(64);
    writeEditedReport(f, (report) => {
      memberObject(report, 'snapshot').sha256 = other;
    });
    const error = await refusedUnchanged(f, () => f.record('validation-report'), 'E_REPORT_INVALID');
    expect(error.message).toContain('snapshot.sha256');
    expect(error.message).toContain(other);
    expect(error.message).toContain(sha256Of(f.absPathOf('plugin-metadata')));
  });

  it('FR-062 a report naming another bundleSha256 is E_REPORT_INVALID', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const other = '4'.repeat(64);
    writeEditedReport(f, (report) => {
      memberObject(report, 'pluginBuild').bundleSha256 = other;
    });
    const error = await refusedUnchanged(f, () => f.record('validation-report'), 'E_REPORT_INVALID');
    expect(error.message).toContain('pluginBuild.bundleSha256');
    expect(error.message).toContain(other);
    expect(error.message).toContain('1'.repeat(64)); // the fixture's plugin-build.json bundleSha256
  });
});

describe('SC-030 fixed path', () => {
  const temp = useTempDir();

  const wrongPaths: readonly (readonly [ArtifactKind, string | undefined, string, string])[] = [
    ['screen-recording', 's1', 'media/segments/s2/screen-recording.mkv', 'media/segments/s1/screen-recording.mkv'],
    ['screen-recording', 's1', 'media/screen-recording.mkv', 'media/segments/s1/screen-recording.mkv'],
    ['screen-recording', 's1', 'media/segments/s1/other.mkv', 'media/segments/s1/screen-recording.mkv'],
    ['screen-recording', 's1', 'media/segments/s1/Screen-Recording.mkv', 'media/segments/s1/screen-recording.mkv'],
    ['screen-recording', 's1', 'media\\segments\\s1\\screen-recording.mkv', 'media/segments/s1/screen-recording.mkv'],
    ['narration-track', undefined, 'media/narration2.wav', 'media/narration.wav'],
    ['execution-log', 's1', 'execution/execution-log.json', 'execution/segments/s1/execution-log.json'],
  ];

  it.each(wrongPaths)('%s:%s at %s is refused naming %s', async (kind, key, at, expected) => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    await f.record('validation-report');
    const file = path.join(f.dir, at);
    if (!fs.existsSync(file)) {
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, 'a file at the wrong path\n');
    }
    expect(fs.statSync(file).isFile()).toBe(true);
    const request: RecordRequest = key === undefined ? { kind, path: at } : { kind, key, path: at };
    const error = await refusedUnchanged(f, () => f.pm.record(request), 'E_PATH_NOT_KIND_PATH');
    expect(error.message).toContain(expected);
    expect(expected).toBe(testPath(kind, key));
  });
});

describe('SC-031 plugin selection fixed', () => {
  const temp = useTempDir();

  it('ProjectManager exposes no operation that sets the plugin (type level)', () => {
    expectTypeOf<keyof ProjectManager>().toEqualTypeOf<
      'projectDir' | 'pluginModule' | 'entries' | 'record' | 'forget' | 'status' | 'trace'
    >();
  });

  it('refuses another bundle, accepts the same bundle in another case, re-records a rebuild', async () => {
    const f = await buildFixtureProject(temp.path);
    const bundleB = fs.realpathSync.native(path.join(f.root, 'bundles', 'B.vst3'));

    f.writeArtifact('plugin-build', undefined, pluginBuildText(bundleB));
    const mismatch = await refusedUnchanged(f, () => f.record('plugin-build'), 'E_MODULE_MISMATCH');
    expect(mismatch.message.toLowerCase()).toContain(bundleB.toLowerCase());
    expect(mismatch.message.toLowerCase()).toContain(f.module.toLowerCase());

    f.writeArtifact('plugin-build', undefined, pluginBuildText(f.module.toUpperCase()));
    await f.record('plugin-build');

    f.writeArtifact('plugin-build', undefined, pluginBuildText(f.module, '1.0.0', '2'.repeat(64)));
    await f.record('plugin-build');
    const build = entryOf(f.pm, 'plugin-build');
    expect(build.sha256).toBe(sha256Of(f.absPathOf('plugin-build')));

    const lines = (await f.pm.status()).lines;
    expect(lineOf(lines, 'plugin-build').state).toBe('current');
    expect(lineOf(lines, 'plugin-metadata')).toMatchObject({ state: 'stale', reason: 'plugin-build changed' });
    expect(lineOf(lines, 'validation-report')).toMatchObject({ state: 'stale', reason: 'plugin-metadata stale' });
    // Phase 6: the replay rows read the snapshot's replay-map part (unchanged bytes), then the whole plugin-build.
    for (const kind of REPLAY_KINDS) {
      for (const key of DEMO_SEGMENTS) {
        expect(lineOf(lines, kind, key)).toMatchObject({ state: 'stale', reason: 'plugin-build changed' });
      }
    }

    expect(f.pm.pluginModule).toBe(f.module);
    expect(manifestObject(f.manifestBytes()).plugin).toEqual({ module: f.module });
  });

  it('a project created through a junction stores the real path; plugin-build spellings compare by bundle', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'none' });
    const junction = path.join(temp.path, 'J');
    temp.junction(junction, path.join(temp.path, 'bundles'));
    const throughJunction = path.join(junction, 'A.vst3');
    const dir2 = path.join(temp.path, 'project2');

    const stderr: string[] = [];
    const code = await runCli(['init', dir2, '--module', throughJunction], {
      cwd: temp.path,
      env: f.env,
      stdout: () => undefined,
      stderr: (text) => {
        stderr.push(text);
      },
    });
    expect(stderr.join('')).toBe('');
    expect(code).toBe(0);

    const pm2 = await openProject(dir2, { env: f.env });
    expect(pm2.pluginModule).toBe(f.module);
    const manifest2 = (): Buffer => fs.readFileSync(path.join(dir2, 'project.json'));
    expect(manifestObject(manifest2()).plugin).toEqual({ module: f.module });

    const buildFile = path.join(dir2, 'metadata', 'plugin-build.json');
    fs.writeFileSync(buildFile, pluginBuildText(throughJunction));
    const recorded = await pm2.record({ kind: 'plugin-build', path: 'metadata/plugin-build.json' });
    expect(recorded.sha256).toBe(sha256Of(buildFile));

    fs.writeFileSync(buildFile, pluginBuildText(path.join(temp.path, 'gone', 'A.vst3')));
    const before = manifest2();
    await refusal(() => pm2.record({ kind: 'plugin-build', path: 'metadata/plugin-build.json' }), 'E_MODULE_MISMATCH');
    expect(manifest2()).toEqual(before);
    expect(pm2.pluginModule).toBe(f.module);
  });
});

interface RefusalCase {
  readonly name: string;
  readonly fixture: 'none' | 'roots';
  readonly arrange: (f: FixtureProject) => Promise<unknown>;
  readonly request: RecordRequest;
  readonly code: ProjectErrorCode;
  readonly names: string;
}

const REFUSAL_CASES: readonly RefusalCase[] = [
  {
    name: 'file missing: demo-file without demo.json',
    fixture: 'none',
    arrange: (f) => {
      fs.rmSync(f.absPathOf('demo-file'));
      return Promise.resolve();
    },
    request: { kind: 'demo-file', path: 'demo.json' },
    code: 'E_FILE_MISSING',
    names: 'demo.json',
  },
  {
    // Phase 6 PD8: the snapshot's build stamp is checked against plugin-build in the kind's own check (step 7),
    // before the inputs (step 8), so the refusal is the stamp's, naming the same missing entry.
    name: 'stamp: plugin-metadata before plugin-build',
    fixture: 'none',
    arrange: () => Promise.resolve(),
    request: { kind: 'plugin-metadata', path: 'metadata/plugin-metadata.json' },
    code: 'E_PLUGIN_METADATA_STAMP',
    names: 'plugin-build not recorded',
  },
  {
    name: 'input not recorded: validation-report without plugin-metadata',
    fixture: 'none',
    arrange: async (f) => {
      await f.record('demo-file');
      await f.record('plugin-build');
    },
    request: { kind: 'validation-report', path: 'validation/validation-report.json' },
    code: 'E_INPUT_NOT_RECORDED',
    names: 'plugin-metadata not recorded',
  },
  {
    name: 'unkeyed kind with a key: narration-track:x',
    fixture: 'roots',
    arrange: () => Promise.resolve(),
    request: { kind: 'narration-track', key: 'x', path: 'media/narration.wav' },
    code: 'E_KEY_FORBIDDEN',
    names: 'narration-track',
  },
  {
    name: 'part absent: screen-recording:s9, no segment s9',
    fixture: 'roots',
    arrange: async (f) => {
      await f.record('validation-report');
      f.writeArtifact('screen-recording', 's9', 'screen-recording s9\n');
    },
    request: { kind: 'screen-recording', key: 's9', path: 'media/segments/s9/screen-recording.mkv' },
    code: 'E_PART_UNUSABLE',
    names: 'part segment-replay:s9 absent',
  },
  {
    name: 'part unreadable: execution-log:s1 after a non-JSON demo.json is recorded',
    fixture: 'roots',
    arrange: async (f) => {
      await f.record('validation-report');
      f.writeArtifact('demo-file', undefined, 'this is not JSON {\n');
      await f.record('demo-file'); // a non-JSON demo file records (spec Edge cases)
    },
    request: { kind: 'execution-log', key: 's1', path: 'execution/segments/s1/execution-log.json' },
    code: 'E_PART_UNUSABLE',
    names: 'part segment-replay:s1 unreadable',
  },
];

describe('record refusals', () => {
  const temp = useTempDir();

  it.each(REFUSAL_CASES)('$name', async ({ fixture, arrange, request, code, names }) => {
    const f = await buildFixtureProject(temp.path, { record: fixture });
    await arrange(f);
    const error = await refusedUnchanged(f, () => f.pm.record(request), code);
    expect(error.message).toContain(names);
  });
});
