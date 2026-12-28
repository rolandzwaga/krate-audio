// `export-pack --changes-from <old snapshot>` (specs/krate-demo-phase22/tasks.md T052; plan sections 3.6, 3.11 and 4.3,
// PD12; spec FR-030 to FR-032, SC-016): the pack's changes.json holds the change list that `catalog-diff` prints and no
// path, a refused old snapshot stops the command before it writes anything, and the three shared documents are the same
// bytes for every plugin.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import { changeReportBytes } from '../../src/authoring/change-report.ts';
import type { ChangeReport } from '../../src/authoring/change-report.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { catalogDiffCommand } from '../../src/cli/catalog-diff.ts';
import { exportPackCommand } from '../../src/cli/export-pack.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { diffSnapshots, formatChanges } from '../../src/metadata/diff.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { examplePackInput, writeExampleTree } from '../helpers/authoring-fixtures.ts';
import { DEMO_FILES_DIR, exampleSnapshot } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** The fixture build's plugin version (tests/helpers/fixture-project.ts `fixtureBuild`). */
const NEW_VERSION = '1.0.0';
const OLD_VERSION = '0.9.0';
const PACK_NAME = 'example_synth-authoring-pack';
const OLD_FILE = 'old/plugin-metadata.json';

const temp = useTempDir('krate-demo-p22-changes-');

const text = (value: unknown): string => `${JSON.stringify(value, null, 2)}\n`;
const bytesOf = (value: string): Uint8Array => new TextEncoder().encode(value);

/** The project of the new version: the example snapshot with the fixture's build. */
function project(): Promise<FixtureProject> {
  return buildFixtureProject(temp.path, {
    record: 'roots',
    snapshot: (s) => ({
      ...exampleSnapshot(),
      build: s.build,
      plugin: { ...exampleSnapshot().plugin, version: s.build.pluginVersion },
    }),
  });
}

/**
 * The version before `next`: another version and bundle, no `filter.resonance`, the value "Saw" of `osc.wave` named
 * "Ramp", and another page name. No default differs, so `catalog-diff` prints the change list and no note.
 */
function oldSnapshot(next: Snapshot): Snapshot {
  const { authoring, adapter } = next;
  return {
    ...next,
    plugin: { ...next.plugin, version: OLD_VERSION },
    build: { ...next.build, pluginVersion: OLD_VERSION, bundleSha256: 'ab'.repeat(32) },
    authoring: {
      ...authoring,
      parameters: authoring.parameters.filter((p) => p.id !== 'filter.resonance').map((p) => p.values === undefined ? p : {
        ...p, values: p.values.map((v) => (p.id === 'osc.wave' && v.name === 'Saw' ? { ...v, name: 'Ramp' } : v)),
      }),
      pages: authoring.pages.map((page) => (page.id === 'page.main' ? { ...page, name: 'Front' } : page)),
    },
    adapter: { ...adapter, parameters: adapter.parameters.filter((p) => p.semanticId !== 'filter.resonance') },
  };
}

function writeOld(content: string): void {
  const file = path.join(temp.path, OLD_FILE);
  fs.mkdirSync(path.dirname(file));
  fs.writeFileSync(file, content);
}

interface Outcome { readonly code: ExitCode; readonly stdout: string; readonly stderr: string }

async function runWith(env: NodeJS.ProcessEnv, command: (io: CliIo) => Promise<ExitCode>): Promise<Outcome> {
  let stdout = '';
  let stderr = '';
  const code = await command({
    cwd: temp.path,
    env,
    stdout: (t) => { stdout += t; },
    stderr: (t) => { stderr += t; },
  });
  return { code, stdout, stderr };
}

function exportPackRun(fix: FixtureProject, ...options: readonly string[]): Promise<Outcome> {
  const examplesRoot = path.join(temp.path, 'ex');
  writeExampleTree(examplesRoot, { pluginVersion: NEW_VERSION });
  return runWith(fix.env, (io) => exportPackCommand(['project', '--out', 'out', ...options], io, { examplesRoot }));
}

const packFile = (name: string): string => path.join(temp.path, 'out', PACK_NAME, name);

