// `krate-demo export-pack <projectDir> --out <parentDir>` (specs/krate-demo-phase8/tasks.md T040; plan sections 3.8,
// 3.9, PD8 and section 7.2 row `export-pack-cli.test.ts`; spec FR-001 to FR-003, FR-005, FR-006, FR-008, SC-001,
// SC-005, SC-009, SC-010, SC-013). Projects come from `buildFixtureProject` with the example snapshot whose `build` is
// the fixture's (plugin version 1.0.0), examples from a copy of the neutral tree with that `pluginVersion`, passed as
// `deps.examplesRoot`. Every command runs in process with an in-memory `io` whose `cwd` is the temp root. The size of
// catalog.json with and without its elements: specs/krate-demo-phase12/tasks.md T060, FR-033, FR-034.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import { nodePackFsOps } from '../../src/authoring/write-pack.ts';
import type { PackFsOps } from '../../src/authoring/write-pack.ts';
import { exportPackCommand } from '../../src/cli/export-pack.ts';
import type { ExportPackDeps } from '../../src/cli/export-pack.ts';
import { packageVersion } from '../../src/cli/help.ts';
import { runCli } from '../../src/cli/run.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import type { DemoType } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { AUTHORING_EXAMPLES_DIR, writeExampleTree } from '../helpers/authoring-fixtures.ts';
import { DEMO_FILES_DIR, exampleSnapshot } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { runtimeImportGraph, runtimeSpecifiers } from '../helpers/import-graph.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { typeDemo } from '../helpers/type-demos.ts';

// The test's own copy of the usage line (plan section 3.9; krate-demo-phase22 FR-030).
const USAGE = 'Usage: krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]';
/** The fixture build's plugin version (tests/helpers/fixture-project.ts `fixtureBuild`). */
const FIXTURE_VERSION = '1.0.0';
const PLUGIN_ID = 'example_synth';
const PACK_NAME = `${PLUGIN_ID}-authoring-pack`;
const NEUTRAL = path.join(AUTHORING_EXAMPLES_DIR, PLUGIN_ID);
const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));
const PROFUNDUM_SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');

const FIXTURE_SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json');
const NO_SCHEMA_LINE = 'the snapshot has no presentation schema: the pack lists no element and no presentation example';
/** The seven types that can have an example of their own (krate-demo-phase22 FR-008), written out by hand. */
const NEW_TYPES = ['product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase',
  'sound_design_tutorial', 'promotional_clip', 'feature_update'] as const;
const NO_TYPE_LINE = `no example for: ${NEW_TYPES.join(', ')}`;

const temp = useTempDir('krate-demo-p8-export-pack-');

const sha256 = (bytes: Uint8Array): string => createHash('sha256').update(bytes).digest('hex');
/** PD8's character count: code points of the UTF-8 decoding, a leading BOM kept and counted. */
const characters = (bytes: Uint8Array): number =>
  Array.from(new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes)).length;
const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);
const text = (doc: unknown): string => `${JSON.stringify(doc, null, 2)}\n`;

/** A neutral example parsed, with `pluginVersion` set (the fixture build's by default). */
function neutralDoc(name: string, pluginVersion = FIXTURE_VERSION): Record<string, unknown> {
  const doc = JSON.parse(fs.readFileSync(path.join(NEUTRAL, name), 'utf8')) as Record<string, unknown>;
  doc.pluginVersion = pluginVersion;
  return doc;
}

/** The fixture project of tasks.md T040: the example snapshot with the fixture's build and its version. */
function project(record: 'roots' | 'none' = 'roots'): Promise<FixtureProject> {
  return buildFixtureProject(temp.path, {
    record,
    snapshot: (s) => ({
      ...exampleSnapshot(),
      build: s.build,
      plugin: { ...exampleSnapshot().plugin, version: s.build.pluginVersion },
    }),
  });
}

