// The manifest reader, writer and serializer at module level (specs/krate-demo-phase4/spec.md FR-021, FR-022, FR-025
// to FR-027, FR-033 reader half; plan section 3.2.5, PD12, PD13; tasks.md T020). Phase 6 PD7 (tasks.md T026): the
// replay-map part form is normalized to kind, part, fingerprint, snapshotSha256.
// Expected values never come from the code under test: every manifest, message fragment and order is written here,
// and the files on disk are read with node:fs.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/errors.ts';
import type { ProjectErrorCode } from '../../src/project/errors.ts';
import { nodeFsOps } from '../../src/project/fs-ops.ts';
import type { FsOps } from '../../src/project/fs-ops.ts';
import type { ArtifactEntry, InputRecord, Manifest, ToolId } from '../../src/project/manifest.ts';
import { readManifest, serializeManifest, writeManifestAtomic } from '../../src/project/manifest.ts';
import { validateManifestShape, validatePluginBuildShape } from '../../src/project/schema.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const hex = (digit: string): string => digit.repeat(64);
const STAMP = '2026-12-17T00:00:00.000Z';
const OLD_TOOL: ToolId = { name: 'krate-demo', version: '0.0.1' };
const MODULE = 'C:\\krate-demo-fixture\\bundles\\A.vst3';

function packageVersion(): string {
  const file = fileURLToPath(new URL('../../package.json', import.meta.url));
  const pkg: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
    throw new Error('package.json has no string version');
  }
  return pkg.version;
}

type Json = Record<string, unknown>;

