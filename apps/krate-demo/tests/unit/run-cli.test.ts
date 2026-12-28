// The `run` command surface (specs/krate-demo-phase10/spec.md FR-061 to FR-063, FR-073, FR-077, SC-015, SC-018,
// SC-021; plan sections 3.12 CLI rows, 3.13, PD7, PD12, PD13; tasks.md T051): the usage and help lines, the flag and
// run-configuration refusals (each before any lock, host or write), the printed run report and the progress lines on
// fixtures, the stdin line handler and the readline and signal seams. Every case that drives a real engine run through
// the CLI is T060's (`run-cli-run.test.ts`).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { PassThrough } from 'node:stream';
import { describe, expect, it } from 'vitest';

import { HELP_TEXT } from '../../src/cli/help.ts';
import { runCli } from '../../src/cli/run.ts';
import type { CliIo } from '../../src/cli/run.ts';
import {
  handleStdinLine, processSignals, progressLine, readlineLines, renderDryRunOutline, renderRunReport, runRunCommand,
} from '../../src/cli/run-command.ts';
import { RUN_USAGE } from '../../src/cli/usage.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { LoggedFinding } from '../../src/engine/execution-log.ts';
import type { DryRunOutline } from '../../src/engine/index.ts';
import { lockHeldLine, parseRunEvent, readLockState, readRunRecord } from '../../src/engine/jobs.ts';
import type { RunEvent, RunRecord } from '../../src/engine/jobs.ts';
import { planLiveHolds } from '../../src/narration/holds.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { TEST_RUN_CONFIGURATION } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { listTree } from '../helpers/listing.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// The test's own copies: FR-061's usage line and plan section 3.12 row `help.ts:14`.
const PINNED_USAGE =
  'Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]';
// With the workflow steps of Phase 16 (specs/krate-demo-phase16/plan.md section 3.1, FR-006).
const PINNED_HELP_LINE =
  '  run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]   validate demo.json, then replay it '
  + '(step 7; with --segment also step 10)';

interface CapturedIo {
  readonly io: CliIo;
  readonly stdout: () => string;
  readonly stderr: () => string;
}

function captureIo(cwd: string, env: NodeJS.ProcessEnv): CapturedIo {
  const out: string[] = [];
  const err: string[] = [];
  return {
    io: { cwd, env, stdout: (t) => out.push(t), stderr: (t) => err.push(t) },
    stdout: () => out.join(''),
    stderr: () => err.join(''),
  };
}

describe('usage and help (FR-061, SC-015)', () => {
  const temp = useTempDir('krate-demo-p10-run-cli-');

  it('usage and help pinned', async () => {
    expect(RUN_USAGE).toBe(PINNED_USAGE);
    expect(HELP_TEXT.split('\n')).toContain(PINNED_HELP_LINE);
    expect(HELP_TEXT).not.toContain('replay not implemented yet');

    const c = captureIo(temp.path, process.env);
    expect(await runCli(['run'], c.io)).toBe(2);
    expect(c.stdout()).toBe('');
    expect(c.stderr()).toBe(`krate-demo run: missing <projectDir>\n${PINNED_USAGE}\n`);
  });

  it('missing --host exits 2', async () => {
    const c = captureIo(temp.path, process.env);
    expect(await runCli(['run', path.join(temp.path, 'project')], c.io)).toBe(2);
    expect(c.stdout()).toBe('');
    expect(c.stderr()).toBe(`krate-demo run: missing --host <exe>\n${PINNED_USAGE}\n`);
  });

  it('an unknown option and --segment without a value exit 2', async () => {
    for (const [args, problem] of [
      [['run', 'p', '--host', 'h.exe', '--frobnicate'], "unknown option '--frobnicate'"],
      [['run', 'p', '--host', 'h.exe', '--segment'], "option '--segment' needs a value"],
    ] as const) {
      const c = captureIo(temp.path, process.env);
      expect(await runCli(args, c.io)).toBe(2);
      expect(c.stderr()).toBe(`krate-demo run: ${problem}\n${PINNED_USAGE}\n`);
    }
  });
});

