// The command table of `krate-demo preview` and `krate-demo export` (specs/krate-demo-phase15/tasks.md T060; SC-001; FR-001
// to FR-003, FR-007 to FR-009, FR-058). A refusal goes through `runCli`, as the user's command line does; a run that
// renders takes the fake FFmpeg, so it calls the command function. The order of the refusals is in
// assembly-inputs.test.ts, the help text in cli.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { exportCommand } from '../../src/cli/export.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import type { RunLock } from '../../src/engine/jobs.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { TEST_RUN_ID } from '../helpers/engine-run-context.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-cli-');

const COMMANDS = ['preview', 'export'] as const;
type Command = (typeof COMMANDS)[number];
const RENDERING = { preview: previewCommand, export: exportCommand } as const;
const VIDEO = { preview: 'render/preview.mp4', export: 'render/final-demo.mp4' } as const;

const ONE = { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 1200 } }] } as const;
/** A pid no process has (import-voice-cli.test.ts uses the same one). */
const DEAD_PID = 2147483644;
const INSTALL_HINT = 'Install FFmpeg 9.1 or newer on PATH, or set KRATE_DEMO_FFMPEG to the folder that holds '
  + 'ffmpeg.exe and ffprobe.exe.';

const lockFile = (project: AssemblyTestProject): string => path.join(project.dir, 'execution', 'run.lock');

function writeLock(project: AssemblyTestProject, pid: number): void {
  const lock: RunLock = { schemaVersion: 1, runId: TEST_RUN_ID, pid, startedAt: '2026-12-20T10:00:00.000Z',
    commandLine: ['krate-demo', 'run'] };
  fs.writeFileSync(lockFile(project), JSON.stringify(lock));
}

/** The project as `init` leaves it: a report was never made. */
function forgetReport(project: AssemblyTestProject): void {
  const manifest = path.join(project.dir, 'project.json');
  const value = JSON.parse(fs.readFileSync(manifest, 'utf8')) as { readonly artifacts: readonly { readonly kind: string }[] };
  const artifacts = value.artifacts.filter((a) => a.kind !== 'validation-report');
  fs.writeFileSync(manifest, `${JSON.stringify({ ...value, artifacts }, null, 2)}\n`);
  fs.rmSync(path.join(project.dir, 'validation', 'validation-report.json'));
}

const toolsFolder = (project: AssemblyTestProject): string => path.join(project.root, 'tools');

interface Refusal {
  readonly name: string;
  readonly code: ExitCode;
  readonly plant?: (project: AssemblyTestProject) => void | Promise<void>;
  /** Arguments after the project folder. */
  readonly extra?: readonly string[];
  /** All that stderr holds after `krate-demo <command>: `. */
  readonly message: (project: AssemblyTestProject, command: Command) => string;
}

const REFUSALS: readonly Refusal[] = [
  { name: 'no validation report', code: 1, plant: forgetReport,
    message: () => 'E_INPUT_NOT_RECORDED: validation-report is not recorded; run krate-demo validate first\n' },
  { name: 'an invalid report', code: 1,
    // `validate` writes and records the report of an invalid file too.
    plant: async (project) => {
      await expect(project.editDemo((demo) => ({ ...demo, targetDurationMs: -1 }))).rejects.toThrow('validate exited 1');
    },
    message: () => 'E_REPORT_INVALID: validation-report has errors: demo.json is not valid; run krate-demo validate first\n' },
  { name: 'a live lock', code: 6,
    plant: (project) => {
      writeLock(project, process.pid);
    },
    message: (project) => {
      const [lock, pid] = [lockFile(project), String(process.pid)];
      return `precondition_failed: lock_held: ${lock} is held by run ${TEST_RUN_ID}, pid ${pid}, started `
        + `2026-12-20T10:00:00.000Z. If no krate-demo run with pid ${pid} is running, delete the lock: del "${lock}"\n`;
    } },
  { name: 'an unreadable lock', code: 6,
    plant: (project) => {
      fs.writeFileSync(lockFile(project), 'not JSON');
    },
    message: (project) => `precondition_failed: lock_held: ${lockFile(project)} cannot be read (<reason>). `
      + `If no krate-demo run is running, delete the lock: del "${lockFile(project)}"\n` },
  { name: 'no FFmpeg', code: 1,
    plant: (project) => {
      for (const exe of ['ffmpeg.exe', 'ffprobe.exe']) fs.rmSync(path.join(toolsFolder(project), exe));
    },
    message: (project) => `ffmpeg not found: KRATE_DEMO_FFMPEG = ${toolsFolder(project)} holds no ffmpeg.exe `
      + `(PATH is not searched while KRATE_DEMO_FFMPEG is set). ${INSTALL_HINT}\n` },
  { name: 'no ffprobe', code: 1,
    plant: (project) => {
      fs.rmSync(path.join(toolsFolder(project), 'ffprobe.exe'));
    },
    message: (project) => `ffprobe not found: KRATE_DEMO_FFMPEG = ${toolsFolder(project)} holds no ffprobe.exe `
      + `(PATH is not searched while KRATE_DEMO_FFMPEG is set). ${INSTALL_HINT}\n` },
  { name: 'a bad configuration', code: 2,
    plant: (project) => {
      project.writeSettings({ schemaVersion: 1, output: { crf: 20 } });
    },
    message: () => 'render-configuration.json at /output/crf: is not a known member\n' },
  { name: 'an extra argument', code: 2, extra: ['more'],
    message: (_project, command) => `unexpected argument 'more'\nUsage: krate-demo ${command} <projectDir>${command === 'export' ? ' [--preset <id>]' : ''}\n` },
];