/**
 * A fixture project on `base` whose plugin build (plugin-build.json and the snapshot's `build`) has `version`; the two
 * roots recorded. For a plugin version the fixture build does not have (1.0.0 has no older version with the same
 * first component, so plugin_version_differs needs another; the Profundum examples name 1.1.3.1).
 */
async function versionedProject(base: Snapshot, version: string): Promise<FixtureProject> {
  const fix = await buildFixtureProject(temp.path, {
    record: 'none',
    snapshot: (s) => ({ ...base, build: { ...s.build, pluginVersion: version }, plugin: { ...base.plugin, version } }),
  });
  fix.writeArtifact('plugin-build', undefined, text({ schemaVersion: 1, ...fix.snapshot().build }));
  await fix.record('plugin-build');
  await fix.record('plugin-metadata');
  return fix;
}

/** Writes the neutral tree to `<temp>/ex/example_synth` (writeExampleTree's options) and returns the examples root. */
function examples(options?: Parameters<typeof writeExampleTree>[1]): string {
  const root = path.join(temp.path, 'ex');
  writeExampleTree(root, { pluginVersion: FIXTURE_VERSION, ...options });
  return root;
}

interface Outcome {
  readonly code: ExitCode;
  readonly stdout: string;
  readonly stderr: string;
}

function memoryIo(env: NodeJS.ProcessEnv): { readonly io: CliIo; readonly outcome: () => Omit<Outcome, 'code'> } {
  let stdout = '';
  let stderr = '';
  const io: CliIo = {
    cwd: temp.path,
    env,
    stdout: (t) => {
      stdout += t;
    },
    stderr: (t) => {
      stderr += t;
    },
  };
  return { io, outcome: () => ({ stdout, stderr }) };
}

/** `export-pack project --out <out>` in process, both paths relative to the temp root (io.cwd). */
async function exportPackRun(
  fix: FixtureProject, deps: ExportPackDeps, args: readonly string[] = ['project', '--out', 'out'],
): Promise<Outcome> {
  const { io, outcome } = memoryIo(fix.env);
  const code = await exportPackCommand(args, io, deps);
  return { code, ...outcome() };
}

/** The pack's files on disk, ordinal by pack path, with their bytes. */
function packFiles(packDir: string): { readonly path: string; readonly bytes: Uint8Array }[] {
  return listTree(packDir)
    .filter((e) => e.kind === 'file')
    .map((e) => ({ path: e.path, bytes: new Uint8Array(fs.readFileSync(path.join(packDir, ...e.path.split('/')))) }))
    .sort((a, b) => ordinal(a.path, b.path));
}

/** FR-034's line, computed from the written catalog.json: its size, and that of the same catalog without `elements`. */
function catalogLine(bytes: Uint8Array): string {
  const doc = JSON.parse(new TextDecoder().decode(bytes)) as Record<string, unknown>;
  delete doc.elements;
  const without = new TextEncoder().encode(text(doc));
  return `catalog.json with elements bytes=${String(bytes.byteLength)} characters=${String(characters(bytes))}, ` +
    `without elements bytes=${String(without.byteLength)} characters=${String(characters(without))}`;
}

/** The `file <path> ...` line of stdout for `packPath`, parsed. */
function factsOf(stdout: string, packPath: string): { bytes: number; characters: number } {
  const line = stdout.split('\n').find((l) => l.startsWith(`file ${packPath} `));
  const m = line === undefined ? null : /bytes=(\d+) characters=(\d+) sha256=[0-9a-f]{64}$/.exec(line);
  if (m === null) throw new Error(`no file line for ${packPath} in:\n${stdout}`);
  return { bytes: Number(m[1]), characters: Number(m[2]) };
}