describe('refusals before any host or write (FR-009, FR-053, FR-062, FR-077, SC-011, SC-015)', () => {
  const temp = useTempDir('krate-demo-p10-run-cli-');

  interface Rig {
    readonly project: EngineProject;
    readonly host: FakeEngineHost;
    readonly capture: ScriptedCapture;
    readonly run: (args: readonly string[]) => Promise<{ code: number; stdout: string; stderr: string }>;
  }

  const rig = async (runConfiguration: unknown): Promise<Rig> => {
    const project = await buildEngineProject(temp.path, {
      demo: fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json')),
      ...(runConfiguration === undefined ? {} : { runConfiguration }),
    });
    const host = fakeEngineHost();
    const capture = scriptedCapture({}, { clock: systemClock });
    const run = async (args: readonly string[]): Promise<{ code: number; stdout: string; stderr: string }> => {
      const c = captureIo(temp.path, project.env);
      const code = await runRunCommand(args, c.io, {
        engine: { openHost: host.openHost, createCapture: () => capture, clock: systemClock },
      });
      return { code, stdout: c.stdout(), stderr: c.stderr() };
    };
    return { project, host, capture, run };
  };

  /** Nothing started and nothing written: no spawn, no capture call, the temp listing unchanged, no lock. */
  const expectNothingHappened = (r: Rig, before: ReturnType<typeof listTree>): void => {
    expect(r.host.spawns).toHaveLength(0);
    expect(r.capture.calls).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
    expect(fs.existsSync(path.join(r.project.dir, 'execution', 'run.lock'))).toBe(false);
  };

  it('SC-011 live lock refuses run: the test process pid -> exit 6, lock_held with the path and pid, nothing written',
    async () => {
      const r = await rig(TEST_RUN_CONFIGURATION);
      const lockFile = path.join(r.project.dir, 'execution', 'run.lock');
      fs.mkdirSync(path.dirname(lockFile), { recursive: true });
      fs.writeFileSync(lockFile, `${JSON.stringify({ schemaVersion: 1, runId: '20261219T100000Z-a1b2', pid: process.pid,
        startedAt: '2026-12-19T10:00:00.000Z', commandLine: ['krate-demo', 'run', r.project.dir] }, null, 2)}\n`);
      const state = await readLockState(r.project.dir);
      if (state.kind !== 'live') throw new Error(`expected a live lock, read ${state.kind}`);
      const before = listTree(temp.path);

      const result = await r.run([r.project.dir, '--host', r.project.hostExe]);
      expect(result.code).toBe(6);
      expect(result.stdout).toBe('');
      expect(result.stderr).toBe(`${lockHeldLine('run', state)}\n`);
      expect(result.stderr).toContain('precondition_failed: lock_held');
      expect(result.stderr).toContain(lockFile);
      expect(result.stderr).toContain(`pid ${String(process.pid)}`);
      expect(r.host.spawns).toHaveLength(0);
      expect(r.capture.calls).toHaveLength(0);
      expect(listTree(temp.path)).toEqual(before);
    });

  it('--dry-run --resume and --resume --segment x exit 2', async () => {
    const r = await rig(TEST_RUN_CONFIGURATION);
    const before = listTree(temp.path);
    for (const [flags, problem] of [
      [['--dry-run', '--resume'], '--dry-run cannot be combined with --resume'],
      [['--resume', '--segment', 'the_mass'], '--resume cannot be combined with --segment'],
      [['--segment', 'the_mass', '--resume'], '--resume cannot be combined with --segment'],
    ] as const) {
      const result = await r.run([r.project.dir, '--host', r.project.hostExe, ...flags]);
      expect(result.code).toBe(2);
      expect(result.stdout).toBe('');
      expect(result.stderr).toBe(`krate-demo run: ${problem}\n${PINNED_USAGE}\n`);
    }
    expectNothingHappened(r, before);
  });

  it('no run-configuration exits 2 naming the file', async () => {
    const r = await rig(undefined);
    const before = listTree(temp.path);
    const result = await r.run([r.project.dir, '--host', r.project.hostExe]);
    expect(result.code).toBe(2);
    expect(result.stdout).toBe('');
    const file = path.join(r.project.dir, 'run-configuration.json');
    expect(result.stderr).toBe(`krate-demo run: ${file}: missing: run-configuration.json does not exist\n`);
    expectNothingHappened(r, before);
  });

  it('invalid run-configuration names the pointer', async () => {
    const r = await rig({ ...TEST_RUN_CONFIGURATION, audibleWindowMs: -1 });
    const before = listTree(temp.path);
    const result = await r.run([r.project.dir, '--host', r.project.hostExe]);
    expect(result.code).toBe(2);
    expect(result.stdout).toBe('');
    const file = path.join(r.project.dir, 'run-configuration.json');
    expect(result.stderr.startsWith(`krate-demo run: ${file}: invalid at /audibleWindowMs: `), result.stderr).toBe(true);
    expect(result.stderr.endsWith('\n')).toBe(true);
    expect(result.stderr.split('\n')).toHaveLength(2);
    expectNothingHappened(r, before);
  });
});

