// The manifest: the last writer's tool id, the byte-stable round trip and the writer's order, the atomic write and the
// rename retry (specs/krate-demo-phase4/spec.md FR-021, FR-025, FR-026, SC-002, SC-009; plan PD12, section 3.2.5 and
// section 7 rows "FR-021 tool.version", SC-002, SC-009, PD12; tasks.md T019).
// EXPECTED-RED: `SC-002 round trip / write, read, write gives the same bytes` until T020 (Group 4), every other case
// until T023 (Group 5); each fails with `not implemented yet (T0xx ...)` against the placeholders.
// Expected values never come from the code under test: the round-trip manifest, its paths (this file's own copy of
// the FR-020 table) and its input order are written by hand, the writer's order is computed here from ARTIFACT_KINDS,
// and file hashes come from node:crypto over the bytes on disk.
// Phase 6 (specs/krate-demo-phase6/plan.md PD7, section 7.2; tasks.md T026): the replay rows' second input is the
// snapshot's replay-map part, `{kind, part, fingerprint, snapshotSha256}`.
// Phase 22 (specs/krate-demo-phase22/plan.md 3.9; tasks.md T025): the four published kinds, keyed by the preset.
// Phase 23 (specs/krate-demo-phase23/plan.md 3.7; tasks.md T032): element-areas, keyed by the demo segment.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { nodeFsOps } from '../../src/project/fs-ops.ts';
import { openProject, ProjectError } from '../../src/project/index.ts';
import type {
  ArtifactEntry,
  ArtifactKind,
  FsOps,
  InputRecord,
  Manifest,
  ProjectErrorCode,
  ToolId,
} from '../../src/project/index.ts';
import { ARTIFACT_KINDS } from '../../src/project/kinds.ts';
import { readManifest, serializeManifest } from '../../src/project/manifest.ts';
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

/**
 * The sixteen entries of the fixture, the element areas of its two segments and the published files of two presets in the
 * writer's order (kind index, key code-unit order), written by hand.
 */
const SORTED_IDS: readonly string[] = [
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
  'element-areas:s1',
  'element-areas:s2',
  'voice-audio:n1',
  'voice-audio:n2',
  'narration-track',
  'subtitles',
  'assembly-config',
  'final-video',
  'published-assembly:web',
  'published-assembly:youtube',
  'published-subtitles:web',
  'published-subtitles:youtube',
  'published-thumbnail:web',
  'published-thumbnail:youtube',
  'published-video:web',
  'published-video:youtube',
];