/** The contract's own check, beside the exporter's. */
function schemaErrors(value: unknown): unknown {
  const schema = (file: string): AnySchemaObject => JSON.parse(
    fs.readFileSync(fileURLToPath(new URL(`../../contracts/${file}`, import.meta.url)), 'utf8')) as AnySchemaObject;
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  ajv.addSchema(schema('presentation/common.schema.json'));
  const validate = ajv.compile(schema('catalog/change-report.schema.json'));
  return validate(value) ? [] : validate.errors;
}

describe('SC-016 a pack with changes', () => {
  it('has changes.json after catalog.json, with the lines of the change list, both versions and both hashes', async () => {
    const fix = await project();
    const next = fix.snapshot();
    const old = oldSnapshot(next);
    writeOld(text(old));

    const result = await exportPackRun(fix, '--changes-from', OLD_FILE);
    expect([result.code, result.stderr]).toEqual([0, '']);
    const files = result.stdout.split('\n').flatMap((line) => /^file (\S+) /.exec(line)?.[1] ?? []);
    expect(files.slice(0, 5)).toEqual(['AUTHORING.md', 'FORMAT.md', 'catalog.json', 'changes.json', 'demo-file.schema.json']);

    const report = JSON.parse(fs.readFileSync(packFile('changes.json'), 'utf8')) as ChangeReport;
    expect(schemaErrors(report)).toEqual([]);
    expect(report).toEqual({
      schemaVersion: 1,
      pluginId: 'example_synth',
      from: { pluginVersion: OLD_VERSION, snapshotSha256: sha256Hex(fs.readFileSync(path.join(temp.path, OLD_FILE))) },
      to: { pluginVersion: NEW_VERSION, snapshotSha256: sha256Hex(fs.readFileSync(fix.absPathOf('plugin-metadata'))) },
      changes: diffSnapshots({ ok: true, snapshot: old }, next),
    });
    // Non-vacuity: every planted change is there, in the printed order.
    expect(report.changes).toEqual([
      { entity: 'plugin', change: 'version', from: OLD_VERSION, to: NEW_VERSION },
      { entity: 'plugin', change: 'bundle', from: 'ab'.repeat(32), to: next.build.bundleSha256 },
      { entity: 'parameter', change: 'added', id: 'filter.resonance' },
      { entity: 'value', change: 'renamed', id: 'osc.wave', name: 'Ramp', from: 'Ramp', to: 'Saw' },
      { entity: 'page', change: 'changed', id: 'page.main' },
    ]);
  });

  it('its lines are the ones that catalog-diff prints', async () => {
    const fix = await project();
    writeOld(text(oldSnapshot(fix.snapshot())));
    expect((await exportPackRun(fix, '--changes-from', OLD_FILE)).code).toBe(0);
    const { changes } = JSON.parse(fs.readFileSync(packFile('changes.json'), 'utf8')) as ChangeReport;

    const printed = await runWith(fix.env, (io) => catalogDiffCommand([OLD_FILE, fix.absPathOf('plugin-metadata')], io));
    expect(printed).toEqual({ code: 0, stdout: formatChanges(changes), stderr: '' });
  });

  it('holds no path of the machine', async () => {
    const fix = await project();
    writeOld(text(oldSnapshot(fix.snapshot())));
    expect((await exportPackRun(fix, '--changes-from', path.join(temp.path, OLD_FILE))).code).toBe(0);
    const content = fs.readFileSync(packFile('changes.json'), 'utf8');
    for (const own of [temp.path, fix.snapshot().build.module, 'plugin-metadata.json']) {
      expect(content).not.toContain(own);
      expect(content).not.toContain(JSON.stringify(own).slice(1, -1));
    }
    expect(content).not.toMatch(/(?<![A-Za-z0-9])[A-Za-z]:[\\/]/);
  });

  it('two equal snapshots give an empty list', async () => {
    const fix = await project();
    const same = path.relative(temp.path, fix.absPathOf('plugin-metadata'));
    expect((await exportPackRun(fix, '--changes-from', same)).code).toBe(0);
    const report = JSON.parse(fs.readFileSync(packFile('changes.json'), 'utf8')) as ChangeReport;
    expect(report.changes).toEqual([]);
    expect(report.from).toEqual(report.to);
  });

  it('without the option there is no such file', async () => {
    const fix = await project();
    const result = await exportPackRun(fix);
    expect([result.code, result.stderr]).toEqual([0, '']);
    expect(fs.existsSync(packFile('catalog.json'))).toBe(true);
    expect(fs.existsSync(packFile('changes.json'))).toBe(false);
    expect(result.stdout).not.toContain('changes.json');
  });
});