// ---- The printed report and the progress lines (FR-063, SC-018, SC-021) --------------------------------------------

const RUN_ID = '20261219T100000Z-ab12';
const RUN_DIR = `execution/runs/${RUN_ID}`;
const SHA_DEMO = 'a'.repeat(64);
const SHA_CFG = 'b'.repeat(64);

/** A schema-valid record of a two-segment run: `intro` completed, `detail` failed with a finding; one warning. */
const REPORT_RECORD: RunRecord = {
  schemaVersion: 1, runId: RUN_ID, pid: 4242, mode: 'full', segmentIds: ['intro', 'detail'],
  commandLine: ['krate-demo', 'run', 'C:/demo/project', '--host', 'C:/demo/krate_demo_host.exe'],
  state: 'failed', category: 'action_failed', reason: null,
  startedAt: '2026-12-19T10:00:00.000Z', endedAt: '2026-12-19T10:01:00.000Z',
  demoSha256: SHA_DEMO, runConfigurationSha256: SHA_CFG,
  segments: [
    { id: 'intro', index: 0, outcome: 'completed', category: null, reason: null, attempts: [
      { attemptId: `${RUN_ID}-0-1`, attempt: 1, dir: `${RUN_DIR}/${RUN_ID}-0-1`, outcome: 'completed', category: null,
        reason: null, countsAsRetry: false, hostSessionNumber: 1, logPath: `${RUN_DIR}/${RUN_ID}-0-1/execution-log.json` },
    ] },
    { id: 'detail', index: 1, outcome: 'failed', category: 'action_failed', reason: null, attempts: [
      { attemptId: `${RUN_ID}-1-1`, attempt: 1, dir: `${RUN_DIR}/${RUN_ID}-1-1`, outcome: 'failed',
        category: 'action_failed', reason: null, countsAsRetry: false, hostSessionNumber: 1,
        logPath: `${RUN_DIR}/${RUN_ID}-1-1/execution-log.json` },
    ] },
  ],
  hostSessions: [{ number: 1, recordDir: `${RUN_DIR}/host-1`, endedAt: '2026-12-19T10:01:00.000Z', record: null }],
  forgotten: [],
  findings: [{
    ruleId: 'action_failed', severity: 'error', path: '/segments/1/actions/0', value: 'preset.sub.heavy_mass',
    allowed: { description: 'a preset load that completes within 50 ms of its sample' },
    fixHint: 'Place the load_preset in silence or earlier in the segment.',
    message: 'load_preset preset.sub.heavy_mass completed late; actions 1 to 3 did not run.',
  }],
  warnings: [{
    name: 'notifications_not_suppressed', segmentId: 'intro',
    message: 'Windows notifications are not suppressed: a toast may appear in the recording.',
  }],
  exitCode: 4,
};

