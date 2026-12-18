// FR-061, SC-014, PD14, PD18: `krate-demo run <projectDir>` up to the gate, run as a child process through the module
// the `krate-demo` script names, and the runtime import graph of `src/cli/run-gate.ts`
// (specs/krate-demo-phase7/plan.md section 3.18, PD14, PD18, section 7.2 row `run-gate-cli.test.ts`; tasks.md T062).

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import type { ValidationReport } from '../../src/validator/report.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { runCliChild } from '../helpers/cli.ts';
import { exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { runtimeImportGraph, runtimeSpecifiers } from '../helpers/import-graph.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { sha256Hex } from '../../src/project/hash.ts';

// The test's own copies (plan PD18, section 3.18).
const RUN_LINE = 'krate-demo run: replay not implemented yet (roadmap Phase 10)\n';
const RUN_USAGE = 'Usage: krate-demo run <projectDir>';

/** A rule fixture's demo file with `pluginVersion` set to the fixture build's version. */
function ruleDemo(relative: string): Record<string, unknown> {
  const doc = readFixtureJson(relative);
  if (typeof doc !== 'object' || doc === null || Array.isArray(doc)) throw new Error(`${relative} is not an object`);
  return { ...(doc as Record<string, unknown>), pluginVersion: '1.0.0' };
}

describe('krate-demo run up to the gate (FR-061, SC-014, PD18)', () => {
  const temp = useTempDir('krate-demo-p7-run-gate-cli-');

  /** The fixture project: example snapshot with the fixture's build, the three roots recorded. */
  const project = (): Promise<FixtureProject> =>
    buildFixtureProject(temp.path, { snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }), record: 'roots' });

  const run = (fix: FixtureProject): ReturnType<typeof runCliChild> =>
    runCliChild(['run', fix.dir], { cwd: temp.path, env: fix.env });

  /** The report `validate` would judge with: the project's snapshot bytes and build, the default configuration. */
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

  it('SC-014 run on a valid file', async () => {
    const fix = await project();
    fix.writeDemo(ruleDemo('rules/needs_review/flagged.json'));
    expect(expectedReport(fix).valid).toBe(true);
    const result = run(fix);
    expect(result.signal).toBeNull();
    expect(result.status).toBe(3);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(RUN_LINE);
  });

  it('SC-014 run writes nothing', async () => {
    const fix = await project();
    for (const [relative, status] of [
      ['rules/duplicate_id/reject.json', 1],
      ['rules/needs_review/flagged.json', 3],
    ] as const) {
      fix.writeDemo(ruleDemo(relative));
      const before = listTree(fix.dir);
      const manifest = fix.manifestBytes();
      const result = run(fix);
      expect(result.status).toBe(status);
      expect(listTree(fix.dir)).toEqual(before);
      expect(fix.manifestBytes().equals(manifest)).toBe(true);
    }
  });

  it('run without a current snapshot exits 1 naming krate-demo metadata', async () => {
    const fix = await buildFixtureProject(temp.path, {
      snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }),
      record: 'none',
    });
    fix.writeDemo(ruleDemo('rules/needs_review/flagged.json'));
    const before = listTree(fix.dir);
    const result = run(fix);
    expect(result.status).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo run: /);
    expect(result.stderr).toContain('krate-demo metadata');
    expect(listTree(fix.dir)).toEqual(before);
  });

  it('a usage error (no <projectDir>) exits 2 with RUN_USAGE', () => {
    const result = runCliChild(['run'], { cwd: temp.path, env: process.env });
    expect(result.status).toBe(2);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(`krate-demo run: missing <projectDir>\n${RUN_USAGE}\n`);
  });
});

describe('run-gate.ts reaches no host-starting module (PD14, FR-061, SC-014)', () => {
  it('run-gate.ts reaches no host-starting module', () => {
    const graph = runtimeImportGraph('src/cli/run-gate.ts');
    // Non-vacuity: the graph follows the gate and the inputs into the validator and the project manager.
    for (const reached of ['src/cli/validation-inputs.ts', 'src/validator/gate.ts', 'src/project/record.ts']) {
      expect(graph.has(reached), reached).toBe(true);
    }
    for (const forbidden of [
      'src/host/launcher.ts',
      'src/host/client.ts',
      'src/host/adapter.ts',
      'src/host/index.ts',
      'src/metadata/index.ts',
    ]) {
      expect(graph.has(forbidden), forbidden).toBe(false);
    }
  });

  it('run-gate.ts imports at run time only the inputs, the usage lines, the gate and the renderer (plan 3.18)', () => {
    const own = runtimeSpecifiers(fs.readFileSync(new URL('../../src/cli/run-gate.ts', import.meta.url), 'utf8'));
    expect([...own].sort()).toEqual(
      ['../validator/gate.ts', '../validator/render-text.ts', './usage.ts', './validation-inputs.ts'].sort(),
    );
  });
});

describe('the import scanner (PD14)', () => {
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
});
