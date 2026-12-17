// SC-007 and SC-008: `krate-demo status` refuses a manifest it cannot read and writes nothing
// (specs/krate-demo-phase4/spec.md SC-007, SC-008, FR-022, FR-027, FR-033, FR-040, FR-051, FR-052, FR-102; plan
// section 3.2.5 `readManifest`, section 3.8, section 7 rows SC-007 and SC-008; tasks.md T017).
// EXPECTED-RED until T023: `statusCommand` is a placeholder that throws `not implemented yet (T023 ...)`, which runCli
// reports as a defect without the `krate-demo status: ` prefix; the semantic cases first call `validateManifestShape`
// (T020's placeholder until Group 4), and the SC-008 fixture cannot be created before T023.
// Every manifest below is written by hand in this file; the refusal wording is plan section 3.2.5's.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { validateManifestShape } from '../../src/project/schema.ts';
import { withEnv } from '../helpers/cli.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

interface CliRun {
  readonly code: number;
  readonly stdout: string;
  readonly stderr: string;
}

/** `krate-demo status <dir>` in process, cwd the temp root. */
async function status(dir: string, cwd: string, env: NodeJS.ProcessEnv): Promise<CliRun> {
  const out: string[] = [];
  const err: string[] = [];
  const code = await runCli(['status', dir], {
    cwd,
    env,
    stdout: (text) => out.push(text),
    stderr: (text) => err.push(text),
  });
  return { code, stdout: out.join(''), stderr: err.join('') };
}

const TOOL = { name: 'krate-demo', version: '0.1.0' } as const;
const RECORDED_AT = '2026-12-17T00:00:00.000Z';

/** A manifest the schema accepts: version 1, no artifacts, no provenance (FR-021). */
function baseManifest(module: string): Record<string, unknown> {
  return { schemaVersion: 1, tool: TOOL, createdAt: RECORDED_AT, plugin: { module }, artifacts: [] };
}

/** A `screen-recording` entry the schema accepts (a replay kind: it carries `gatedBy`, FR-037). */
function screenRecording(key: string, at: string): Record<string, unknown> {
  return {
    kind: 'screen-recording',
    key,
    path: at,
    sha256: '6'.repeat(64),
    bytes: 1,
    recordedAt: RECORDED_AT,
    recordedBy: TOOL,
    formatVersion: null,
    inputs: [],
    gatedBy: '4'.repeat(64),
  };
}

/** Canonical JSON of a flat object of strings, written here (keys sorted by code unit, no whitespace; FR-036). */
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

function membersObject(count: number): Record<string, number> {
  return Object.fromEntries(Array.from({ length: count }, (_, i) => [`m${String(i)}`, i]));
}

const S1_PATH = 'media/segments/s1/screen-recording.mkv';

/** Each manifest passes the schema; the semantic check the schema cannot state refuses it (plan section 3.2.5). */
const SEMANTIC_CASES: readonly (readonly [string, (module: string) => Record<string, unknown>, string])[] = [
  [
    'two screen-recording:s1 entries',
    (module) => ({ ...baseManifest(module), artifacts: [screenRecording('s1', S1_PATH), screenRecording('s1', S1_PATH)] }),
    'duplicate entry',
  ],
  [
    'screen-recording:S1 beside screen-recording:s1',
    (module) => ({
      ...baseManifest(module),
      artifacts: [screenRecording('s1', S1_PATH), screenRecording('S1', 'media/segments/S1/screen-recording.mkv')],
    }),
    'keys differ only in case',
  ],
  [
    'screen-recording:s1 at media/x.mkv',
    (module) => ({ ...baseManifest(module), artifacts: [screenRecording('s1', 'media/x.mkv')] }),
    `path media/x.mkv, expected ${S1_PATH}`,
  ],
  [
    'a provenance of depth 5',
    // The provenance object is depth 1; a, b, c and d each add one level: the object under d is depth 5.
    (module) => ({ ...baseManifest(module), provenance: { a: { b: { c: { d: { e: 1 } } } } } }),
    'provenance depth bound',
  ],
  [
    'a provenance with 33 members one level down',
    // One member at the top, so the schema's maxProperties 32 accepts it.
    (module) => ({ ...baseManifest(module), provenance: { inner: membersObject(33) } }),
    'provenance members bound',
  ],
  [
    'a provenance of 16385 canonical bytes',
    (module) => ({ ...baseManifest(module), provenance: provenanceOfSize(16385) }),
    'provenance size bound',
  ],
];