const PINNED_REPORT = [
  `krate-demo run report: run ${RUN_ID} failed (action_failed), exit 4`,
  `demo.json sha256 ${SHA_DEMO}`,
  `run configuration sha256 ${SHA_CFG}`,
  '',
  'Segments',
  'segment intro: completed, 1 attempt',
  `  attempt 1: completed, ${RUN_DIR}/${RUN_ID}-0-1`,
  '  recorded execution/segments/intro/execution-log.json',
  '  recorded media/segments/intro/screen-recording.mkv',
  '  recorded media/segments/intro/plugin-audio.wav',
  'segment detail: failed (action_failed), 1 attempt',
  `  attempt 1: failed (action_failed), ${RUN_DIR}/${RUN_ID}-1-1`,
  '',
  'Findings',
  'ERROR action_failed at /segments/1/actions/0',
  '  value: "preset.sub.heavy_mass"',
  '  allowed: a preset load that completes within 50 ms of its sample',
  '  fix: Place the load_preset in silence or earlier in the segment.',
  '  load_preset preset.sub.heavy_mass completed late; actions 1 to 3 did not run.',
  '',
  'Warnings',
  'notifications_not_suppressed (segment intro): Windows notifications are not suppressed: a toast may appear in the ' +
    'recording.',
  '',
].join('\n');

const AT = '2026-12-19T10:00:30.000Z';
const ATTEMPT = `${RUN_ID}-1-1`;

/** One event of each of the 14 types, each with the line it prints (null: not a segment-level event). */
const PROGRESS: readonly (readonly [RunEvent, string | null])[] = [
  [{ schemaVersion: 1, seq: 0, type: 'run_started', at: AT, runId: RUN_ID, mode: 'full',
    segmentIds: ['intro', 'detail'], dryRun: false, pid: 4242 }, null],
  [{ schemaVersion: 1, seq: 1, type: 'gate_passed', at: AT, runId: RUN_ID, demoSha256: SHA_DEMO,
    runConfigurationSha256: SHA_CFG, forgotten: [] }, null],
  [{ schemaVersion: 1, seq: 2, type: 'host_started', at: AT, runId: RUN_ID, hostSessionNumber: 1,
    recordDir: `${RUN_DIR}/host-1` }, null],
  [{ schemaVersion: 1, seq: 3, type: 'segment_started', at: AT, runId: RUN_ID, segmentId: 'detail', segmentIndex: 1,
    attemptId: ATTEMPT, attempt: 1 }, 'krate-demo run: segment detail started, attempt 1\n'],
  [{ schemaVersion: 1, seq: 4, type: 'entry_applied', at: AT, runId: RUN_ID, segmentId: 'detail', attemptId: ATTEMPT,
    entryStateSha256: SHA_DEMO, baselineSha256: SHA_CFG }, 'krate-demo run: segment detail entry applied\n'],
  [{ schemaVersion: 1, seq: 5, type: 'take_started', at: AT, runId: RUN_ID, attemptId: ATTEMPT, takeId: 'take-1',
    contentStartSample: 96000, sampleRate: 48000, blockSize: 256 }, null],
  [{ schemaVersion: 1, seq: 6, type: 'action_started', at: AT, runId: RUN_ID, attemptId: ATTEMPT,
    path: '/segments/1/actions/0', sample: 96000 }, null],
  [{ schemaVersion: 1, seq: 7, type: 'action_ended', at: AT, runId: RUN_ID, attemptId: ATTEMPT,
    path: '/segments/1/actions/0', status: 'ok', sample: 96000 }, null],
  [{ schemaVersion: 1, seq: 8, type: 'take_finished', at: AT, runId: RUN_ID, attemptId: ATTEMPT, outcome: 'failed',
    category: 'frames_dropped' }, null],
  [{ schemaVersion: 1, seq: 9, type: 'segment_ended', at: AT, runId: RUN_ID, segmentId: 'detail', attemptId: ATTEMPT,
    outcome: 'failed', category: 'capture_failed', reason: 'frames_dropped' },
    'krate-demo run: segment detail failed (capture_failed: frames_dropped)\n'],
  [{ schemaVersion: 1, seq: 10, type: 'retry_scheduled', at: AT, runId: RUN_ID, segmentId: 'detail', nextAttempt: 2,
    category: 'capture_failed', reason: 'frames_dropped' },
    'krate-demo run: segment detail retries as attempt 2 after capture_failed: frames_dropped\n'],
  [{ schemaVersion: 1, seq: 11, type: 'paused', at: AT, runId: RUN_ID, segmentId: 'detail', attemptId: ATTEMPT },
    'krate-demo run: paused in segment detail\n'],
  [{ schemaVersion: 1, seq: 12, type: 'continued', at: AT, runId: RUN_ID, segmentId: 'detail',
    nextAttemptId: `${RUN_ID}-1-2` }, 'krate-demo run: continued, segment detail runs again\n'],
  [{ schemaVersion: 1, seq: 13, type: 'paused', at: AT, runId: RUN_ID, segmentId: null, attemptId: null },
    'krate-demo run: paused between segments\n'],
  [{ schemaVersion: 1, seq: 14, type: 'continued', at: AT, runId: RUN_ID, segmentId: null, nextAttemptId: null },
    'krate-demo run: continued\n'],
  [{ schemaVersion: 1, seq: 15, type: 'segment_ended', at: AT, runId: RUN_ID, segmentId: 'intro', attemptId: ATTEMPT,
    outcome: 'completed', category: null, reason: null }, 'krate-demo run: segment intro completed\n'],
  [{ schemaVersion: 1, seq: 16, type: 'run_ended', at: AT, runId: RUN_ID, state: 'failed', exitCode: 4,
    category: 'capture_failed', reason: 'frames_dropped' }, null],
];

