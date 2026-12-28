// FR-061, SC-014, PD14: `krate-demo run` refusing an invalid file at stage 1, run as a child process through the module
// the `krate-demo` script names, and the static import graph of `src/cli/run-command.ts`
// (specs/krate-demo-phase7/plan.md section 3.18, PD14, section 7.2 row `run-gate-cli.test.ts`; tasks.md T062).
// Phase 10 (specs/krate-demo-phase10/plan.md section 7.5 row `run-gate-cli.test.ts`, PD7; spec FR-061, FR-062, SC-015;
// tasks.md T051): `run-gate.ts` is gone with its exit-3 line; `run` takes `--host` and needs `run-configuration.json`
// (FR-009), so the child cases pass both; the graph case follows the static edges of the stage-1 path only, since the
// host adapter and the capture controller are loaded by `import()` after stage 1 (src/engine/defaults.ts).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { ValidationReport } from '../../src/validator/report.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { runCliChild } from '../helpers/cli.ts';
import { exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { runtimeImportGraph, runtimeSpecifiers } from '../helpers/import-graph.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { sha256Hex } from '../../src/project/hash.ts';

// The test's own copy of FR-061's line.
const RUN_USAGE = 'Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]';

/** A schema-valid run-configuration.json whose `process` is the validator's default (the minimal contract fixture). */
const RUN_CONFIGURATION = {
  schemaVersion: 1,
  process: DEFAULT_RUN_CONFIGURATION,
  capture: { videoSize: { width: 1280, height: 720 } },
};

/** A rule fixture's demo file with `pluginVersion` set to the fixture build's version. */
function ruleDemo(relative: string): Record<string, unknown> {
  const doc = readFixtureJson(relative);
  if (typeof doc !== 'object' || doc === null || Array.isArray(doc)) throw new Error(`${relative} is not an object`);
  return { ...(doc as Record<string, unknown>), pluginVersion: '1.0.0' };
}

describe('krate-demo run refuses an invalid file at stage 1 (FR-061, SC-014, PD18)', () => {
  const temp = useTempDir('krate-demo-p7-run-gate-cli-');

  /** A stub host path: a stage-1 refusal never starts it. */
  const hostExe = (): string => {
    const exe = path.join(temp.path, 'host', 'krate_demo_host.exe');
    fs.mkdirSync(path.dirname(exe), { recursive: true });
    fs.writeFileSync(exe, 'not a real host: stage 1 refuses before any host\n');
    return exe;
  };

  /** The fixture project with a run-configuration.json: example snapshot with the fixture's build, roots recorded. */
  const project = async (record: 'roots' | 'none' = 'roots'): Promise<FixtureProject> => {
    const fix = await buildFixtureProject(temp.path, {
      snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }),
      record,
    });
    fs.writeFileSync(path.join(fix.dir, 'run-configuration.json'), `${JSON.stringify(RUN_CONFIGURATION, null, 2)}\n`);
    return fix;
  };

  const run = (fix: FixtureProject): ReturnType<typeof runCliChild> =>
    runCliChild(['run', fix.dir, '--host', hostExe()], { cwd: temp.path, env: fix.env });

  /** The report stage 1 judges with: the project's snapshot bytes and build, the default configuration. */
  const expectedReport = (fix: FixtureProject): ValidationReport => {
    const snapshotBytes = fs.readFileSync(fix.absPathOf('plugin-metadata'));
    const build = JSON.parse(fs.readFileSync(fix.absPathOf('plugin-build'), 'utf8')) as {
      pluginVersion: string; bundleSha256: string;
    };
    return validateDemo(new Uint8Array(fs.readFileSync(fix.absPathOf('demo-file'))), {
      snapshot: fix.snapshot(),
      snapshotSha256: sha256Hex(snapshotBytes),
      pluginBuild: { pluginVersion: build.pluginVersion, bundleSha256: build.bundleSha256 },
    }).report;
  };

  it('SC-014 run on an invalid file', async () => {
    const fix = await project();
    fix.writeDemo(ruleDemo('rules/duplicate_id/reject.json'));
    const result = run(fix);
    expect(result.signal).toBeNull();
    expect(result.status).toBe(1);
    expect(result.stderr).toBe('');
    const report = expectedReport(fix);
    expect(report.valid).toBe(false);
    expect(result.stdout).toBe(renderReportText(report));
    expect(result.stdout).toContain('ERROR duplicate_id at /narration/2/id');
  });

  it('SC-014 run on an invalid file writes nothing', async () => {
    const fix = await project();
    fix.writeDemo(ruleDemo('rules/duplicate_id/reject.json'));
    const before = listTree(fix.dir);
    const manifest = fix.manifestBytes();
    const result = run(fix);
    expect(result.status).toBe(1);
    expect(listTree(fix.dir)).toEqual(before);
    expect(fix.manifestBytes().equals(manifest)).toBe(true);
  });

  it('run without a current snapshot exits 6 with the run record failed (FR-003, FR-048, FR-062 input_not_current)',
    async () => {
      const fix = await project('none');
      fix.writeDemo(ruleDemo('rules/needs_review/flagged.json'));
      const before = listTree(fix.dir);
      const result = run(fix);
      expect(result.status).toBe(6);
      expect(result.stderr).toBe('');
      expect(result.stdout).toMatch(/^krate-demo run report: run \S+ failed \(precondition_failed: input_not_current\), exit 6\n/);
      // FR-003 runs after stage 1 and the lock: the run record is the only write, the lock is gone, nothing else changed.
      const after = listTree(fix.dir);
      const added = after.filter((e) => !before.some((b) => b.path === e.path)).map((e) => e.path);
      expect(added.every((p) => p === 'execution' || p.startsWith('execution/runs'))).toBe(true);
      const recordFile = added.find((p) => p.endsWith('/run-record.json'));
      if (recordFile === undefined) throw new Error(`no run record among ${added.join(', ')}`);
      const record = JSON.parse(fs.readFileSync(path.join(fix.dir, ...recordFile.split('/')), 'utf8')) as {
        state: string; category: string; reason: string; exitCode: number;
      };
      expect([record.state, record.category, record.reason, record.exitCode])
        .toEqual(['failed', 'precondition_failed', 'input_not_current', 6]);
      expect(fs.existsSync(path.join(fix.dir, 'execution', 'run.lock'))).toBe(false);
      // Every file that was there is unchanged (a directory's mtime moves when the run adds or removes an entry in it).
      const files = (list: typeof before): typeof before => list.filter((e) => e.kind === 'file');
      expect(files(after).filter((e) => before.some((b) => b.path === e.path))).toEqual(files(before));
    });

  it('a usage error (no <projectDir>) exits 2 with RUN_USAGE', () => {
    const result = runCliChild(['run'], { cwd: temp.path, env: process.env });
    expect(result.status).toBe(2);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(`krate-demo run: missing <projectDir>\n${RUN_USAGE}\n`);
  });
});