function testPath(kind: ArtifactKind, key?: string): string {
  const template = TEST_PATHS[kind];
  if (!template.includes('<key>')) return template;
  if (key === undefined) throw new Error(`test: ${kind} is keyed and needs a key`);
  return template.replace('<key>', key);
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

// ---- project.json read as plain JSON (never through the code under test) ----

type Json = Record<string, unknown>;

function isJsonObject(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function readJson(file: string): Json {
  const value: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (!isJsonObject(value)) throw new Error(`${file} is not a JSON object`);
  return value;
}

function objectMember(obj: Json, name: string): Json {
  const value = obj[name];
  if (!isJsonObject(value)) throw new Error(`member ${name} is not an object`);
  return value;
}

function stringMember(obj: Json, name: string): string {
  const value = obj[name];
  if (typeof value !== 'string') throw new Error(`member ${name} is not a string`);
  return value;
}

function objectArray(obj: Json, name: string): Json[] {
  const value = obj[name];
  if (!Array.isArray(value)) throw new Error(`member ${name} is not an array`);
  return value.map((item: unknown) => {
    if (!isJsonObject(item)) throw new Error(`an element of ${name} is not an object`);
    return item;
  });
}

function idOf(entry: Json): string {
  const kind = stringMember(entry, 'kind');
  return entry.key === undefined ? kind : `${kind}:${stringMember(entry, 'key')}`;
}

function findEntry(manifest: Json, id: string): Json | undefined {
  return objectArray(manifest, 'artifacts').find((entry) => idOf(entry) === id);
}

function manifestFile(f: FixtureProject): string {
  return path.join(f.dir, 'project.json');
}

/** Rewrites project.json by hand (the test is the writer here, so the edit is outside the code under test). */
function editManifest(f: FixtureProject, edit: (manifest: Json) => void): void {
  const manifest = readJson(manifestFile(f));
  edit(manifest);
  fs.writeFileSync(manifestFile(f), `${JSON.stringify(manifest, null, 2)}\n`);
}

function setToolVersion(manifest: Json, version: string): void {
  objectMember(manifest, 'tool').version = version;
}

function setRecordedByVersion(manifest: Json, id: string, version: string): void {
  const entry = findEntry(manifest, id);
  if (entry === undefined) throw new Error(`no entry ${id} to edit`);
  objectMember(entry, 'recordedBy').version = version;
}

function recordedByVersion(manifest: Json, id: string): string {
  const entry = findEntry(manifest, id);
  if (entry === undefined) throw new Error(`no entry ${id}`);
  return stringMember(objectMember(entry, 'recordedBy'), 'version');
}

// ---- the writer's order, computed here (plan section 3.2.5) ----

function kindIndex(kind: string): number {
  const index = (ARTIFACT_KINDS as readonly string[]).indexOf(kind);
  if (index < 0) throw new Error(`unknown kind ${kind}`);
  return index;
}

function codeUnitCompare(a: string, b: string): number {
  if (a < b) return -1;
  return a > b ? 1 : 0;
}

/** Entries: kind index, then the unkeyed first, then the key in code-unit order. */
function compareEntries(a: Json, b: Json): number {
  const byKind = kindIndex(stringMember(a, 'kind')) - kindIndex(stringMember(b, 'kind'));
  if (byKind !== 0) return byKind;
  const keyA = a.key === undefined ? undefined : stringMember(a, 'key');
  const keyB = b.key === undefined ? undefined : stringMember(b, 'key');
  if (keyA === undefined || keyB === undefined) return (keyA === undefined ? 0 : 1) - (keyB === undefined ? 0 : 1);
  return codeUnitCompare(keyA, keyB);
}

const SHAPE_RANK = { whole: 0, set: 1, part: 2 } as const;
type Shape = keyof typeof SHAPE_RANK;

function shapeOf(input: Json): Shape {
  if (input.part !== undefined) return 'part';
  return input.set === true ? 'set' : 'whole';
}

/** The part name, else the key, else '' (an unkeyed whole input or a set). */
function nameOf(input: Json): string {
  if (input.part !== undefined) return stringMember(input, 'part');
  return input.key === undefined ? '' : stringMember(input, 'key');
}

/** Inputs: kind index, then whole < set < part, then the key or part name in code-unit order. */
function compareInputs(a: Json, b: Json): number {
  const byKind = kindIndex(stringMember(a, 'kind')) - kindIndex(stringMember(b, 'kind'));
  if (byKind !== 0) return byKind;
  const byShape = SHAPE_RANK[shapeOf(a)] - SHAPE_RANK[shapeOf(b)];
  if (byShape !== 0) return byShape;
  return codeUnitCompare(nameOf(a), nameOf(b));
}

function describeInput(input: Json): string {
  const name = nameOf(input);
  return `${shapeOf(input)} ${stringMember(input, 'kind')}${name === '' ? '' : ` ${name}`}`;
}

// ---- the fault seam (PD12) ----

interface FaultyRename {
  readonly fsOps: FsOps;
  readonly calls: () => number;
}

/** An FsOps whose rename rejects with an Error carrying `code` for the first `failures` calls, then really renames. */
function faultyRename(code: string, failures: number): FaultyRename {
  let calls = 0;
  const fsOps: FsOps = {
    writeFile: (file, data) => nodeFsOps.writeFile(file, data),
    rename: (from, to) => {
      calls += 1;
      if (calls <= failures) {
        return Promise.reject(Object.assign(new Error(`injected ${code} rename fault`), { code }));
      }
      return nodeFsOps.rename(from, to);
    },
    rm: (file) => nodeFsOps.rm(file),
  };
  return { fsOps, calls: () => calls };
}

/** Every `*.tmp` anywhere under the project directory. */
function tmpFiles(dir: string): string[] {
  return fs.readdirSync(dir, { recursive: true, encoding: 'utf8' }).filter((name) => name.endsWith('.tmp'));
}

/** Runs `action`, expects a ProjectError with `code` and project.json byte-identical, and returns the error. */
async function refusedUnchanged(
  f: FixtureProject,
  action: () => Promise<unknown>,
  code: ProjectErrorCode,
): Promise<ProjectError> {
  const before = f.manifestBytes();
  let caught: unknown;
  try {
    await action();
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code).toBe(code);
  expect(f.manifestBytes()).toEqual(before);
  return error;
}

const REPORT_PATH = TEST_PATHS['validation-report'];

// ---- the round-trip manifest, written by hand ----

const hex = (digit: string): string => digit.repeat(64);
/** Two repeated digits, for more distinct hashes than there are hex digits. */
const halves = (first: string, second: string): string => first.repeat(32) + second.repeat(32);
const STAMP = '2026-12-17T00:00:00.000Z';
const TOOL: ToolId = { name: 'krate-demo', version: '0.1.0' };

/** Each entry's own hash: a repeated hex digit per entry (no 32-hex run other than a repeated digit, FR-012). */
const ENTRY_HASH: Readonly<Record<string, string>> = {
  'demo-file': hex('1'),
  'plugin-metadata': hex('2'),
  'plugin-build': hex('3'),
  'validation-report': hex('4'),
  'execution-log:s1': hex('5'),
  'execution-log:s2': hex('6'),
  'screen-recording:s1': hex('7'),
  'screen-recording:s2': hex('8'),
  'plugin-audio:s1': hex('9'),
  'plugin-audio:s2': hex('a'),
  'element-areas:s1': halves('5', 'a'),
  'element-areas:s2': halves('5', 'b'),
  'voice-audio:n1': hex('b'),
  'voice-audio:n2': hex('c'),
  'narration-track': hex('d'),
  subtitles: hex('e'),
  'assembly-config': hex('f'),
  'final-video': hex('0'),
  'published-assembly:web': halves('1', 'a'),
  'published-assembly:youtube': halves('1', 'b'),
  'published-subtitles:web': halves('2', 'a'),
  'published-subtitles:youtube': halves('2', 'b'),
  'published-thumbnail:web': halves('3', 'a'),
  'published-thumbnail:youtube': halves('3', 'b'),
  'published-video:web': halves('4', 'a'),
  'published-video:youtube': halves('4', 'b'),
};

function entryHash(id: string): string {
  const hash = ENTRY_HASH[id];
  if (hash === undefined) throw new Error(`no hash for ${id}`);
  return hash;
}

/** Part fingerprints differ from the demo-file hash, so a reader that swapped the two members is seen. */
const PART_FINGERPRINT: Readonly<Record<string, string>> = {
  'segment-replay:s1': hex('7'),
  'segment-replay:s2': hex('8'),
  'narration-text:n1': hex('9'),
  'narration-text:n2': hex('a'),
  narration: hex('b'),
  timeline: hex('c'),
  titles: hex('d'),
};

const SET_FINGERPRINT: Readonly<Record<string, string>> = {
  'execution-log': hex('2'),
  'screen-recording': hex('3'),
  'plugin-audio': hex('4'),
  'voice-audio': hex('5'),
};

function whole(kind: ArtifactKind): InputRecord {
  return { kind, sha256: entryHash(kind) };
}

function setOf(kind: ArtifactKind): InputRecord {
  const fingerprint = SET_FINGERPRINT[kind];
  if (fingerprint === undefined) throw new Error(`no set fingerprint for ${kind}`);
  return { kind, set: true, fingerprint };
}

function part(name: string): InputRecord {
  const fingerprint = PART_FINGERPRINT[name];
  if (fingerprint === undefined) throw new Error(`no part fingerprint for ${name}`);
  return { kind: 'demo-file', part: name, fingerprint, demoFileSha256: entryHash('demo-file') };
}

/** Phase 6 PD7: the snapshot's replay-map part; its fingerprint differs from the snapshot's own hash. */
function replayMapPart(): InputRecord {
  return {
    kind: 'plugin-metadata',
    part: 'replay-map',
    fingerprint: hex('e'),
    snapshotSha256: entryHash('plugin-metadata'),
  };
}

/** FR-046's inputs per kind, already in the writer's order (kind index, whole < set < part, name). */
function sortedInputs(kind: ArtifactKind, key: string | undefined): InputRecord[] {
  switch (kind) {
    case 'plugin-metadata':
      return [whole('plugin-build')];
    case 'validation-report':
      return [whole('demo-file'), whole('plugin-metadata'), whole('plugin-build')];
    case 'execution-log':
    case 'screen-recording':
    case 'plugin-audio':
    case 'element-areas':
      return [part(`segment-replay:${String(key)}`), replayMapPart(), whole('plugin-build')];
    case 'voice-audio':
      return [part(`narration-text:${String(key)}`)];
    case 'narration-track':
      return [part('narration'), part('timeline'), setOf('execution-log'), setOf('voice-audio')];
    case 'subtitles':
      return [part('narration'), part('timeline'), whole('narration-track')];
    case 'assembly-config':
      return [
        part('timeline'),
        part('titles'),
        setOf('execution-log'),
        setOf('screen-recording'),
        setOf('plugin-audio'),
        whole('narration-track'),
        whole('subtitles'),
      ];
    case 'final-video':
      return [
        setOf('screen-recording'),
        setOf('plugin-audio'),
        whole('narration-track'),
        whole('subtitles'),
        whole('assembly-config'),
      ];
    case 'published-assembly':
    case 'published-subtitles':
    case 'published-thumbnail':
    case 'published-video':
      return [
        part('narration'),
        part('timeline'),
        part('titles'),
        setOf('execution-log'),
        setOf('screen-recording'),
        setOf('plugin-audio'),
        whole('narration-track'),
      ];
    case 'demo-file':
    case 'plugin-build':
      return [];
  }
}

const REPLAY: readonly ArtifactKind[] = ['execution-log', 'screen-recording', 'plugin-audio', 'element-areas'];
/** Phase 22: not in the writer's order, so that the recording order is not the sorted one. */
const PUBLISHED: readonly ArtifactKind[] = [
  'published-video', 'published-thumbnail', 'published-subtitles', 'published-assembly',
];

function handEntry(kind: ArtifactKind, key?: string): ArtifactEntry {
  const id = key === undefined ? kind : `${kind}:${key}`;
  return {
    kind,
    ...(key === undefined ? {} : { key }),
    path: testPath(kind, key),
    sha256: entryHash(id),
    bytes: 100 + SORTED_IDS.indexOf(id),
    recordedAt: STAMP,
    recordedBy: TOOL,
    formatVersion: kind === 'plugin-build' || kind === 'plugin-metadata' ? 1 : null,
    inputs: sortedInputs(kind, key),
    ...(REPLAY.includes(kind) ? { gatedBy: entryHash('validation-report') } : {}),
  };
}

/** Every kind, two keys per keyed kind, in the writer's order, with a provenance block (depth 3, 5 members). */
function handManifest(): Manifest {
  return {
    schemaVersion: 1,
    tool: TOOL,
    createdAt: STAMP,
    plugin: { module: 'C:\\krate-demo-fixture\\bundles\\A.vst3' },
    provenance: {
      source: 'manual chapter 3',
      author: 'fixture author',
      tags: ['round', 'trip'],
      weight: 0.5,
      detail: { level: 2, nested: { flag: true, none: null } },
    },
    artifacts: [
      handEntry('demo-file'),
      handEntry('plugin-metadata'),
      handEntry('plugin-build'),
      handEntry('validation-report'),
      handEntry('execution-log', 's1'),
      handEntry('execution-log', 's2'),
      handEntry('screen-recording', 's1'),
      handEntry('screen-recording', 's2'),
      handEntry('plugin-audio', 's1'),
      handEntry('plugin-audio', 's2'),
      handEntry('element-areas', 's1'),
      handEntry('element-areas', 's2'),
      handEntry('voice-audio', 'n1'),
      handEntry('voice-audio', 'n2'),
      handEntry('narration-track'),
      handEntry('subtitles'),
      handEntry('assembly-config'),
      handEntry('final-video'),
      handEntry('published-assembly', 'web'),
      handEntry('published-assembly', 'youtube'),
      handEntry('published-subtitles', 'web'),
      handEntry('published-subtitles', 'youtube'),
      handEntry('published-thumbnail', 'web'),
      handEntry('published-thumbnail', 'youtube'),
      handEntry('published-video', 'web'),
      handEntry('published-video', 'youtube'),
    ],
  };
}

// ---- the cases ----

describe('FR-021 tool is the last writer', () => {
  const temp = useTempDir();

  it('a record and a forget stamp tool.version with the package version and keep every recordedBy', async () => {
    const version = packageVersion();
    expect(version).not.toBe('0.0.1');
    const f = await buildFixtureProject(temp.path);
    editManifest(f, (m) => {
      setToolVersion(m, '0.0.1');
      setRecordedByVersion(m, 'voice-audio:n2', '0.0.1');
    });

    const pm = await openProject(f.dir, { env: f.env });
    await pm.record({ kind: 'demo-file', path: testPath('demo-file') });
    let manifest = readJson(manifestFile(f));
    expect(stringMember(objectMember(manifest, 'tool'), 'version')).toBe(version);
    expect(recordedByVersion(manifest, 'voice-audio:n2')).toBe('0.0.1');
    expect(recordedByVersion(manifest, 'demo-file')).toBe(version);
    const n2 = pm.entries().find((e) => e.kind === 'voice-audio' && e.key === 'n2');
    expect(n2?.recordedBy.version).toBe('0.0.1');

    // The same after forget: put the older tool version back, so the forget's write is what stamps it.
    editManifest(f, (m) => {
      setToolVersion(m, '0.0.1');
    });
    const pm2 = await openProject(f.dir, { env: f.env });
    await pm2.forget({ kind: 'voice-audio', key: 'n1' });
    manifest = readJson(manifestFile(f));
    expect(findEntry(manifest, 'voice-audio:n1')).toBeUndefined();
    expect(stringMember(objectMember(manifest, 'tool'), 'version')).toBe(version);
    expect(recordedByVersion(manifest, 'voice-audio:n2')).toBe('0.0.1');
  });
});

describe('SC-002 round trip', () => {
  const temp = useTempDir();

  it('write, read, write gives the same bytes', async () => {
    const manifest = handManifest();
    expect(manifest.artifacts).toHaveLength(SORTED_IDS.length);
    expect(new Set(manifest.artifacts.map((e) => e.kind))).toEqual(new Set(ARTIFACT_KINDS));

    const first = serializeManifest(manifest);
    fs.writeFileSync(path.join(temp.path, 'project.json'), first);
    const read = await readManifest(temp.path);
    const second = serializeManifest(read);

    expect(second).toBe(first);
    expect(read).toStrictEqual(manifest);
  });

  it('the replay-map part form round-trips, members in order kind, part, fingerprint, snapshotSha256', async () => {
    const manifest = handManifest();
    const replayMap = (m: Json): Json => {
      const entry = findEntry(m, 'execution-log:s1');
      if (entry === undefined) throw new Error('no entry execution-log:s1');
      const input = objectArray(entry, 'inputs').find((i) => i.part === 'replay-map');
      if (input === undefined) throw new Error('execution-log:s1 has no replay-map input');
      return input;
    };
    // Written with its members reversed: the writer restores PD7's order.
    const reversed = JSON.parse(serializeManifest(manifest)) as Json;
    const input = replayMap(reversed);
    const members = Object.entries(input).reverse();
    for (const [name] of members) Reflect.deleteProperty(input, name);
    for (const [name, value] of members) input[name] = value;
    expect(Object.keys(input)).toEqual(['snapshotSha256', 'fingerprint', 'part', 'kind']);
    fs.writeFileSync(path.join(temp.path, 'project.json'), `${JSON.stringify(reversed, null, 2)}\n`);

    const read = await readManifest(temp.path);
    const written = JSON.parse(serializeManifest(read)) as Json;
    expect(Object.keys(replayMap(written))).toEqual(['kind', 'part', 'fingerprint', 'snapshotSha256']);
    expect(replayMap(written)).toStrictEqual({
      kind: 'plugin-metadata',
      part: 'replay-map',
      fingerprint: hex('e'),
      snapshotSha256: entryHash('plugin-metadata'),
    });
    expect(serializeManifest(read)).toBe(serializeManifest(manifest));
  });

  it('the writer sorts entries and inputs', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'none' });
    // plugin-build before plugin-metadata, every keyed kind's later key first: the insertion order is not the
    // writer's order.
    await f.record('demo-file');
    await f.record('plugin-build');
    await f.record('plugin-metadata');
    await f.record('validation-report');
    for (const key of ['s2', 's1']) {
      f.writeArtifact('element-areas', key, `areas of ${key}\n`); // the fixture has no such file
      for (const kind of REPLAY) await f.record(kind, key);
    }
    await f.record('voice-audio', 'n2');
    await f.record('voice-audio', 'n1');
    await f.record('narration-track');
    await f.record('subtitles');
    await f.record('assembly-config');
    await f.record('final-video');
    for (const key of ['youtube', 'web']) {
      for (const kind of PUBLISHED) {
        const file = path.join(f.dir, ...testPath(kind, key).split('/'));
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, `${kind} ${key}\n`);
        await f.pm.record({ kind, key, path: testPath(kind, key) });
      }
    }

    const artifacts = objectArray(readJson(manifestFile(f)), 'artifacts');
    expect(artifacts.map(idOf)).toEqual(SORTED_IDS);
    expect(artifacts.map(idOf)).toEqual([...artifacts].sort(compareEntries).map(idOf));

    for (const entry of artifacts) {
      const inputs = objectArray(entry, 'inputs');
      expect(inputs.map(describeInput), idOf(entry)).toEqual([...inputs].sort(compareInputs).map(describeInput));
    }

    // Two rows whose FR-046 order is not the writer's order, written out by hand (non-vacuity of the loop above).
    const inputsOf = (id: string): string[] => {
      const entry = artifacts.find((e) => idOf(e) === id);
      if (entry === undefined) throw new Error(`no entry ${id}`);
      return objectArray(entry, 'inputs').map(describeInput);
    };
    expect(inputsOf('narration-track')).toEqual([
      'part demo-file narration',
      'part demo-file timeline',
      'set execution-log',
      'set voice-audio',
    ]);
    expect(inputsOf('assembly-config')).toEqual([
      'part demo-file timeline',
      'part demo-file titles',
      'set execution-log',
      'set screen-recording',
      'set plugin-audio',
      'whole narration-track',
      'whole subtitles',
    ]);
    for (const kind of PUBLISHED) {
      expect(inputsOf(`${kind}:web`), kind).toEqual([
        'part demo-file narration',
        'part demo-file timeline',
        'part demo-file titles',
        'set execution-log',
        'set screen-recording',
        'set plugin-audio',
        'whole narration-track',
      ]);
    }
    expect(inputsOf('execution-log:s1')).toEqual([
      'part demo-file segment-replay:s1',
      'part plugin-metadata replay-map',
      'whole plugin-build',
    ]);
  });
});