describe('FR-030 a refused old snapshot writes nothing', () => {
  it.each([
    ['no JSON', (): string => 'not json', 'not JSON'],
    ['version 2', (old: Snapshot): string => text({ ...old, schemaVersion: 2 }), 'version 2, this build reads 1'],
    ['a broken shape', (old: Snapshot): string => text({ ...old, patterns: 'none' }),
      'schema-invalid (1 issues; first: type at /patterns)'],
    ['another plugin', (old: Snapshot): string => text({ ...old, plugin: { ...old.plugin, id: 'other_synth' } }),
      'a snapshot of the plugin other_synth, not of example_synth'],
    ['no such file', (): undefined => undefined, 'cannot be read (ENOENT)'],
  ])('%s', async (_label, contentOf, reason) => {
    const fix = await project();
    const content = contentOf(oldSnapshot(fix.snapshot()));
    if (content !== undefined) writeOld(content);
    // The examples are there, so a missing refusal would write a pack.
    writeExampleTree(path.join(temp.path, 'ex'), { pluginVersion: NEW_VERSION });
    const before = listTree(temp.path).filter((e) => !e.path.startsWith('ex'));

    const result = await exportPackRun(fix, '--changes-from', OLD_FILE);
    expect(result).toEqual({
      code: 1,
      stdout: '',
      stderr: `krate-demo export-pack: E_CHANGES_FROM: ${path.join(temp.path, OLD_FILE)}: ${reason}\n`,
    });
    expect(listTree(temp.path).filter((e) => !e.path.startsWith('ex'))).toEqual(before);
  });
});

describe('changeReportBytes', () => {
  it('a report that its own schema refuses is a defect, not a refusal of the old snapshot', () => {
    const next = exampleSnapshot();
    let thrown: unknown;
    try {
      changeReportBytes({ file: 'old.json', bytes: bytesOf(text(oldSnapshot(next))), snapshot: next, snapshotSha256: 'no hash' });
    } catch (error) {
      thrown = error;
    }
    expect(thrown).toBeInstanceOf(Error);
    expect(thrown).not.toBeInstanceOf(PackError);
    expect((thrown as Error).message).toContain('/to/snapshotSha256');
  });
});

describe('FR-032 the shared documents', () => {
  it('have the same bytes in the packs of two plugins, with and without changes', () => {
    // The fixture plugin has no preset; its examples load `preset.init`.
    const committed = readSnapshot(path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'));
    const fixture: Snapshot = {
      ...committed,
      authoring: { ...committed.authoring, presets: [{ id: 'preset.init', name: 'Init', category: 'Basic' }] },
      adapter: {
        ...committed.adapter,
        presets: [{ presetId: 'preset.init', path: 'C:/presets/Init.vstpreset', sha256: 'cd'.repeat(32) }],
      },
    };
    const input = examplePackInput();
    const { snapshot, snapshotSha256 } = input;
    const one = buildPack({
      ...input,
      changes: changeReportBytes({ file: 'old.json', bytes: bytesOf(text(oldSnapshot(snapshot))), snapshot, snapshotSha256 }),
    });
    const other = buildPack(examplePackInput({ snapshot: fixture, pluginBuild: fixture.build }));

    const contentOf = (pack: typeof one, name: string): string | undefined => {
      const file = pack.find((f) => f.path === name);
      return file === undefined ? undefined : sha256Hex(file.bytes);
    };
    expect([contentOf(one, 'changes.json') === undefined, contentOf(other, 'changes.json')]).toEqual([false, undefined]);
    expect(contentOf(one, 'catalog.json')).not.toBe(contentOf(other, 'catalog.json'));
    for (const name of ['AUTHORING.md', 'FORMAT.md', 'demo-file.schema.json']) {
      expect(contentOf(one, name), name).toBeDefined();
      expect(contentOf(other, name), name).toBe(contentOf(one, name));
    }
  });
});