function isJsonObject(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function asObject(value: unknown): Json {
  if (!isJsonObject(value)) throw new Error('not a JSON object');
  return value;
}

function asObjects(value: unknown): Json[] {
  if (!Array.isArray(value)) throw new Error('not an array');
  return value.map((item: unknown) => asObject(item));
}

/** A raw manifest (plain JSON) with the given artifacts and optional provenance. */
function rawManifest(artifacts: readonly Json[], provenance?: Json): Json {
  return {
    schemaVersion: 1,
    tool: { name: 'krate-demo', version: '0.1.0' },
    createdAt: STAMP,
    plugin: { module: MODULE },
    ...(provenance === undefined ? {} : { provenance }),
    artifacts,
  };
}

function rawScreenRecording(key: string, entryPath: string): Json {
  return {
    kind: 'screen-recording',
    key,
    path: entryPath,
    sha256: hex('7'),
    bytes: 10,
    recordedAt: STAMP,
    recordedBy: { name: 'krate-demo', version: '0.1.0' },
    formatVersion: null,
    inputs: [],
    gatedBy: hex('4'),
  };
}

function membersObject(count: number): Json {
  return Object.fromEntries(Array.from({ length: count }, (_, i) => [`m${String(i)}`, i]));
}

/** Writes `text` (or a JSON value as two-space JSON) to project.json in `dir`. */
function writeProjectJson(dir: string, content: string | Json): void {
  const text = typeof content === 'string' ? content : `${JSON.stringify(content, null, 2)}\n`;
  fs.writeFileSync(path.join(dir, 'project.json'), text);
}

async function refusal(action: Promise<unknown>, code: ProjectErrorCode): Promise<ProjectError> {
  let caught: unknown;
  try {
    await action;
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code, error.message).toBe(code);
  return error;
}

function tmpFiles(dir: string): string[] {
  return fs.readdirSync(dir, { recursive: true, encoding: 'utf8' }).filter((name) => name.endsWith('.tmp'));
}

describe('readManifest order', () => {
  const temp = useTempDir();

  it('no project.json is E_MANIFEST_MISSING', async () => {
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_MISSING');
    expect(error.message).toContain('project.json');
  });

  it('text that is not JSON is E_MANIFEST_NOT_JSON', async () => {
    writeProjectJson(temp.path, '{ "schemaVersion": 1, ');
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_NOT_JSON');
    expect(error.message).toContain('project.json');
  });

  it('schemaVersion 2 with an unknown member is E_MANIFEST_VERSION naming newer (version before schema)', async () => {
    writeProjectJson(temp.path, { ...rawManifest([]), schemaVersion: 2, extra: true });
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_VERSION');
    expect(error.message).toContain('project.json');
    expect(error.message).toContain('found 2, this build reads 1');
    expect(error.message).toContain('newer');
  });

  it('schemaVersion 0 is E_MANIFEST_VERSION without newer', async () => {
    writeProjectJson(temp.path, { ...rawManifest([]), schemaVersion: 0 });
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_VERSION');
    expect(error.message).toContain('found 0, this build reads 1');
    expect(error.message).not.toContain('newer');
  });

  it('an unknown member is E_MANIFEST_SCHEMA naming project.json, the instance path and the keyword', async () => {
    writeProjectJson(temp.path, { ...rawManifest([]), plugin: { module: MODULE, extra: 1 } });
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_SCHEMA');
    expect(error.message).toContain('project.json');
    expect(error.message).toContain('/plugin');
    expect(error.message).toContain('additionalProperties');
  });

  const S1_PATH = 'media/segments/s1/screen-recording.mkv';
  const SEMANTIC: readonly (readonly [string, Json, readonly string[]])[] = [
    [
      'duplicate entry',
      rawManifest([rawScreenRecording('s1', S1_PATH), rawScreenRecording('s1', S1_PATH)]),
      ['screen-recording:s1', 'duplicate entry'],
    ],
    [
      'keys differing only in case',
      rawManifest([
        rawScreenRecording('s1', S1_PATH),
        rawScreenRecording('S1', 'media/segments/S1/screen-recording.mkv'),
      ]),
      ['screen-recording:S1', 'keys differ only in case: s1, S1'],
    ],
    [
      'a path that is not the kind path',
      rawManifest([rawScreenRecording('s1', 'media/x.mkv')]),
      ['screen-recording:s1', `path media/x.mkv, expected ${S1_PATH}`],
    ],
    [
      'the provenance members bound',
      rawManifest([], { inner: membersObject(33) }),
      ['provenance members bound'],
    ],
    ['the provenance depth bound', rawManifest([], { a: { b: { c: { d: { e: 1 } } } } }), ['provenance depth bound']],
    ['the provenance size bound', rawManifest([], { a: 'x'.repeat(16400) }), ['provenance size bound']],
  ];

  it.each(SEMANTIC)('a semantic refusal is E_MANIFEST_SCHEMA: %s', async (_name, manifest, fragments) => {
    // The schema accepts it, so the refusal proves the semantic check.
    expect(validateManifestShape(manifest)).toEqual([]);
    writeProjectJson(temp.path, manifest);
    const error = await refusal(readManifest(temp.path), 'E_MANIFEST_SCHEMA');
    expect(error.message).toContain('project.json');
    for (const fragment of fragments) expect(error.message).toContain(fragment);
  });

  it('a manifest within every rule reads back as parsed', async () => {
    const manifest = rawManifest(
      [rawScreenRecording('s1', S1_PATH), rawScreenRecording('s2', 'media/segments/s2/screen-recording.mkv')],
      { inner: membersObject(32), a: { b: { c: 1 } } },
    );
    writeProjectJson(temp.path, manifest);
    expect(await readManifest(temp.path)).toStrictEqual(manifest);
  });
});

describe('schema shapes', () => {
  it('validatePluginBuildShape accepts a plugin-build and names the keyword of a bad one', () => {
    const good = { schemaVersion: 1, module: MODULE, pluginVersion: '1.2.3', bundleSha256: hex('1') };
    expect(validatePluginBuildShape(good)).toEqual([]);
    const issues = validatePluginBuildShape({ ...good, extra: true });
    expect(issues.length).toBeGreaterThan(0);
    expect(issues[0]?.keyword).toBe('additionalProperties');
    expect(issues[0]?.instancePath).toBe('');
    expect(issues[0]?.message.length).toBeGreaterThan(0);
  });

  it('validateManifestShape names the instance path of a bad entry', () => {
    const issues = validateManifestShape(rawManifest([{ ...rawScreenRecording('s1', 'x'), bytes: -1 }]));
    expect(issues.map((i) => `${i.instancePath} ${i.keyword}`)).toContain('/artifacts/0/bytes minimum');
  });
});

// ---- serializeManifest ----

function entry(
  kind: ArtifactEntry['kind'],
  key: string | undefined,
  entryPath: string,
  inputs: readonly InputRecord[],
  gatedBy?: string,
): ArtifactEntry {
  return {
    kind,
    ...(key === undefined ? {} : { key }),
    path: entryPath,
    sha256: hex('1'),
    bytes: 5,
    recordedAt: STAMP,
    recordedBy: OLD_TOOL,
    formatVersion: kind === 'plugin-build' ? 1 : null,
    inputs,
    ...(gatedBy === undefined ? {} : { gatedBy }),
  };
}

/** Entries out of the writer's order, inputs out of it too, every object's members in a scrambled order. */
function scrambledManifest(): Manifest {
  const narrationTrack = entry('narration-track', undefined, 'media/narration.wav', [
    { fingerprint: hex('2'), set: true, kind: 'voice-audio' },
    { kind: 'demo-file', part: 'timeline', demoFileSha256: hex('3'), fingerprint: hex('4') },
    { kind: 'execution-log', set: true, fingerprint: hex('5') },
    { demoFileSha256: hex('3'), fingerprint: hex('6'), part: 'narration', kind: 'demo-file' },
  ]);
  const report = entry('validation-report', undefined, 'validation/validation-report.json', [
    { kind: 'plugin-build', sha256: hex('7') },
    { kind: 'demo-file', part: 'titles', fingerprint: hex('8'), demoFileSha256: hex('3') },
    { sha256: hex('3'), kind: 'demo-file' },
    { kind: 'voice-audio', key: 'n2', sha256: hex('9') },
    { kind: 'plugin-metadata', sha256: hex('a') },
    { sha256: hex('b'), key: 'n1', kind: 'voice-audio' },
  ]);
  // Phase 6 PD7: the replay-map part form, its members scrambled too.
  const log = entry(
    'execution-log',
    's1',
    'execution/segments/s1/execution-log.json',
    [
      { kind: 'plugin-build', sha256: hex('7') },
      { snapshotSha256: hex('a'), fingerprint: hex('e'), part: 'replay-map', kind: 'plugin-metadata' },
      { fingerprint: hex('f'), demoFileSha256: hex('3'), kind: 'demo-file', part: 'segment-replay:s1' },
    ],
    hex('c'),
  );
  const scrambledEntry = {
    inputs: [],
    formatVersion: 1,
    recordedBy: { version: '0.0.1', name: 'krate-demo' },
    recordedAt: STAMP,
    bytes: 7,
    sha256: hex('d'),
    path: 'metadata/plugin-build.json',
    kind: 'plugin-build',
  } as const satisfies ArtifactEntry;
  return {
    artifacts: [
      narrationTrack,
      entry('voice-audio', 'n2', 'voice/n2.wav', []),
      report,
      log,
      entry('voice-audio', 'N1', 'voice/N1.wav', []),
      entry('demo-file', undefined, 'demo.json', []),
      scrambledEntry,
      entry('execution-log', 'S0', 'execution/segments/S0/execution-log.json', [], hex('c')),
    ],
    provenance: { zeta: 1, alpha: { y: 2, b: 3 } },
    plugin: { module: MODULE },
    createdAt: STAMP,
    tool: { version: '0.0.1', name: 'krate-demo' },
    schemaVersion: 1,
  };
}

function text(obj: Json, name: string): string {
  const value = obj[name];
  if (typeof value !== 'string') throw new Error(`member ${name} is not a string`);
  return value;
}

function idOf(e: Json): string {
  return e.key === undefined ? text(e, 'kind') : `${text(e, 'kind')}:${text(e, 'key')}`;
}

describe('serializeManifest', () => {
  const temp = useTempDir();

  it('two-space indent, LF only, one final newline', () => {
    const text = serializeManifest(scrambledManifest());
    expect(text).not.toContain('\r');
    expect(text.endsWith('}\n')).toBe(true);
    expect(text.endsWith('\n\n')).toBe(false);
    expect(text).toBe(`${JSON.stringify(JSON.parse(text), null, 2)}\n`);
    expect(text.startsWith('{\n  "schemaVersion": 1,\n  "tool": {\n    "name": "krate-demo",\n')).toBe(true);
  });

  it('writes the fixed member order and omits absent optional members', () => {
    const parsed = asObject(JSON.parse(serializeManifest(scrambledManifest())));
    expect(Object.keys(parsed)).toEqual(['schemaVersion', 'tool', 'createdAt', 'plugin', 'provenance', 'artifacts']);
    expect(Object.keys(asObject(parsed.tool))).toEqual(['name', 'version']);
    // provenance is written as it was given, its own member order kept.
    expect(Object.keys(asObject(parsed.provenance))).toEqual(['zeta', 'alpha']);
    expect(Object.keys(asObject(asObject(parsed.provenance).alpha))).toEqual(['y', 'b']);

    const entries = asObjects(parsed.artifacts);
    const byId = (id: string): Json => {
      const found = entries.find((e) => idOf(e) === id);
      if (found === undefined) throw new Error(`no ${id}`);
      return found;
    };
    const unkeyed = ['kind', 'path', 'sha256', 'bytes', 'recordedAt', 'recordedBy', 'formatVersion', 'inputs'];
    expect(Object.keys(byId('plugin-build'))).toEqual(unkeyed);
    expect(Object.keys(asObject(byId('plugin-build').recordedBy))).toEqual(['name', 'version']);
    expect(Object.keys(byId('voice-audio:n2'))).toEqual(['kind', 'key', ...unkeyed.slice(1)]);
    expect(Object.keys(byId('execution-log:s1'))).toEqual(['kind', 'key', ...unkeyed.slice(1), 'gatedBy']);

    const inputKeys = (id: string): string[][] => asObjects(byId(id).inputs).map((i) => Object.keys(i));
    expect(inputKeys('narration-track')).toEqual([
      ['kind', 'part', 'fingerprint', 'demoFileSha256'],
      ['kind', 'part', 'fingerprint', 'demoFileSha256'],
      ['kind', 'set', 'fingerprint'],
      ['kind', 'set', 'fingerprint'],
    ]);
    expect(inputKeys('validation-report')).toContainEqual(['kind', 'key', 'sha256']);
    expect(inputKeys('validation-report')).toContainEqual(['kind', 'sha256']);
    expect(inputKeys('execution-log:s1')).toEqual([
      ['kind', 'part', 'fingerprint', 'demoFileSha256'],
      ['kind', 'part', 'fingerprint', 'snapshotSha256'],
      ['kind', 'sha256'],
    ]);

    // No provenance member given: none written.
    expect(Object.keys(asObject(JSON.parse(serializeManifest(smallManifest()))))).toEqual([
      'schemaVersion',
      'tool',
      'createdAt',
      'plugin',
      'artifacts',
    ]);
  });

  it('sorts entries by kind index then key, the unkeyed first, and inputs by kind, shape and name', () => {
    const entries = asObjects(asObject(JSON.parse(serializeManifest(scrambledManifest()))).artifacts);
    // Kind order of FR-020; keys in code-unit order ('N1' < 'n2', 'S0' < 's1').
    expect(entries.map(idOf)).toEqual([
      'demo-file',
      'plugin-build',
      'validation-report',
      'execution-log:S0',
      'execution-log:s1',
      'voice-audio:N1',
      'voice-audio:n2',
      'narration-track',
    ]);
    const described = (id: string): string[] => {
      const found = entries.find((e) => idOf(e) === id);
      if (found === undefined) throw new Error(`no ${id}`);
      return asObjects(found.inputs).map((i) => {
        if (i.part !== undefined) return `part ${text(i, 'kind')} ${text(i, 'part')}`;
        if (i.set === true) return `set ${text(i, 'kind')}`;
        return `whole ${text(i, 'kind')}${i.key === undefined ? '' : ` ${text(i, 'key')}`}`;
      });
    };
    expect(described('narration-track')).toEqual([
      'part demo-file narration',
      'part demo-file timeline',
      'set execution-log',
      'set voice-audio',
    ]);
    expect(described('validation-report')).toEqual([
      'whole demo-file',
      'part demo-file titles',
      'whole plugin-metadata',
      'whole plugin-build',
      'whole voice-audio n1',
      'whole voice-audio n2',
    ]);
    expect(described('execution-log:s1')).toEqual([
      'part demo-file segment-replay:s1',
      'part plugin-metadata replay-map',
      'whole plugin-build',
    ]);
  });

  it('the replay-map part form reads back as parsed and validates (PD7)', async () => {
    const manifest = asObject(JSON.parse(serializeManifest(scrambledManifest())));
    expect(validateManifestShape(manifest)).toEqual([]);
    writeProjectJson(temp.path, manifest);
    const read = await readManifest(temp.path);
    expect(read).toStrictEqual(manifest);
    expect(serializeManifest(read)).toBe(serializeManifest(scrambledManifest()));
  });
});

// ---- writeManifestAtomic ----

interface RecordingOps {
  readonly fsOps: FsOps;
  readonly writes: string[];
  readonly renames: (readonly [string, string])[];
  readonly removes: string[];
}

/** An FsOps that records every call; `renameFault(n)` returns an error to reject the n-th rename with, or nothing. */
function recordingOps(
  renameFault: (call: number) => string | undefined = () => undefined,
  writeFault?: string,
): RecordingOps {
  const writes: string[] = [];
  const renames: (readonly [string, string])[] = [];
  const removes: string[] = [];
  const fault = (code: string): Error => Object.assign(new Error(`injected ${code} fault`), { code });
  const fsOps: FsOps = {
    writeFile: async (file, data) => {
      writes.push(file);
      await nodeFsOps.writeFile(file, data);
      if (writeFault !== undefined) throw fault(writeFault);
    },
    rename: (from, to) => {
      renames.push([from, to]);
      const code = renameFault(renames.length);
      return code === undefined ? nodeFsOps.rename(from, to) : Promise.reject(fault(code));
    },
    rm: (file) => {
      removes.push(file);
      return nodeFsOps.rm(file);
    },
  };
  return { fsOps, writes, renames, removes };
}

function smallManifest(): Manifest {
  return {
    schemaVersion: 1,
    tool: OLD_TOOL,
    createdAt: STAMP,
    plugin: { module: MODULE },
    artifacts: [entry('demo-file', undefined, 'demo.json', [])],
  };
}

describe('writeManifestAtomic', () => {
  const temp = useTempDir();

  it('stamps tool with the package version, keeps recordedBy, writes a temporary file and renames it', async () => {
    const version = packageVersion();
    expect(version).not.toBe(OLD_TOOL.version);
    const ops = recordingOps();

    const written = await writeManifestAtomic(temp.path, smallManifest(), ops.fsOps);

    expect(ops.writes).toHaveLength(1);
    const tmp = ops.writes[0] ?? '';
    expect(path.dirname(tmp)).toBe(temp.path);
    expect(path.basename(tmp)).toMatch(new RegExp(`^project\\.json\\.${String(process.pid)}\\.[0-9a-f]{8}\\.tmp$`));
    expect(ops.renames).toEqual([[tmp, path.join(temp.path, 'project.json')]]);
    expect(tmpFiles(temp.path)).toEqual([]);

    const onDisk = asObject(JSON.parse(fs.readFileSync(path.join(temp.path, 'project.json'), 'utf8')));
    expect(onDisk.tool).toEqual({ name: 'krate-demo', version });
    expect(asObjects(onDisk.artifacts)[0]?.recordedBy).toEqual({ name: 'krate-demo', version: '0.0.1' });
    expect(written.tool).toEqual({ name: 'krate-demo', version });
    expect(written.artifacts[0]?.recordedBy).toEqual(OLD_TOOL);
    // The manifest returned is the one on disk.
    expect(await readManifest(temp.path)).toStrictEqual(written);
  });

  it('a rename rejecting EIO is E_WRITE_FAILED, the old project.json intact, no temporary file', async () => {
    writeProjectJson(temp.path, 'old bytes\n');
    const ops = recordingOps(() => 'EIO');

    const error = await refusal(writeManifestAtomic(temp.path, smallManifest(), ops.fsOps), 'E_WRITE_FAILED');
    expect(error.message).toContain('EIO');
    expect(ops.renames).toHaveLength(1);
    expect(fs.readFileSync(path.join(temp.path, 'project.json'), 'utf8')).toBe('old bytes\n');
    expect(tmpFiles(temp.path)).toEqual([]);
  });

  it('EPERM once then success is written after 2 rename calls', async () => {
    writeProjectJson(temp.path, 'old bytes\n');
    const ops = recordingOps((call) => (call === 1 ? 'EPERM' : undefined));

    await writeManifestAtomic(temp.path, smallManifest(), ops.fsOps);
    expect(ops.renames).toHaveLength(2);
    expect(asObject(JSON.parse(fs.readFileSync(path.join(temp.path, 'project.json'), 'utf8'))).schemaVersion).toBe(1);
    expect(tmpFiles(temp.path)).toEqual([]);
  });

  it('a failing temporary-file write is E_WRITE_FAILED and leaves no temporary file', async () => {
    writeProjectJson(temp.path, 'old bytes\n');
    const ops = recordingOps(undefined, 'ENOSPC');

    const error = await refusal(writeManifestAtomic(temp.path, smallManifest(), ops.fsOps), 'E_WRITE_FAILED');
    expect(error.message).toContain('ENOSPC');
    expect(ops.renames).toHaveLength(0);
    expect(fs.readFileSync(path.join(temp.path, 'project.json'), 'utf8')).toBe('old bytes\n');
    expect(tmpFiles(temp.path)).toEqual([]);
  });
});