describe('the refusals (SC-001)', () => {
  const ROWS = COMMANDS.flatMap((command) => REFUSALS.map((refusal) => ({ ...refusal, command })));

  it.each(ROWS)('$command, $name: exit $code', async ({ command, code, plant, extra = [], message }) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    await plant?.(project);
    const before = project.snapshotOfFiles('full'); // every row is refused before the lock
    const io = project.io();

    const exit = await runCli([command, project.dir, ...extra], io);

    // Node words the reason of an unreadable lock.
    const err = io.err().replace(/ cannot be read \(.+\)\. If /, ' cannot be read (<reason>). If ');
    expect({ exit, out: io.out(), err }).toEqual(
      { exit: code, out: '', err: `krate-demo ${command}: ${message(project, command)}` });
    expect(project.snapshotOfFiles('full')).toEqual(before);
  });
});

describe('a run that renders (SC-001)', () => {
  it.each(COMMANDS)('%s: a stale lock is recovered, exit 0', async (command) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writeLock(project, DEAD_PID);
    const io = project.io();

    const exit = await RENDERING[command]([project.dir], io, project.deps(fakeFfmpeg()));

    expect(exit, io.err()).toBe(0);
    expect(io.err()).toMatch(new RegExp(`^krate-demo ${command}: warning: recovered_lock_without_record: the stale lock of run `
      + `${TEST_RUN_ID} \\(pid ${String(DEAD_PID)}\\) .+\\n$`));
    expect(fs.existsSync(lockFile(project))).toBe(false);
    expect(fs.existsSync(path.join(project.dir, VIDEO[command]))).toBe(true);
  });

  it.each(COMMANDS)('%s: a successful run prints every item of FR-009', async (command) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const io = project.io();

    const exit = await RENDERING[command]([project.dir], io, project.deps(fakeFfmpeg()));

    expect({ exit, err: io.err() }).toEqual({ exit: 0, err: '' });
    const lines = io.out().trimEnd().split('\n');
    const results = lines.findIndex((line) => !/^rendering \d+ %$/.test(line));
    expect(results, 'progress lines before the results').toBeGreaterThanOrEqual(1);
    expect(lines.slice(results)).toEqual([
      `video: ${VIDEO[command]}`,
      'duration: 9.0 s', // the opening title, 2000 ms of content and the closing card
      'loudness: -14.0 LUFS', // the fake measures the target
      expect.stringMatching(/^true peak: -\d+\.\d dBTP$/),
      expect.stringMatching(/^gains: voice [+-]?\d+\.\d dB, plugin [+-]?\d+\.\d dB, mix [+-]?\d+\.\d dB$/),
      expect.stringMatching(/^FFmpeg: ffmpeg version 9\.1-fake /),
    ]);
  });
});

it('no test file pins a stub', () => {
  const stubList = ['STUB', 'PHASES'].join('_'); // in two parts, so that this file does not name it
  const folder = fileURLToPath(new URL('.', import.meta.url));
  const tests = fs.readdirSync(folder).filter((name) => name.endsWith('.test.ts'));
  expect(tests).toContain('cli.test.ts');
  expect(tests.filter((name) => fs.readFileSync(path.join(folder, name), 'utf8').includes(stubList))).toEqual([]);
  expect(fs.existsSync(fileURLToPath(new URL('../../src/cli/stubs.ts', import.meta.url)))).toBe(false);
});
