// `krate-demo validate` under Phase 10 (specs/krate-demo-phase10/spec.md FR-009, FR-010, FR-053, DS3, DS10; plan
// sections 3.2 and 3.3, PD10, PD11; tasks.md T041 and correction 6): the run configuration it validates under (missing
// -> DEFAULT_RUN_CONFIGURATION, a valid file's `process`, an invalid one refused with exit 1), the lock refusal (exit 6,
// nothing written), and `recordValidation` (src/cli/validation-inputs.ts), its ok result and each refusing step.
// In-process `validateCommand` on a `buildFixtureProject` project (the example snapshot, the fixture's build), as
// validate-cli.test.ts builds it.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { validateCommand } from '../../src/cli/validate.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { loadValidationInputs, recordValidation } from '../../src/cli/validation-inputs.ts';
import { lockHeldLine, readLockState } from '../../src/engine/jobs.ts';
import { openProject } from '../../src/project/index.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { serializeReport } from '../../src/validator/report.ts';
import { exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// The test's own copies of the paths (FR-020; DS3; DS10).
const RUN_CONFIGURATION = 'run-configuration.json';
const LOCK = ['execution', 'run.lock'];

/** A rule fixture's demo file with `pluginVersion` set to the fixture build's version (validate-cli.test.ts:29-33). */
function ruleDemo(relative: string): Record<string, unknown> {
  const doc = readFixtureJson(relative);
  if (typeof doc !== 'object' || doc === null || Array.isArray(doc)) throw new Error(`${relative} is not an object`);
  return { ...(doc as Record<string, unknown>), pluginVersion: '1.0.0' };
}

const VALID_DEMO = (): Record<string, unknown> => ruleDemo('rules/needs_review/flagged.json');
const PROVENANCE_DEMO = (): Record<string, unknown> => ruleDemo('rules/provenance_out_of_bounds/reject.json');

function sha256(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function runConfiguration(processMember: Record<string, unknown>, extra: Record<string, unknown> = {}): Record<string, unknown> {
  return { schemaVersion: 1, process: processMember, capture: { videoSize: { width: 1280, height: 720 } }, ...extra };
}

describe('validate: the run configuration and the lock (FR-009, FR-010, FR-053, PD11)', () => {
  const temp = useTempDir('krate-demo-p10-validate-cfg-');

  const project = async (): Promise<FixtureProject> => {
    const fix = await buildFixtureProject(temp.path, {
      snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }),
      record: 'roots',
    });
    fix.writeDemo(VALID_DEMO());
    return fix;
  };

  const writeRunConfiguration = (fix: FixtureProject, value: unknown): void => {
    fs.writeFileSync(path.join(fix.dir, RUN_CONFIGURATION), `${JSON.stringify(value, null, 2)}\n`);
  };

  const validate = async (fix: FixtureProject): Promise<{ code: ExitCode; stdout: string; stderr: string }> => {
    const out: string[] = [];
    const err: string[] = [];
    const io: CliIo = { cwd: temp.path, env: fix.env, stdout: (t) => out.push(t), stderr: (t) => err.push(t) };
    const code = await validateCommand([fix.dir], io);
    return { code, stdout: out.join(''), stderr: err.join('') };
  };

  const writtenReport = (fix: FixtureProject): ValidationReport =>
    JSON.parse(fs.readFileSync(fix.absPathOf('validation-report'), 'utf8')) as ValidationReport;

  it('SC-015 validate falls back: no run-configuration.json -> exit 0 under DEFAULT_RUN_CONFIGURATION (DS3)', async () => {
    const fix = await project();
    expect(fs.existsSync(path.join(fix.dir, RUN_CONFIGURATION))).toBe(false);
    const result = await validate(fix);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    const report = writtenReport(fix);
    expect(report.valid).toBe(true);
    expect(report.runConfiguration).toEqual(DEFAULT_RUN_CONFIGURATION);
  });

  it('FR-010 a valid run-configuration.json: the report is made under its process (44100 Hz)', async () => {
    const fix = await project();
    const processMember = { sampleRate: 44100, blockSize: 512, channels: 'stereo' };
    writeRunConfiguration(fix, runConfiguration(processMember));
    const result = await validate(fix);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(writtenReport(fix).runConfiguration).toEqual(processMember);
  });

  it('FR-009 an invalid run-configuration.json: exit 1, E_RUN_CONFIGURATION naming the file and the pointer, nothing written',
    async () => {
      const fix = await project();
      writeRunConfiguration(fix, runConfiguration({ ...DEFAULT_RUN_CONFIGURATION }, { audibleWindowMs: -1 }));
      const before = listTree(fix.dir);
      const result = await validate(fix);
      expect(result.code).toBe(1);
      expect(result.stdout).toBe('');
      const file = path.join(fix.dir, RUN_CONFIGURATION);
      expect(result.stderr.startsWith(`krate-demo validate: E_RUN_CONFIGURATION: ${file}: /audibleWindowMs: `)).toBe(true);
      expect(result.stderr.endsWith('\n')).toBe(true);
      expect(result.stderr.split('\n')).toHaveLength(2);
      expect(listTree(fix.dir)).toEqual(before);
    });

  it('FR-009 an unreadable run-configuration.json (a directory): exit 1, E_RUN_CONFIGURATION, nothing written', async () => {
    const fix = await project();
    fs.mkdirSync(path.join(fix.dir, RUN_CONFIGURATION));
    const before = listTree(fix.dir);
    const result = await validate(fix);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith(`krate-demo validate: E_RUN_CONFIGURATION: ${path.join(fix.dir, RUN_CONFIGURATION)}: `))
      .toBe(true);
    expect(listTree(fix.dir)).toEqual(before);
  });

  it('SC-011 live lock refuses validate: the test process pid -> exit 6, lock_held with the path and pid, nothing written',
    async () => {
      const fix = await project();
      const lockFile = path.join(fix.dir, ...LOCK);
      const lock = {
        schemaVersion: 1, runId: '20261219T100000Z-a1b2', pid: process.pid, startedAt: '2026-12-19T10:00:00.000Z',
        commandLine: ['krate-demo', 'run', fix.dir],
      };
      fs.mkdirSync(path.dirname(lockFile), { recursive: true });
      fs.writeFileSync(lockFile, `${JSON.stringify(lock, null, 2)}\n`);
      // The module's default probe answers for the test's own pid: alive.
      const state = await readLockState(fix.dir);
      if (state.kind !== 'live') throw new Error(`expected a live lock, read ${state.kind}`);
      const before = listTree(fix.dir);

      const result = await validate(fix);
      expect(result.code).toBe(6);
      expect(result.stdout).toBe('');
      expect(result.stderr).toBe(`${lockHeldLine('validate', state)}\n`);
      expect(result.stderr).toContain('precondition_failed: lock_held');
      expect(result.stderr).toContain(lockFile);
      expect(result.stderr).toContain(`pid ${String(process.pid)}`);
      expect(listTree(fix.dir)).toEqual(before);
    });

  it('PD11 an unreadable lock is refused as a live one: exit 6, nothing written', async () => {
    const fix = await project();
    const lockFile = path.join(fix.dir, ...LOCK);
    fs.mkdirSync(path.dirname(lockFile), { recursive: true });
    fs.writeFileSync(lockFile, 'not json\n');
    const before = listTree(fix.dir);
    const result = await validate(fix);
    expect(result.code).toBe(6);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo validate: precondition_failed: lock_held: /);
    expect(result.stderr).toContain(lockFile);
    expect(listTree(fix.dir)).toEqual(before);
  });
});