describe('the stage-1 path of run reaches no host-starting module (PD7, PD14, FR-002, SC-015)', () => {
  it('run-command.ts statically reaches no host, capture-controller or metadata-generator module', () => {
    expect(fs.existsSync(new URL('../../src/cli/run-gate.ts', import.meta.url))).toBe(false);
    const graph = runtimeImportGraph('src/cli/run-command.ts', { dynamic: false });
    // Non-vacuity: the static graph follows the engine, the inputs, the gate and the project manager.
    for (const reached of [
      'src/engine/index.ts',
      'src/engine/defaults.ts',
      'src/cli/validation-inputs.ts',
      'src/validator/gate.ts',
      'src/project/record.ts',
    ]) {
      expect(graph.has(reached), reached).toBe(true);
    }
    for (const forbidden of [
      'src/host/launcher.ts',
      'src/host/client.ts',
      'src/host/adapter.ts',
      'src/host/index.ts',
      'src/capture/controller.ts',
      'src/capture/seams.ts',
      'src/metadata/index.ts',
      // Phase 14 plan section 2: narration is reached only through the lazy import of src/engine/defaults.ts.
      'src/narration/importer.ts',
      'src/narration/decode.ts',
    ]) {
      expect(fs.existsSync(new URL(`../../${forbidden}`, import.meta.url)), `${forbidden} exists`).toBe(true);
      expect(graph.has(forbidden), forbidden).toBe(false);
    }
  });
});