describe('SC-007 version check', () => {
  const tmp = useTempDir();

  /** A project directory holding the given `project.json` text (or none), and the stubbed environment. */
  const project = (
    text: string | undefined,
  ): { readonly dir: string; readonly env: NodeJS.ProcessEnv; readonly module: string } => {
    const env = withEnv(process.env, stubVst3Roots(tmp.path).overrides);
    const module = path.join(tmp.path, 'bundles', 'A.vst3');
    fs.mkdirSync(module, { recursive: true });
    const dir = path.join(tmp.path, 'project');
    fs.mkdirSync(dir);
    if (text !== undefined) fs.writeFileSync(path.join(dir, 'project.json'), text);
    return { dir, env, module };
  };

  /** Exit 1 through the ProjectError path, nothing printed to stdout, the project listing unchanged. */
  const refused = async (dir: string, env: NodeJS.ProcessEnv): Promise<string> => {
    const before = listTree(dir);
    const result = await status(dir, tmp.path, env);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith('krate-demo status: '), result.stderr).toBe(true);
    expect(listTree(dir)).toEqual(before);
    return result.stderr;
  };

  it('refuses schemaVersion 2, naming 2, 1 and newer', async () => {
    const module = path.join(tmp.path, 'bundles', 'A.vst3');
    const { dir, env } = project(`${JSON.stringify({ ...baseManifest(module), schemaVersion: 2 }, null, 2)}\n`);
    const stderr = await refused(dir, env);
    expect(stderr).toContain('project.json');
    expect(stderr).toContain('found 2, this build reads 1');
    expect(stderr).toContain('newer');
  });

  it('refuses a project.json that is not JSON, naming project.json', async () => {
    const { dir, env } = project('{ "schemaVersion": 1, ');
    expect(await refused(dir, env)).toContain('project.json');
  });

  it('refuses a project.json with an unknown member, naming project.json', async () => {
    const module = path.join(tmp.path, 'bundles', 'A.vst3');
    const { dir, env } = project(`${JSON.stringify({ ...baseManifest(module), extra: true }, null, 2)}\n`);
    expect(await refused(dir, env)).toContain('project.json');
  });

  it('refuses a project with no project.json', async () => {
    const { dir, env } = project(undefined);
    await refused(dir, env);
    expect(fs.existsSync(path.join(dir, 'project.json'))).toBe(false);
  });

  it.each(SEMANTIC_CASES)(
    'refuses a manifest the schema accepts but the semantic checks do not: %s',
    async (_name, build, rule) => {
      const module = path.join(tmp.path, 'bundles', 'A.vst3');
      const manifest = build(module);
      // The schema accepts it, so the refusal below proves the semantic check, not the schema.
      expect(validateManifestShape(manifest)).toEqual([]);
      const { dir, env } = project(`${JSON.stringify(manifest, null, 2)}\n`);
      const stderr = await refused(dir, env);
      expect(stderr).toContain('project.json');
      expect(stderr).toContain(rule);
    },
  );
});

describe('SC-008 status writes nothing', () => {
  const tmp = useTempDir();

  it('a project with modified and stale entries lists the same before and after status', async () => {
    const f = await buildFixtureProject(tmp.path);
    // voice/n1.wav changed: voice-audio:n1 modified; narration-track, subtitles, assembly-config, final-video stale.
    f.writeArtifact('voice-audio', 'n1', 'voice-audio n1, new take\n');
    const before = listTree(f.dir);
    const result = await status(f.dir, f.root, f.env);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    // Not vacuous: the project really has a modified entry and several stale ones.
    const lines = result.stdout.split('\n');
    expect(lines).toContain('modified voice-audio:n1 voice/n1.wav');
    expect(lines.filter((line) => line.startsWith('stale ')).length).toBeGreaterThanOrEqual(2);
    // Path, size, mtime and SHA-256 of every entry: equal (FR-051).
    expect(listTree(f.dir)).toEqual(before);
  });
});