describe('recordValidation (PD10, tasks.md correction 6)', () => {
  const temp = useTempDir('krate-demo-p10-record-validation-');

  const io = (fix: FixtureProject): CliIo => ({
    cwd: temp.path, env: fix.env, stdout: () => undefined, stderr: () => undefined,
  });

  /** A project with `demo` written, its inputs loaded and validated in memory. */
  const prepared = async (demo: Record<string, unknown>): Promise<{
    fix: FixtureProject;
    inputs: Awaited<ReturnType<typeof loadValidationInputs>>;
    report: ValidationReport;
    reportBefore: Buffer;
  }> => {
    const fix = await buildFixtureProject(temp.path, {
      snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }),
      record: 'roots',
    });
    fix.writeDemo(demo);
    const inputs = await loadValidationInputs(fix.dir, io(fix));
    const { report } = validateDemo(inputs.demoBytes, inputs.context);
    return { fix, inputs, report, reportBefore: fs.readFileSync(fix.absPathOf('validation-report')) };
  };

  const reportEntry = async (fix: FixtureProject): Promise<unknown> =>
    (await openProject(fix.dir, { env: fix.env })).entries().find((e) => e.kind === 'validation-report');

  it('ok: reportSha256 is the SHA-256 of the written report, which is recorded', async () => {
    const { fix, inputs, report } = await prepared(VALID_DEMO());
    const result = await recordValidation(inputs.pm, report, inputs.context, fix.env);
    if (!result.ok) throw new Error(`expected ok, got ${result.step}`);
    const written = fs.readFileSync(fix.absPathOf('validation-report'));
    expect(written.toString('utf8')).toBe(serializeReport(report));
    expect(result.reportSha256).toBe(sha256(written));
    expect(result.pm.entries().find((e) => e.kind === 'validation-report')).toMatchObject({
      path: 'validation/validation-report.json', sha256: result.reportSha256,
    });
    expect(result.pm.entries().find((e) => e.kind === 'demo-file')).toMatchObject({ sha256: report.demoFile.sha256 });
  });

  it('provenance_bounds: recording the demo file refuses E_PROVENANCE_BOUNDS; no report written', async () => {
    const { fix, inputs, report, reportBefore } = await prepared(PROVENANCE_DEMO());
    const result = await recordValidation(inputs.pm, report, inputs.context, fix.env);
    if (result.ok || result.step !== 'provenance_bounds') throw new Error('expected provenance_bounds');
    expect(result.error.code).toBe('E_PROVENANCE_BOUNDS');
    expect(fs.readFileSync(fix.absPathOf('validation-report')).equals(reportBefore)).toBe(true);
    expect(await reportEntry(fix)).toBeUndefined();
  });

  it('demo_changed: demo.json rewritten after validation', async () => {
    const { fix, inputs, report, reportBefore } = await prepared(VALID_DEMO());
    fix.writeDemo(VALID_DEMO(), 4);
    const recorded = sha256(fs.readFileSync(fix.absPathOf('demo-file')));
    const result = await recordValidation(inputs.pm, report, inputs.context, fix.env);
    if (result.ok || result.step !== 'demo_changed') throw new Error('expected demo_changed');
    expect(result.message).toBe(
      `demo.json changed during validation: validated sha256 ${report.demoFile.sha256}, recorded sha256 ${recorded}`,
    );
    expect(fs.readFileSync(fix.absPathOf('validation-report')).equals(reportBefore)).toBe(true);
    expect(await reportEntry(fix)).toBeUndefined();
  });

  it('snapshot_changed: the recorded plugin-metadata hash differs from the validated one', async () => {
    const { fix, inputs, report, reportBefore } = await prepared(VALID_DEMO());
    const recorded = inputs.context.snapshotSha256;
    const validated = 'a'.repeat(64);
    const result = await recordValidation(inputs.pm, report, { ...inputs.context, snapshotSha256: validated }, fix.env);
    if (result.ok || result.step !== 'snapshot_changed') throw new Error('expected snapshot_changed');
    expect(result.message).toBe(
      `plugin-metadata changed during validation: validated sha256 ${validated}, recorded sha256 ${recorded}`,
    );
    expect(fs.readFileSync(fix.absPathOf('validation-report')).equals(reportBefore)).toBe(true);
    expect(await reportEntry(fix)).toBeUndefined();
  });

  it('build_changed: plugin-build.json bundleSha256 differs from the validated one', async () => {
    const { fix, inputs, report, reportBefore } = await prepared(VALID_DEMO());
    const onDisk = inputs.context.pluginBuild.bundleSha256;
    const validated = '2'.repeat(64);
    const context = { ...inputs.context, pluginBuild: { ...inputs.context.pluginBuild, bundleSha256: validated } };
    const result = await recordValidation(inputs.pm, report, context, fix.env);
    if (result.ok || result.step !== 'build_changed') throw new Error('expected build_changed');
    expect(result.message).toBe(
      `plugin-build changed during validation: validated bundleSha256 ${validated}, plugin-build.json bundleSha256 ${onDisk}`,
    );
    expect(fs.readFileSync(fix.absPathOf('validation-report')).equals(reportBefore)).toBe(true);
    expect(await reportEntry(fix)).toBeUndefined();
  });
});