describe('SC-009 atomic manifest', () => {
  const temp = useTempDir();

  it('a rename failing with EIO refuses the record and leaves project.json and no temporary file', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const faulty = faultyRename('EIO', Number.POSITIVE_INFINITY);
    const pm = await openProject(f.dir, { env: f.env, fsOps: faulty.fsOps });

    const error = await refusedUnchanged(
      f,
      () => pm.record({ kind: 'validation-report', path: REPORT_PATH }),
      'E_WRITE_FAILED',
    );
    expect(error.message).toContain('EIO');
    expect(faulty.calls()).toBe(1);
    expect(tmpFiles(f.dir)).toEqual([]);
    // The in-memory manifest changes only after the rename succeeded (plan section 3.3, PD11).
    expect(pm.entries().some((e) => e.kind === 'validation-report')).toBe(false);
  });
});

describe('PD12 rename retry', () => {
  const temp = useTempDir();

  it('EPERM twice then success', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const faulty = faultyRename('EPERM', 2);
    const pm = await openProject(f.dir, { env: f.env, fsOps: faulty.fsOps });

    await pm.record({ kind: 'validation-report', path: REPORT_PATH });
    expect(faulty.calls()).toBe(3);
    const entry = findEntry(readJson(manifestFile(f)), 'validation-report');
    expect(entry).toBeDefined();
    expect(entry?.sha256).toBe(sha256Of(f.absPathOf('validation-report')));
    expect(tmpFiles(f.dir)).toEqual([]);
  });

  it('EBUSY five times gives up', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const faulty = faultyRename('EBUSY', Number.POSITIVE_INFINITY);
    const pm = await openProject(f.dir, { env: f.env, fsOps: faulty.fsOps });

    const error = await refusedUnchanged(
      f,
      () => pm.record({ kind: 'validation-report', path: REPORT_PATH }),
      'E_WRITE_FAILED',
    );
    expect(error.message).toContain('EBUSY');
    expect(faulty.calls()).toBe(5);
    expect(tmpFiles(f.dir)).toEqual([]);
  });

  it('EACCES is retried, EIO is not', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });

    const eacces = faultyRename('EACCES', 1);
    const pm = await openProject(f.dir, { env: f.env, fsOps: eacces.fsOps });
    await pm.record({ kind: 'validation-report', path: REPORT_PATH });
    expect(eacces.calls()).toBe(2);
    expect(findEntry(readJson(manifestFile(f)), 'validation-report')).toBeDefined();
    expect(tmpFiles(f.dir)).toEqual([]);

    const eio = faultyRename('EIO', 1);
    const pm2 = await openProject(f.dir, { env: f.env, fsOps: eio.fsOps });
    const error = await refusedUnchanged(
      f,
      () => pm2.record({ kind: 'demo-file', path: testPath('demo-file') }),
      'E_WRITE_FAILED',
    );
    expect(error.message).toContain('EIO');
    expect(eio.calls()).toBe(1);
    expect(tmpFiles(f.dir)).toEqual([]);
  });
});
