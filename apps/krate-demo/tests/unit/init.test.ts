// SC-001: `krate-demo init` (specs/krate-demo-phase4/spec.md SC-001, FR-013 to FR-016, FR-021; plan section 3.2.7
// `createProject`, section 3.8 `init`, section 7 row SC-001; tasks.md T017). EXPECTED-RED until T023: `initCommand` is a
// placeholder that throws `not implemented yet (T023 ...)`, which runCli reports as a defect (exit 1, no
// `krate-demo init: ` prefix), so every case below fails now.
// Every case runs the command in process through runCli with the system VST3 roots pointed at temp stubs (FR-093).
// The expected layout is this file's own copy of FR-014's list, never computed by the code under test.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { validateManifestShape } from '../../src/project/schema.ts';
import { withEnv } from '../helpers/cli.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

/** FR-014's eight layout directories, copied by hand. */
const LAYOUT_DIRS: readonly string[] = [
  'metadata',
  'validation',
  'execution',
  'execution/segments',
  'media',
  'media/segments',
  'voice',
  'render',
];

/** The listing `init` must leave: the eight directories and `project.json`, nothing else (path order). */
const EXPECTED_LISTING: readonly (readonly [string, 'dir' | 'file'])[] = [
  ...LAYOUT_DIRS.map((dir): readonly [string, 'dir'] => [dir, 'dir']),
  ['project.json', 'file'] as const,
].sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0));

interface CliRun {
  readonly code: number;
  readonly stdout: string;
  readonly stderr: string;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

describe('SC-001 init', () => {
  const tmp = useTempDir();

  /** A stub bundle directory `X.vst3` and the environment with the stubbed system VST3 roots. */
  const setup = (): { readonly stub: string; readonly env: NodeJS.ProcessEnv } => {
    const env = withEnv(process.env, stubVst3Roots(tmp.path).overrides);
    const stub = path.join(tmp.path, 'X.vst3');
    fs.mkdirSync(stub);
    return { stub, env };
  };

  const run = async (args: readonly string[], env: NodeJS.ProcessEnv): Promise<CliRun> => {
    const out: string[] = [];
    const err: string[] = [];
    const code = await runCli(args, {
      cwd: tmp.path,
      env,
      stdout: (text) => out.push(text),
      stderr: (text) => err.push(text),
    });
    return { code, stdout: out.join(''), stderr: err.join('') };
  };

  const layoutOf = (dir: string): (readonly [string, string])[] =>
    listTree(dir).map((entry): readonly [string, string] => [entry.path, entry.kind]);

  /** The manifest `init` wrote: passes the schema, version 1, no artifacts, the stub's absolute path. */
  const expectEmptyManifest = (dir: string, stub: string): void => {
    const manifest: unknown = JSON.parse(fs.readFileSync(path.join(dir, 'project.json'), 'utf8'));
    expect(validateManifestShape(manifest)).toEqual([]);
    expect(isRecord(manifest)).toBe(true);
    if (!isRecord(manifest)) return;
    expect(manifest.schemaVersion).toBe(1);
    expect(manifest.artifacts).toEqual([]);
    expect(isRecord(manifest.plugin) ? manifest.plugin.module : undefined).toBe(path.win32.resolve(stub));
  };

  it('writes the eight layout directories and an empty manifest', async () => {
    const { stub, env } = setup();
    const dir = path.join(tmp.path, 'p');
    const result = await run(['init', dir, '--module', stub], env);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(result.stdout).toBe(`initialised ${dir} for ${stub}\n`);
    expect(layoutOf(dir)).toEqual(EXPECTED_LISTING);
    // Nothing is written beside the project either (no stray temporary file in its parent).
    expect(fs.readdirSync(tmp.path).sort()).toEqual(['X.vst3', 'p', 'vst3-stubs']);
    expectEmptyManifest(dir, stub);
  });

  it('a second init refuses and keeps project.json', async () => {
    const { stub, env } = setup();
    const dir = path.join(tmp.path, 'p');
    const first = await run(['init', dir, '--module', stub], env);
    expect(first.stderr).toBe('');
    expect(first.code).toBe(0);
    const bytes = fs.readFileSync(path.join(dir, 'project.json'));
    const listing = listTree(dir);

    const second = await run(['init', dir, '--module', stub], env);
    expect(second.code).toBe(1);
    expect(second.stdout).toBe('');
    expect(second.stderr.startsWith('krate-demo init: '), second.stderr).toBe(true);
    expect(fs.readFileSync(path.join(dir, 'project.json'))).toEqual(bytes);
    expect(listTree(dir)).toEqual(listing);
  });

  it('creates a projectDir that does not exist yet', async () => {
    const { stub, env } = setup();
    const dir = path.join(tmp.path, 'a', 'b');
    expect(fs.existsSync(path.join(tmp.path, 'a'))).toBe(false);
    const result = await run(['init', dir, '--module', stub], env);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(layoutOf(dir)).toEqual(EXPECTED_LISTING);
    expectEmptyManifest(dir, stub);
  });

  it('refuses a projectDir that is a regular file', async () => {
    const { stub, env } = setup();
    const file = path.join(tmp.path, 'f');
    const bytes = Buffer.from('not a project directory\n', 'utf8');
    fs.writeFileSync(file, bytes);
    const before = listTree(tmp.path);

    const result = await run(['init', file, '--module', stub], env);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith('krate-demo init: '), result.stderr).toBe(true);
    // FR-015: the message names the reason (E_PROJECT_NOT_DIR: the path exists and is not a directory).
    expect(result.stderr).toMatch(/E_PROJECT_NOT_DIR|not a directory/);
    expect(fs.readFileSync(file)).toEqual(bytes);
    expect(listTree(tmp.path)).toEqual(before);
  });
});