describe('the run report and the progress lines (FR-063, SC-018, SC-021)', () => {
  it('report text pinned', () => {
    // The fixture is a record the engine could write.
    expect(readRunRecord(JSON.stringify(REPORT_RECORD))).toEqual(REPORT_RECORD);
    expect(renderRunReport(REPORT_RECORD)).toBe(PINNED_REPORT);
  });

  // specs/krate-demo-phase12/spec.md FR-051: the user pastes the report back to the file's author.
  it('a finding of a failed presentation action or initial step has its action, element and error code', () => {
    const report = (finding: Partial<LoggedFinding>): string => {
      const record = { ...REPORT_RECORD, findings: [{ ruleId: 'action_failed', severity: 'error', path: '/segments/1/actions/4',
        allowed: { description: 'the action completes at run time' }, fixHint: 'Put a longer `wait` before it.',
        message: 'The highlight could not be drawn.', ...finding }] };
      return renderRunReport(readRunRecord(JSON.stringify(record)));
    };
    expect(report({ presentation: { action: 'highlight', elementId: 'filter.cutoff_control',
      errorCode: 'action_execution_failed', reason: 'paint_failed' } })).toContain([
      'ERROR action_failed at /segments/1/actions/4',
      '  value: (absent)',
      '  action: highlight',
      '  element: filter.cutoff_control',
      '  error: action_execution_failed: paint_failed',
      '  allowed: the action completes at run time',
      '  fix: Put a longer `wait` before it.',
      '  The highlight could not be drawn.',
      '',
    ].join('\n'));
    expect(report({ ruleId: 'entry_state_failed', path: '/segments/1',
      presentation: { action: 'clear_all_highlights', errorCode: 'operation_timeout' } })).toContain([
      'ERROR entry_state_failed at /segments/1',
      '  value: (absent)',
      '  action: clear_all_highlights',
      '  error: operation_timeout',
      '  allowed: the action completes at run time',
      '',
    ].join('\n'));
  });

  it('a record with no segments, findings or warnings says none', () => {
    const empty: RunRecord = { ...REPORT_RECORD, state: 'aborted', category: 'aborted', exitCode: 5, segments: [],
      findings: [], warnings: [] };
    expect(renderRunReport(empty)).toBe([
      `krate-demo run report: run ${RUN_ID} aborted (aborted), exit 5`,
      `demo.json sha256 ${SHA_DEMO}`,
      `run configuration sha256 ${SHA_CFG}`,
      '',
      'Segments: none',
      '',
      'Findings: none',
      '',
      'Warnings: none',
      '',
    ].join('\n'));
  });

  it('progress lines pinned', () => {
    const types = new Set(PROGRESS.map(([e]) => e.type));
    expect(types.size).toBe(14);
    for (const [event, line] of PROGRESS) {
      expect(parseRunEvent(JSON.stringify(event))).toEqual(event);
      expect(progressLine(event), `${event.type} #${String(event.seq)}`).toBe(line);
    }
  });
});