describe('SC-001 export-pack writes the pack (FR-001 to FR-003)', () => {
  it('SC-001 writes exactly the five parts and nothing else', async () => {
    const fix = await project();
    const examplesRoot = examples();
    const before = listTree(temp.path);

    const result = await exportPackRun(fix, { examplesRoot });
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);

    // Nothing before the command changed; the only new entries are `out` and the pack.
    const after = listTree(temp.path);
    const beforePaths = new Set(before.map((e) => e.path));
    expect(after.filter((e) => beforePaths.has(e.path))).toEqual(before);

    const packDir = path.join(temp.path, 'out', PACK_NAME);
    const expected = buildPack({
      snapshot: readSnapshot(fix.absPathOf('plugin-metadata')),
      snapshotSha256: sha256(fs.readFileSync(fix.absPathOf('plugin-metadata'))),
      pluginBuild: { pluginVersion: FIXTURE_VERSION, bundleSha256: fix.snapshot().build.bundleSha256 },
      krateDemoVersion: packageVersion(),
      examplesRoot,
    });
    const expectedPaths = ['out', `out/${PACK_NAME}`, `out/${PACK_NAME}/examples`,
      ...expected.map((f) => `out/${PACK_NAME}/${f.path}`)].sort(ordinal);
    expect(after.filter((e) => !beforePaths.has(e.path)).map((e) => e.path)).toEqual(expectedPaths);

    // The five parts: the two documents, the catalog, the schema and the examples directory.
    expect(fs.readdirSync(packDir).sort(ordinal)).toEqual(
      ['AUTHORING.md', 'FORMAT.md', 'catalog.json', 'demo-file.schema.json', 'examples'].sort(ordinal),
    );
    const written = packFiles(packDir);
    expect(written.map((f) => f.path)).toEqual(expected.map((f) => f.path));
    for (const [i, file] of written.entries()) {
      expect(sha256(file.bytes), file.path).toBe(sha256(expected[i]?.bytes ?? new Uint8Array()));
    }
  });

  it('SC-001 creates a missing --out directory', async () => {
    const fix = await project();
    const examplesRoot = examples();
    expect(fs.existsSync(path.join(temp.path, 'a'))).toBe(false);

    const result = await exportPackRun(fix, { examplesRoot }, ['project', '--out', 'a/b']);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(fs.readdirSync(path.join(temp.path, 'a', 'b'))).toEqual([PACK_NAME]);
    expect(fs.statSync(path.join(temp.path, 'a', 'b', PACK_NAME, 'catalog.json')).isFile()).toBe(true);
  });

  it('SC-001 runCli dispatches export-pack', async () => {
    // No deps through runCli: the examples come from authoring/examples/, so the project is on the Profundum snapshot
    // copy with the build version its examples name.
    const base = readSnapshot(PROFUNDUM_SNAPSHOT_FILE);
    const fix = await versionedProject(base, base.build.pluginVersion);
    const { io, outcome } = memoryIo(fix.env);

    const code = await runCli(['export-pack', 'project', '--out', 'out'], io);
    const { stdout, stderr } = outcome();
    expect(stderr).toBe('');
    expect(code).toBe(0);
    const packName = `${base.plugin.id}-authoring-pack`;
    expect(stdout.split('\n')[0]).toBe(`pack ${packName}`);
    expect(stdout.endsWith(`plugin ${base.plugin.id} ${base.build.pluginVersion}\n`)).toBe(true);
    expect(fs.statSync(path.join(temp.path, 'out', packName, 'catalog.json')).isFile()).toBe(true);
  });

  it('SC-001 a usage error through runCli exits 2 with the usage line', async () => {
    const fix = await project();
    const before = listTree(temp.path);
    const { io, outcome } = memoryIo(fix.env);

    const code = await runCli(['export-pack', 'project'], io);
    expect(code).toBe(2);
    expect(outcome()).toEqual({ stdout: '', stderr: `krate-demo export-pack: missing --out <parentDir>\n${USAGE}\n` });
    expect(listTree(temp.path)).toEqual(before);
  });
});