describe('the import scanner (PD14)', () => {
  const temp = useTempDir('krate-demo-p10-import-graph-');

  it('a whole-statement import type or export type is not an edge', () => {
    expect(runtimeSpecifiers("import type { A } from './a.ts';\nexport type { B } from './b.ts';\n")).toEqual([]);
    expect(runtimeSpecifiers("import type {\n  A,\n  B,\n} from './a.ts';\nexport type * from './c.ts';\n")).toEqual([]);
  });

  it('import { type X } is an edge', () => {
    expect(runtimeSpecifiers("import { type X } from './x.ts';\n")).toEqual(['./x.ts']);
    expect(runtimeSpecifiers("import { a, type Y } from './y.ts';\n")).toEqual(['./y.ts']);
  });

  it('import from, export from, a side-effect import and import() are edges', () => {
    expect(runtimeSpecifiers("import { a } from './a.ts';")).toEqual(['./a.ts']);
    expect(runtimeSpecifiers("import * as ns from './n.ts';")).toEqual(['./n.ts']);
    expect(runtimeSpecifiers("import d, { e } from './d.ts';")).toEqual(['./d.ts']);
    expect(runtimeSpecifiers("export { f } from './f.ts';")).toEqual(['./f.ts']);
    expect(runtimeSpecifiers("export * from './g.ts';")).toEqual(['./g.ts']);
    expect(runtimeSpecifiers("import './side.ts';")).toEqual(['./side.ts']);
    expect(runtimeSpecifiers("const m = await import('./late.ts');")).toEqual(['./late.ts']);
    expect(runtimeSpecifiers("const m = await import(\n  './late.ts'\n);")).toEqual(['./late.ts']);
  });

  it('a commented-out import is not an edge', () => {
    expect(runtimeSpecifiers("// import { a } from './a.ts';\n/* export * from './b.ts'; */\n")).toEqual([]);
  });

  it('an export without from is not an edge', () => {
    expect(runtimeSpecifiers("export const from = 'x';\nexport function f(): void {}\n")).toEqual([]);
  });

  it('{ dynamic: false } leaves out a module reached only through import()', () => {
    fs.writeFileSync(path.join(temp.path, 'entry.ts'),
      "import { a } from './static.ts';\nexport async function late(): Promise<unknown> { return import('./late.ts'); }\n");
    fs.writeFileSync(path.join(temp.path, 'static.ts'), "import './leaf.ts';\nexport const a = 1;\n");
    fs.writeFileSync(path.join(temp.path, 'leaf.ts'), 'export {};\n');
    fs.writeFileSync(path.join(temp.path, 'late.ts'), "import './late-leaf.ts';\nexport const b = 2;\n");
    fs.writeFileSync(path.join(temp.path, 'late-leaf.ts'), 'export {};\n');
    const names = (graph: Set<string>): string[] => [...graph].map((id) => path.posix.basename(id)).sort();
    const entry = path.join(temp.path, 'entry.ts');
    expect(names(runtimeImportGraph(entry, { dynamic: false }))).toEqual(['entry.ts', 'leaf.ts', 'static.ts']);
    expect(names(runtimeImportGraph(entry))).toEqual(['entry.ts', 'late-leaf.ts', 'late.ts', 'leaf.ts', 'static.ts']);
  });
});