// ---- The dry run's text (FR-014; specs/krate-demo-phase14/spec.md FR-024) ----------------------------------------------

const OUTLINE: DryRunOutline = {
  demoSha256: SHA_DEMO,
  segments: [
    { id: 'intro', index: 0, durationMs: 8500, durationSamples: 408000, actionCount: 5,
      liveActions: [{ path: '/segments/0/actions/0', type: 'load_preset', atMs: 0 }],
      runTimeStarts: [{ path: '/segments/0/actions/3', parameter: 'sub.level', clearedBy: '/segments/0/actions/0' }],
      markers: [{ path: '/segments/0/actions/1', marker: 'mid', atMs: 2500 }],
      narration: { narrationSegmentId: 'intro_voice', voiceState: 'current', voiceSha256: SHA_CFG, voiceDurationMs: 8200,
        source: 'voice',
        holdPoints: [{ actionIndex: 1, marker: 'mid' }, { actionIndex: 2, marker: null }, { actionIndex: null, marker: null }],
        holds: [{ actionIndex: 1, holdMs: 1000 }, { actionIndex: 2, holdMs: 800 }, { actionIndex: null, holdMs: 1200 }] } },
    { id: 'detail', index: 1, durationMs: 5000, durationSamples: 240000, actionCount: 1, liveActions: [], runTimeStarts: [],
      markers: [], narration: { narrationSegmentId: 'detail_voice', voiceState: 'stale', source: 'file',
        reason: 'no_current_voice', holdPoints: [{ actionIndex: null, marker: null }], holds: [] } },
  ],
  warnings: [{ name: 'narration_does_not_fit', segmentId: 'detail', message: 'the narration needs more time' }],
};

const PINNED_OUTLINE_TEXT = [
  `krate-demo run --dry-run: demo.json sha256 ${SHA_DEMO}, 2 segments`,
  'segment intro (index 0): 8500 ms, 408000 samples, 5 actions',
  '  live load_preset at 0 ms  /segments/0/actions/0',
  '  run-time start sub.level, cleared by /segments/0/actions/0  /segments/0/actions/3',
  '  marker mid at 2500 ms  /segments/0/actions/1',
  '  narration intro_voice: voice current, timing from the voice',
  '  hold 1000 ms at marker mid  /segments/0/actions/1',
  '  hold 800 ms at the end of a wait  /segments/0/actions/2',
  '  hold 1200 ms at the end of the segment',
  'segment detail (index 1): 5000 ms, 240000 samples, 1 actions',
  '  narration detail_voice: voice stale, timing from the file (no_current_voice)',
  'warning narration_does_not_fit (segment detail): the narration needs more time',
  "The loaded plugin's facts can still move a hold.",
  '',
].join('\n');