describe('SC-009 every refusal comes before any write (FR-002, FR-005)', () => {
  type Setup = (make: () => Promise<FixtureProject>) => Promise<{ readonly fix: FixtureProject; readonly args: readonly string[] }>;
  const defaultArgs = ['project', '--out', 'out'];

  const CASES: readonly (readonly [string, Setup, ExitCode, string])[] = [
    ['no plugin-metadata recorded', async () => {
      const fix = await project('none');
      await fix.record('plugin-build');
      return { fix, args: defaultArgs };
    }, 1, 'krate-demo export-pack: E_INPUT_NOT_RECORDED: plugin-metadata is not recorded'],
    ['no plugin-build recorded', async () => ({ fix: await project('none'), args: defaultArgs }), 1,
      'krate-demo export-pack: E_INPUT_NOT_RECORDED: plugin-build is not recorded'],
    ['a modified snapshot', async (make) => {
      const fix = await make();
      fs.appendFileSync(fix.absPathOf('plugin-metadata'), ' ');
      return { fix, args: defaultArgs };
    }, 1, 'krate-demo export-pack: E_INPUT_NOT_CURRENT: plugin-metadata is modified'],
    ['an existing pack', async (make) => {
      const fix = await make();
      fs.mkdirSync(path.join(temp.path, 'out', PACK_NAME), { recursive: true });
      return { fix, args: defaultArgs };
    }, 1, 'krate-demo export-pack: E_PACK_EXISTS: '],
    ['a missing --out', async (make) => ({ fix: await make(), args: ['project'] }), 2,
      `krate-demo export-pack: missing --out <parentDir>\n${USAGE}\n`],
    ['an extra positional argument', async (make) => ({ fix: await make(), args: ['project', 'extra', '--out', 'out'] }),
      2, `krate-demo export-pack: unexpected argument 'extra'\n${USAGE}\n`],
    ['an unknown option', async (make) => ({ fix: await make(), args: ['project', '--out', 'out', '--zip'] }), 2,
      `krate-demo export-pack: unknown option '--zip'\n${USAGE}\n`],
  ];

  it.each(CASES)('SC-009 %s exits %i and writes nothing', async (_label, setup, exit, stderr) => {
    const { fix, args } = await setup(() => project());
    // The examples are there, so a missing refusal would write a pack.
    const examplesRoot = examples();
    const before = listTree(temp.path);

    const result = await exportPackRun(fix, { examplesRoot }, args);
    expect(result.code).toBe(exit);
    expect(result.stdout).toBe('');
    if (exit === 2) expect(result.stderr).toBe(stderr);
    else expect(result.stderr.startsWith(stderr), result.stderr).toBe(true);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('SC-009 a snapshot changing between the two reads', async () => {
    const fix = await project();
    const examplesRoot = examples();
    const before = listTree(temp.path);
    let snapshotReads = 0;
    const readFile = (file: string): Uint8Array => {
      const bytes = new Uint8Array(fs.readFileSync(file));
      if (path.basename(file) !== 'plugin-metadata.json') return bytes;
      snapshotReads += 1;
      return snapshotReads === 2 ? Uint8Array.of(...bytes, 0x20) : bytes;
    };

    const result = await exportPackRun(fix, { examplesRoot, readFile });
    expect(snapshotReads).toBe(2);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(
      'krate-demo export-pack: E_INPUT_NOT_CURRENT: plugin-metadata changed while it was read; run krate-demo metadata first\n',
    );
    expect(listTree(temp.path)).toEqual(before);
  });

  it.each([
    ['the first staged write', 'writeFile', 1],
    ['a later staged write', 'writeFile', 3],
    ['the rename', 'rename', 1],
  ] as const)('SC-009 an injected write failure at %s leaves no staging and no pack', async (_label, op, at) => {
    const fix = await project();
    const examplesRoot = examples();
    const outDir = path.join(temp.path, 'out');
    const projectBefore = listTree(fix.dir);
    const calls = { writeFile: 0, rename: 0 };
    const injected = (): Error => Object.assign(new Error('injected failure'), { code: 'EIO' });
    const fsOps: PackFsOps = {
      ...nodePackFsOps,
      writeFile: async (file, data) => {
        calls.writeFile += 1;
        if (op === 'writeFile' && calls.writeFile === at) throw injected();
        await nodePackFsOps.writeFile(file, data);
      },
      rename: async (from, to) => {
        calls.rename += 1;
        if (op === 'rename' && calls.rename === at) throw injected();
        await nodePackFsOps.rename(from, to);
      },
    };

    const result = await exportPackRun(fix, { examplesRoot, fsOps });
    expect(calls[op]).toBe(at);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo export-pack: E_WRITE_FAILED: .*injected failure\n$/);
    // The out directory was created (FR-003); it holds no staging directory and no pack.
    expect(listTree(outDir)).toEqual([]);
    expect(listTree(fix.dir)).toEqual(projectBefore);
  });
});

describe('SC-010 and PD8 what export-pack prints (FR-006)', () => {
  it('SC-010 one line per file with bytes, characters and sha256 equal to a recomputation, the totals, the line snapshot sha256=<the snapshot file\'s SHA-256> and the line plugin <snapshot.plugin.id> <snapshot.plugin.version>', async () => {
    const fix = await project();
    const result = await exportPackRun(fix, { examplesRoot: examples() });
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);

    const files = packFiles(path.join(temp.path, 'out', PACK_NAME));
    const snapshot = fix.snapshot();
    const snapshotLine = `snapshot sha256=${sha256(fs.readFileSync(fix.absPathOf('plugin-metadata')))}`;
    const pluginLine = `plugin ${snapshot.plugin.id} ${snapshot.plugin.version}`;
    const totalBytes = files.reduce((n, f) => n + f.bytes.byteLength, 0);
    const totalCharacters = files.reduce((n, f) => n + characters(f.bytes), 0);
    const catalogBytes = files.find((f) => f.path === 'catalog.json')?.bytes ?? new Uint8Array();
    const expected = [
      `pack ${PACK_NAME}`,
      ...files.map((f) => `file ${f.path} bytes=${String(f.bytes.byteLength)} characters=${String(characters(f.bytes))} sha256=${sha256(f.bytes)}`),
      `total files=${String(files.length)} bytes=${String(totalBytes)} characters=${String(totalCharacters)}`,
      catalogLine(catalogBytes),
      NO_SCHEMA_LINE,
      NO_TYPE_LINE,
      snapshotLine,
      pluginLine,
    ];
    expect(result.stdout).toBe(`${expected.join('\n')}\n`);

    // The last two lines, exactly and in this order.
    const lines = result.stdout.split('\n');
    expect(lines.slice(-3)).toEqual([snapshotLine, `plugin ${PLUGIN_ID} ${FIXTURE_VERSION}`, '']);
    // No absolute path.
    expect(result.stdout).not.toContain(temp.path);
    expect(result.stdout).not.toMatch(/(?<![A-Za-z0-9])[A-Za-z]:[\\/]/);
  });

  it('krate-demo-phase12 FR-034 with a presentation schema it prints how much of catalog.json the elements are', async () => {
    // The fixture plugin has no preset; its examples load `preset.init`.
    const committed = readSnapshot(FIXTURE_SNAPSHOT_FILE);
    const fix = await versionedProject({
      ...committed,
      authoring: { ...committed.authoring, presets: [{ id: 'preset.init', name: 'Init', category: 'Basic' }] },
      adapter: {
        ...committed.adapter,
        presets: [{ presetId: 'preset.init', path: 'C:/presets/Init.vstpreset', sha256: 'cd'.repeat(32) }],
      },
    }, committed.build.pluginVersion);

    const result = await exportPackRun(fix, { examplesRoot: AUTHORING_EXAMPLES_DIR });
    expect([result.code, result.stderr]).toEqual([0, '']);
    const catalogBytes = new Uint8Array(
      fs.readFileSync(path.join(temp.path, 'out', 'fixture-authoring-pack', 'catalog.json')));
    const lines = result.stdout.split('\n');
    expect(lines.filter((l) => l.startsWith('catalog.json '))).toEqual([catalogLine(catalogBytes)]);
    expect(lines).not.toContain(NO_SCHEMA_LINE);
    // The 8 elements are a real part of the first size.
    const [withElements, without] = [...catalogLine(catalogBytes).matchAll(/bytes=(\d+)/g)].map((m) => Number(m[1]));
    expect((withElements ?? 0) - (without ?? 0)).toBeGreaterThan(1000);
  });

  it('PD8 a leading BOM is counted', async () => {
    const fix = await project();
    const name = 'action-wait.json';
    const plain = new TextEncoder().encode(text(neutralDoc(name)));
    const withBom = Uint8Array.of(0xef, 0xbb, 0xbf, ...plain);
    // Still 0 / 0 / 0: the validator's decoder consumes the BOM.
    const context = {
      snapshot: fix.snapshot(),
      snapshotSha256: sha256(fs.readFileSync(fix.absPathOf('plugin-metadata'))),
      pluginBuild: { pluginVersion: FIXTURE_VERSION, bundleSha256: fix.snapshot().build.bundleSha256 },
      runConfiguration: DEFAULT_RUN_CONFIGURATION,
    };
    const report = validateDemo(withBom, context).report;
    expect([report.findings.length, report.omittedFindings, report.reviewItems.length]).toEqual([0, 0, 0]);

    const plainRoot = path.join(temp.path, 'ex-plain');
    const bomRoot = path.join(temp.path, 'ex-bom');
    writeExampleTree(plainRoot, { pluginVersion: FIXTURE_VERSION, add: { [name]: plain } });
    writeExampleTree(bomRoot, { pluginVersion: FIXTURE_VERSION, add: { [name]: withBom } });

    const first = await exportPackRun(fix, { examplesRoot: plainRoot }, ['project', '--out', 'out-plain']);
    const second = await exportPackRun(fix, { examplesRoot: bomRoot }, ['project', '--out', 'out-bom']);
    expect([first.code, first.stderr, second.code, second.stderr]).toEqual([0, '', 0, '']);

    const a = factsOf(first.stdout, `examples/${name}`);
    const b = factsOf(second.stdout, `examples/${name}`);
    expect(b.bytes).toBe(a.bytes + 3);
    expect(b.characters).toBe(a.characters + 1);
    // Copied as it is.
    const copied = fs.readFileSync(path.join(temp.path, 'out-bom', PACK_NAME, 'examples', name));
    expect(sha256(copied)).toBe(sha256(withBom));
  });
});