describe('the dry-run text (FR-014, krate-demo-phase14 FR-024)', () => {
  it('dry-run text pinned', () => {
    expect(renderDryRunOutline(OUTLINE)).toBe(PINNED_OUTLINE_TEXT);
  });

  it('the hold of a narration wait is at the end of a wait (specs/krate-demo-phase22 FR-018)', () => {
    const [planned] = planLiveHolds([{ id: 'detail', startTimeMs: 0, contentMs: 8000,
      holdPoints: [{ actionIndex: 1, marker: null }, { actionIndex: 4, marker: 'heard' }, { actionIndex: null, marker: null }],
      narrationWait: { actionIndex: 1, endMs: 5000, isLastAction: false } }],
    new Map([['detail', { narrationSegmentId: 'detail_voice', demoSegmentId: 'detail', state: 'current', sha256: SHA_CFG,
      durationMs: 9000 }]]));
    const detail = OUTLINE.segments[1];
    if (planned === undefined || detail === undefined) throw new Error('unreachable: both are written out above');
    const text = renderDryRunOutline({ ...OUTLINE, segments: [{ ...detail, narration: planned.timing }] });
    expect(text.split('\n').filter((line) => line.startsWith('  hold ')))
      .toEqual(['  hold 4300 ms at the end of a wait  /segments/1/actions/1']);
  });
});

// ---- The stdin line handler and the seams (FR-073, PD13) -----------------------------------------------------------

describe('stdin lines and signals (FR-073)', () => {
  const engineSpy = (): { calls: string[]; engine: { pause(): void; continue(): void; abort(reason: string): void } } => {
    const calls: string[] = [];
    return {
      calls,
      engine: {
        pause: () => calls.push('pause'),
        continue: () => calls.push('continue'),
        abort: (reason) => calls.push(`abort: ${reason}`),
      },
    };
  };

  it('unknown stdin line text', () => {
    const { calls, engine } = engineSpy();
    const err: string[] = [];
    handleStdinLine('foo', engine, (t) => err.push(t));
    expect(err).toEqual(["krate-demo run: ignored stdin line 'foo' (pause, continue, abort)\n"]);
    expect(calls).toEqual([]);
  });

  it('pause, continue and abort, trimmed and case-sensitive', () => {
    const { calls, engine } = engineSpy();
    const err: string[] = [];
    for (const line of ['pause', '  continue\t', 'abort', 'Pause', 'pause now']) handleStdinLine(line, engine, (t) => err.push(t));
    expect(calls).toEqual(['pause', 'continue', 'abort: stdin abort']);
    expect(err).toEqual([
      "krate-demo run: ignored stdin line 'Pause' (pause, continue, abort)\n",
      "krate-demo run: ignored stdin line 'pause now' (pause, continue, abort)\n",
    ]);
  });

  it('readlineLines queues lines written before iteration, splits CRLF and ends with the input', async () => {
    const input = new PassThrough();
    const lines = readlineLines(input);
    input.write('pause\r\ncontinue\n');
    input.end('abort');
    await new Promise((resolve) => setImmediate(resolve));
    const got: string[] = [];
    for await (const line of lines) got.push(line);
    expect(got).toEqual(['pause', 'continue', 'abort']);
  });

  it('readlineLines close() ends a pending iteration', async () => {
    const input = new PassThrough();
    const lines = readlineLines(input);
    const iterator = lines[Symbol.asyncIterator]();
    input.write('pause\n');
    expect(await iterator.next()).toEqual({ done: false, value: 'pause' });
    const pending = iterator.next();
    lines.close();
    expect(await pending).toEqual({ done: true, value: undefined });
  });

  it('processSignals binds and unbinds process listeners', () => {
    const handler = (): void => undefined;
    for (const name of ['SIGINT', 'SIGBREAK'] as const) {
      const before = process.listenerCount(name);
      processSignals.on(name, handler);
      expect(process.listenerCount(name)).toBe(before + 1);
      processSignals.off(name, handler);
      expect(process.listenerCount(name)).toBe(before);
    }
  });
});