describe('SC-005 the examples refuse the pack (FR-030 to FR-032)', () => {
  /** The walkthrough's `filter` segment alone at 0 ms with its narration, a target near its run: valid, one segment. */
  function oneSegmentWalkthrough(): string {
    const doc = neutralDoc('walkthrough.json');
    const segments = doc.segments as Record<string, unknown>[];
    const narration = doc.narration as Record<string, unknown>[];
    doc.segments = [{ ...segments.find((s) => s.id === 'filter'), startTimeMs: 0 }];
    doc.narration = [narration.find((n) => n.id === 'filter_voice')];
    doc.targetDurationMs = 7000;
    return text(doc);
  }
  const withNeedsReview = (): string => {
    const doc = neutralDoc('action-wait.json');
    const narration = doc.narration as Record<string, unknown>[];
    narration[0] = { ...narration[0], needsReview: { reason: 'Check the sentence against the manual.' } };
    return text(doc);
  };
  const wait = (): string => text(neutralDoc('action-wait.json'));

  /** [label, build version, code, the file the message names, the examples root writer]. */
  const CASES: readonly (readonly [string, string, string, string, () => string])[] = [
    ['a planted invalid example', FIXTURE_VERSION, 'E_EXAMPLE_INVALID', 'action-wait.json',
      () => examples({ add: { 'action-wait.json': text({ ...neutralDoc('action-wait.json'), pluginId: 'other_plugin' }) } })],
    // 1.0.0 has no older version with the same first component, so this case's build is 1.2.0.0 and the file 1.1.0.0.
    ['an example whose only finding is the warning plugin_version_differs', '1.2.0.0', 'E_EXAMPLE_INVALID', 'action-wait.json',
      () => examples({ pluginVersion: '1.2.0.0', add: { 'action-wait.json': text(neutralDoc('action-wait.json', '1.1.0.0')) } })],
    ['an example whose only problem is a needs_review review item', FIXTURE_VERSION, 'E_EXAMPLE_INVALID', 'action-wait.json',
      () => examples({ add: { 'action-wait.json': withNeedsReview() } })],
    ['action-load_preset.json removed', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE', 'action-load_preset.json',
      () => examples({ omit: ['action-load_preset.json'] })],
    ['action-select_page.json added', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE', 'action-select_page.json',
      () => examples({ add: { 'action-select_page.json': wait() } })],
    ['action-foo.json added', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE', 'action-foo.json',
      () => examples({ add: { 'action-foo.json': wait() } })],
    // Every valid file holds a `wait` (a segment lasts the sum of its waits, and 0 ms is out of limits), so a file named
    // for a kind holding none of it is planted on load_preset (the precedent of authoring-examples.test.ts stage 3).
    ['action-load_preset.json holding no load_preset (the bytes of action-set_parameter.json)', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE',
      'action-load_preset.json',
      () => examples({ add: { 'action-load_preset.json': text(neutralDoc('action-set_parameter.json')) } })],
    ['no walkthrough*.json', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE', 'walkthrough', () => examples({ omit: ['walkthrough.json'] })],
    ['a one-segment walkthrough that meets the 0 / 0 / 0 bar', FIXTURE_VERSION, 'E_EXAMPLE_COVERAGE', 'walkthrough.json',
      () => examples({ add: { 'walkthrough.json': oneSegmentWalkthrough() } })],
    ['an empty directory', FIXTURE_VERSION, 'E_NO_EXAMPLES', PLUGIN_ID, () => {
      const root = path.join(temp.path, 'ex');
      fs.mkdirSync(path.join(root, PLUGIN_ID), { recursive: true });
      return root;
    }],
    ['a missing directory', FIXTURE_VERSION, 'E_NO_EXAMPLES', PLUGIN_ID, () => {
      const root = path.join(temp.path, 'ex');
      fs.mkdirSync(root);
      return root;
    }],
  ];

  it.each(CASES)('SC-005 %s (build %s) is %s naming %s, and no pack directory', async (_label, version, code, file, writeExamples) => {
    const fix = version === FIXTURE_VERSION ? await project() : await versionedProject(exampleSnapshot(), version);
    const examplesRoot = writeExamples();
    const before = listTree(temp.path);

    const result = await exportPackRun(fix, { examplesRoot });
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith(`krate-demo export-pack: ${code}: `), result.stderr).toBe(true);
    expect(result.stderr).toContain(file);
    expect(fs.existsSync(path.join(temp.path, 'out', PACK_NAME))).toBe(false);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('the one-segment walkthrough meets the 0 / 0 / 0 bar, so only coverage refuses it', async () => {
    const fix = await project();
    const context = {
      snapshot: fix.snapshot(),
      snapshotSha256: sha256(fs.readFileSync(fix.absPathOf('plugin-metadata'))),
      pluginBuild: { pluginVersion: FIXTURE_VERSION, bundleSha256: fix.snapshot().build.bundleSha256 },
      runConfiguration: DEFAULT_RUN_CONFIGURATION,
    };
    const report = validateDemo(new TextEncoder().encode(oneSegmentWalkthrough()), context).report;
    expect([report.findings.length, report.omittedFindings, report.reviewItems.length]).toEqual([0, 0, 0]);
  });
});

describe('krate-demo-phase22 SC-005 the types without an example (FR-008)', () => {
  /** A valid example of each of `types`, with the fixture build's version. */
  const typeExamples = (types: readonly DemoType[]): Record<string, string> => Object.fromEntries(types.map((type) =>
    [`type-${type}.json`, text({ ...typeDemo(type, 20_000, 'used'), pluginVersion: FIXTURE_VERSION })]));
  const typeLines = (stdout: string): string[] => stdout.split('\n').filter((line) => line.startsWith('no example for'));

  it('a plugin without type examples gets its pack and exactly one line with the seven types', async () => {
    const result = await exportPackRun(await project(), { examplesRoot: examples() });
    expect([result.code, result.stderr]).toEqual([0, '']);
    expect(fs.existsSync(path.join(temp.path, 'out', PACK_NAME, 'catalog.json'))).toBe(true);
    expect(typeLines(result.stdout)).toEqual([NO_TYPE_LINE]);
  });

  it('the line names only the types that the pack has no example for', async () => {
    const add = typeExamples(['preset_showcase', 'feature_deep_dive']);
    const result = await exportPackRun(await project(), { examplesRoot: examples({ add }) });
    expect([result.code, result.stderr]).toEqual([0, '']);
    expect(typeLines(result.stdout)).toEqual([
      'no example for: product_overview, full_feature_walkthrough, sound_design_tutorial, promotional_clip, feature_update',
    ]);
  });

  it('an example that the plugin cannot have is not in the pack, so its type is in the line', async () => {
    const [file = ''] = Object.values(typeExamples(['product_overview']));
    const doc = JSON.parse(file) as { segments: Record<string, unknown>[] };
    doc.segments = doc.segments.map((segment) => ({ ...segment, entry: { pageId: 'page.filter' } }));
    const add = { ...typeExamples(NEW_TYPES), 'type-product_overview.json': text(doc) };
    const result = await exportPackRun(await project(), { examplesRoot: examples({ add }) });
    expect([result.code, result.stderr]).toEqual([0, '']);
    expect(result.stdout).not.toContain('type-product_overview.json');
    expect(typeLines(result.stdout)).toEqual(['no example for: product_overview']);
  });

  it('with all seven there is no line', async () => {
    const result = await exportPackRun(await project(), { examplesRoot: examples({ add: typeExamples(NEW_TYPES) }) });
    expect([result.code, result.stderr]).toEqual([0, '']);
    for (const type of NEW_TYPES) expect(result.stdout).toContain(`file examples/type-${type}.json `);
    expect(typeLines(result.stdout)).toEqual([]);
  });
});

describe('SC-013 export-pack reaches no host module', () => {
  it('SC-013 the runtime import graph of src/cli/export-pack.ts reaches no host launcher, client or adapter and no child_process specifier', () => {
    const graph = runtimeImportGraph('src/cli/export-pack.ts');
    // Non-vacuity: the graph follows the command into the exporter, the inputs, the validator and the project manager.
    for (const reached of [
      'src/authoring/export.ts',
      'src/authoring/build-pack.ts',
      'src/authoring/write-pack.ts',
      'src/cli/validation-inputs.ts',
      'src/validator/gate.ts',
      'src/project/project-manager.ts',
    ]) {
      expect(graph.has(reached), reached).toBe(true);
    }
    for (const forbidden of [
      'src/host/launcher.ts',
      'src/host/client.ts',
      'src/host/adapter.ts',
      'src/host/index.ts',
      'src/metadata/index.ts',
      'src/cli/run.ts',
    ]) {
      expect(graph.has(forbidden), forbidden).toBe(false);
    }
    for (const module of graph) {
      const specifiers = runtimeSpecifiers(fs.readFileSync(path.join(PACKAGE_DIR, module), 'utf8'));
      for (const specifier of specifiers) {
        expect(['child_process', 'node:child_process'], `${module} imports ${specifier}`).not.toContain(specifier);
      }
    }
  });
});
