// The jobs module (specs/krate-demo-phase10/tasks.md T031; plan section 3.3, PD6, PD11; spec DS10, FR-053 to FR-057,
// FR-069): the project lock and its liveness probe, the run record and the run event log of one run, and stale-lock
// recovery. Module level only: SC-011's lock cases and SC-018's "every events line validates" and "listener order
// equals the file lines". Every file lives under the test's temporary directory.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it, vi } from 'vitest';

import type { Clock } from '../../src/host/clock.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { type EngineFs, nodeEngineFs } from '../../src/engine/fs.ts';
import {
  attemptIdOf, LOCK_FILE, lockHeldLine, newRunId, parseRunEvent, processPidProbe, readLockState, readRunRecord,
  recoverStale, removeLock, RunJournal, takeLock,
  type Listeners, type LockState, type PidProbe, type RunEvent, type RunEventInput, type RunLock, type RunRecord,
  type RunRecordDraft,
} from '../../src/engine/jobs.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const RUN_ID = '20261219T100000Z-a1b2';
const OTHER_RUN_ID = '20261219T110000Z-c3d4';
const SHA_A = 'a'.repeat(64);
const SHA_B = 'b'.repeat(64);

/** The capture take id pattern (`src/capture/controller.ts:54`, `TAKE_ID`, not exported). */
const TAKE_ID = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;

function lockOf(runId = RUN_ID, pid = 4242): RunLock {
  return { schemaVersion: 1, runId, pid, startedAt: '2026-12-19T10:00:00.000Z',
    commandLine: ['krate-demo', 'run', 'C:/demo/project'] };
}

const alive: PidProbe = () => 'alive';
const gone: PidProbe = () => 'gone';

/** A clock whose `now()` the test moves; the timer members are never used by the jobs module. */
function fakeClock(): Clock & { advance: (ms: number) => void } {
  let t = 0;
  return {
    now: () => t,
    advance: (ms) => {
      t += ms;
    },
    setTimeout: () => undefined,
    clearTimeout: () => undefined,
    setInterval: () => undefined,
    clearInterval: () => undefined,
  };
}

function noListeners(): Listeners {
  return { listeners: new Set(), onError: () => undefined };
}

function errnoError(code: string): Error {
  return Object.assign(new Error(`${code}: simulated`), { code });
}

function engineErrorOf(fn: () => unknown): EngineError {
  try {
    fn();
  } catch (error) {
    if (error instanceof EngineError) return error;
    throw error;
  }
  throw new Error('expected an EngineError');
}

function fileLines(p: string): string[] {
  return fs.readFileSync(p, 'utf8').split('\n').filter((l) => l !== '');
}

/** A schema-valid record of a run that was mid-segment when its process died. */
function runningRecord(runId: string): RunRecord {
  const dir = `execution/runs/${runId}`;
  return {
    schemaVersion: 1, runId, pid: 4242, mode: 'full', segmentIds: ['intro', 'outro'],
    commandLine: ['krate-demo', 'run', 'C:/demo/project'],
    state: 'running', category: null, reason: null,
    startedAt: '2026-12-19T10:00:00.000Z', endedAt: null,
    demoSha256: SHA_A, runConfigurationSha256: SHA_B,
    segments: [
      { id: 'intro', index: 0, outcome: 'running', category: null, reason: null, attempts: [
        { attemptId: attemptIdOf(runId, 0, 1), attempt: 1, dir: `${dir}/${attemptIdOf(runId, 0, 1)}`,
          outcome: 'failed', category: 'capture_failed', reason: 'frames_dropped', countsAsRetry: true,
          hostSessionNumber: 1, logPath: null },
        { attemptId: attemptIdOf(runId, 0, 2), attempt: 2, dir: `${dir}/${attemptIdOf(runId, 0, 2)}`,
          outcome: 'running', category: null, reason: null, countsAsRetry: false, hostSessionNumber: 1,
          logPath: null },
      ] },
      { id: 'outro', index: 1, outcome: 'pending', category: null, reason: null, attempts: [] },
    ],
    hostSessions: [{ number: 1, recordDir: `${dir}/host-1`, endedAt: null, record: null }],
    forgotten: [], findings: [], warnings: [], exitCode: null,
  };
}

/** Fills a fresh journal's first draft into a valid running record. */
function fillRecord(draft: RunRecordDraft): void {
  draft.mode = 'full';
  draft.segmentIds = ['intro'];
  draft.commandLine = ['krate-demo', 'run', 'C:/demo/project'];
  draft.demoSha256 = SHA_A;
  draft.runConfigurationSha256 = SHA_B;
  draft.segments = [{ id: 'intro', index: 0, outcome: 'pending', category: null, reason: null, attempts: [] }];
}

/** One event of each shape the run loop emits for one segment, in its order. */
const SEGMENT_EVENTS: readonly RunEventInput[] = [
  { type: 'run_started', mode: 'full', segmentIds: ['intro'], dryRun: false, pid: 4242 },
  { type: 'gate_passed', demoSha256: SHA_A, runConfigurationSha256: SHA_B,
    forgotten: [{ kind: 'element-areas', key: 'old' }, { kind: 'execution-log', key: 'old' }] },
  { type: 'host_started', hostSessionNumber: 1, recordDir: `execution/runs/${RUN_ID}/host-1` },
  { type: 'segment_started', segmentId: 'intro', segmentIndex: 0, attemptId: `${RUN_ID}-0-1`, attempt: 1 },
  { type: 'entry_applied', segmentId: 'intro', attemptId: `${RUN_ID}-0-1`, entryStateSha256: SHA_A,
    baselineSha256: SHA_B },
  { type: 'take_started', attemptId: `${RUN_ID}-0-1`, takeId: `${RUN_ID}-0-1`, contentStartSample: 4800,
    sampleRate: 48000, blockSize: 256 },
  { type: 'action_started', attemptId: `${RUN_ID}-0-1`, path: '/segments/0/actions/0', sample: 4800 },
  { type: 'action_ended', attemptId: `${RUN_ID}-0-1`, path: '/segments/0/actions/0', status: 'ok', sample: 9600 },
  { type: 'take_finished', attemptId: `${RUN_ID}-0-1`, outcome: 'failed', category: 'frames_dropped' },
  { type: 'segment_ended', segmentId: 'intro', attemptId: `${RUN_ID}-0-1`, outcome: 'failed',
    category: 'capture_failed', reason: 'frames_dropped' },
  { type: 'retry_scheduled', segmentId: 'intro', nextAttempt: 2, category: 'capture_failed',
    reason: 'frames_dropped' },
  { type: 'paused', segmentId: 'intro', attemptId: `${RUN_ID}-0-1` },
  { type: 'continued', segmentId: 'intro', nextAttemptId: `${RUN_ID}-0-2` },
  { type: 'run_ended', state: 'failed', exitCode: 4, category: 'capture_failed', reason: 'frames_dropped' },
];

afterEach(() => {
  vi.restoreAllMocks();
  vi.useRealTimers();
});

describe('T031: the lock (SC-011 module cases, FR-053, FR-056, PD11)', () => {
  const temp = useTempDir('krate-demo-p10-jobs-');
  const lockPath = (): string => path.join(temp.path, 'execution', 'run.lock');

  it('LOCK_FILE is execution/run.lock', () => {
    expect(LOCK_FILE).toBe('execution/run.lock');
  });

  it('readLockState is none without a lock file', async () => {
    expect(await readLockState(temp.path, nodeEngineFs, alive)).toEqual({ kind: 'none' });
  });

  it('readLockState is live when the probe answers alive', async () => {
    expect(await takeLock(temp.path, lockOf(), nodeEngineFs)).toBe('taken');
    const probed: number[] = [];
    const state = await readLockState(temp.path, nodeEngineFs, (pid) => {
      probed.push(pid);
      return 'alive';
    });
    expect(state).toEqual({ kind: 'live', lock: lockOf(), path: lockPath() });
    expect(probed).toEqual([4242]);
  });

  it('stale lock is recovered: readLockState is stale when the probe answers gone (ESRCH)', async () => {
    await takeLock(temp.path, lockOf(), nodeEngineFs);
    expect(await readLockState(temp.path, nodeEngineFs, gone)).toEqual({ kind: 'stale', lock: lockOf(),
      path: lockPath() });
  });

  it('EPERM counts as live: processPidProbe maps process.kill(pid, 0) EPERM to alive, ESRCH to gone', () => {
    const kill = vi.spyOn(process, 'kill');
    kill.mockImplementation(() => {
      throw errnoError('EPERM');
    });
    expect(processPidProbe(4242)).toBe('alive');
    expect(kill).toHaveBeenLastCalledWith(4242, 0);

    kill.mockImplementation(() => {
      throw errnoError('ESRCH');
    });
    expect(processPidProbe(4243)).toBe('gone');
    expect(kill).toHaveBeenLastCalledWith(4243, 0);

    kill.mockImplementation(() => true);
    expect(processPidProbe(4244)).toBe('alive');
  });

  it('EPERM counts as live: a lock whose pid answers EPERM reads live', async () => {
    await takeLock(temp.path, lockOf(), nodeEngineFs);
    vi.spyOn(process, 'kill').mockImplementation(() => {
      throw errnoError('EPERM');
    });
    expect((await readLockState(temp.path)).kind).toBe('live');
  });

  it('readLockState is unreadable for a non-JSON lock', async () => {
    fs.mkdirSync(path.dirname(lockPath()), { recursive: true });
    fs.writeFileSync(lockPath(), 'not json');
    const state = await readLockState(temp.path, nodeEngineFs, alive);
    expect(state.kind).toBe('unreadable');
    expect(state).toMatchObject({ path: lockPath() });
  });

  it('readLockState is unreadable for schemaVersion 2, named before the schema', async () => {
    fs.mkdirSync(path.dirname(lockPath()), { recursive: true });
    fs.writeFileSync(lockPath(), JSON.stringify({ schemaVersion: 2, anything: true }));
    const state = await readLockState(temp.path, nodeEngineFs, alive);
    if (state.kind !== 'unreadable') throw new Error(`expected unreadable, got ${state.kind}`);
    expect(state.message).toBe('run.lock: schemaVersion 2, this build reads 1');
  });

  it('readLockState is unreadable for a lock that fails its schema', async () => {
    fs.mkdirSync(path.dirname(lockPath()), { recursive: true });
    fs.writeFileSync(lockPath(), JSON.stringify({ ...lockOf(), pid: 0 }));
    const state = await readLockState(temp.path, nodeEngineFs, alive);
    if (state.kind !== 'unreadable') throw new Error(`expected unreadable, got ${state.kind}`);
    expect(state.message).toContain('/pid');
  });

  it('reused pid counts as live and names the delete command', async () => {
    // The probe answers alive for a pid that now belongs to an unrelated process: no run directory exists for it.
    await takeLock(temp.path, lockOf(), nodeEngineFs);
    expect(fs.existsSync(path.join(temp.path, 'execution', 'runs'))).toBe(false);
    const state = await readLockState(temp.path, nodeEngineFs, alive);
    if (state.kind !== 'live') throw new Error(`expected live, got ${state.kind}`);
    const p = lockPath();
    expect(lockHeldLine('run', state)).toBe(
      `krate-demo run: precondition_failed: lock_held: ${p} is held by run ${RUN_ID}, pid 4242, started ` +
      `2026-12-19T10:00:00.000Z. If no krate-demo run with pid 4242 is running, delete the lock: del "${p}"`);
    expect(lockHeldLine('validate', state)).toMatch(/^krate-demo validate: precondition_failed: lock_held: /);
  });

  it('lockHeldLine names the path and the delete command for an unreadable lock', () => {
    const s: Extract<LockState, { kind: 'unreadable' }> = { kind: 'unreadable', path: 'C:\\p\\execution\\run.lock',
      message: 'run.lock: schemaVersion 2, this build reads 1' };
    expect(lockHeldLine('metadata', s)).toBe(
      'krate-demo metadata: precondition_failed: lock_held: C:\\p\\execution\\run.lock cannot be read ' +
      '(run.lock: schemaVersion 2, this build reads 1). If no krate-demo run is running, delete the lock: ' +
      'del "C:\\p\\execution\\run.lock"');
  });

  it("takeLock is 'taken', then 'exists' on a second call (flag wx), and the first lock stays", async () => {
    const flags: unknown[] = [];
    const spy: EngineFs = { ...nodeEngineFs, writeFile: (p, data, opts) => {
      flags.push(opts?.flag);
      return nodeEngineFs.writeFile(p, data, opts);
    } };
    expect(await takeLock(temp.path, lockOf(), spy)).toBe('taken');
    expect(await takeLock(temp.path, lockOf(OTHER_RUN_ID, 99), spy)).toBe('exists');
    expect(flags).toEqual(['wx', 'wx']);
    expect(JSON.parse(fs.readFileSync(lockPath(), 'utf8'))).toEqual(lockOf());
  });

  it('takeLock refuses a lock that fails its schema and writes nothing', async () => {
    const error: unknown = await takeLock(temp.path, { ...lockOf(), runId: 'bad' }, nodeEngineFs)
      .catch((e: unknown) => e);
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect(fs.existsSync(lockPath())).toBe(false);
  });

  it('removeLock removes only a lock with its own runId', async () => {
    await removeLock(temp.path, RUN_ID, nodeEngineFs);  // no lock: nothing to do
    await takeLock(temp.path, lockOf(), nodeEngineFs);
    await removeLock(temp.path, OTHER_RUN_ID, nodeEngineFs);
    expect(fs.existsSync(lockPath())).toBe(true);
    await removeLock(temp.path, RUN_ID, nodeEngineFs);
    expect(fs.existsSync(lockPath())).toBe(false);
  });

  it('removeLock leaves an unreadable lock in place', async () => {
    fs.mkdirSync(path.dirname(lockPath()), { recursive: true });
    fs.writeFileSync(lockPath(), 'not json');
    await removeLock(temp.path, RUN_ID, nodeEngineFs);
    expect(fs.readFileSync(lockPath(), 'utf8')).toBe('not json');
  });
});

describe('T031: stale-lock recovery (FR-056, SC-011 "stale lock is recovered")', () => {
  const temp = useTempDir('krate-demo-p10-jobs-');
  const runDir = (): string => path.join(temp.path, 'execution', 'runs', RUN_ID);

  async function staleState(): Promise<Extract<LockState, { kind: 'stale' }>> {
    await takeLock(temp.path, lockOf(), nodeEngineFs);
    const s = await readLockState(temp.path, nodeEngineFs, gone);
    if (s.kind !== 'stale') throw new Error(`expected stale, got ${s.kind}`);
    return s;
  }

  it('marks the old run interrupted, appends run_ended, then removes the lock', async () => {
    vi.useFakeTimers({ toFake: ['Date'], now: new Date('2026-12-19T12:00:00.000Z') });
    const s = await staleState();
    fs.mkdirSync(runDir(), { recursive: true });
    const before = runningRecord(RUN_ID);
    fs.writeFileSync(path.join(runDir(), 'run-record.json'), `${JSON.stringify(before, null, 2)}\n`);
    const earlier = [
      { schemaVersion: 1, seq: 0, type: 'run_started', at: '2026-12-19T10:00:00.000Z', runId: RUN_ID, mode: 'full',
        segmentIds: ['intro', 'outro'], dryRun: false, pid: 4242 },
      { schemaVersion: 1, seq: 1, type: 'segment_started', at: '2026-12-19T10:00:01.000Z', runId: RUN_ID,
        segmentId: 'intro', segmentIndex: 0, attemptId: attemptIdOf(RUN_ID, 0, 2), attempt: 2 },
    ];
    fs.writeFileSync(path.join(runDir(), 'run-events.jsonl'), earlier.map((e) => `${JSON.stringify(e)}\n`).join(''));

    const warning = await recoverStale(temp.path, s, nodeEngineFs, fakeClock());

    expect(warning).toBeNull();
    const after = readRunRecord(fs.readFileSync(path.join(runDir(), 'run-record.json'), 'utf8'));
    expect(after.state).toBe('interrupted');
    expect(after.category).toBe('interrupted');
    expect(after.reason).toBeNull();
    expect(after.endedAt).toBe('2026-12-19T12:00:00.000Z');
    expect(after.exitCode).toBeNull();
    const intro = after.segments[0];
    expect(intro?.outcome).toBe('interrupted');
    expect(intro?.attempts.map((a) => a.outcome)).toEqual(['failed', 'interrupted']);
    expect(after.segments[1]).toEqual(before.segments[1]);
    expect(after.hostSessions).toEqual(before.hostSessions);

    const lines = fileLines(path.join(runDir(), 'run-events.jsonl'));
    expect(lines).toHaveLength(3);
    const ended = parseRunEvent(lines[2] ?? '');
    expect(ended).toEqual({ schemaVersion: 1, seq: 2, type: 'run_ended', at: '2026-12-19T12:00:00.000Z',
      runId: RUN_ID, state: 'interrupted', exitCode: null, category: 'interrupted', reason: null });
    expect(fs.existsSync(s.path)).toBe(false);
    expect(fs.readdirSync(runDir()).filter((f) => f.endsWith('.tmp'))).toEqual([]);
  });

  it('a torn last events line does not swallow the appended run_ended', async () => {
    const s = await staleState();
    fs.mkdirSync(runDir(), { recursive: true });
    fs.writeFileSync(path.join(runDir(), 'run-record.json'), JSON.stringify(runningRecord(RUN_ID)));
    const first = { schemaVersion: 1, seq: 0, type: 'run_started', at: '2026-12-19T10:00:00.000Z', runId: RUN_ID,
      mode: 'full', segmentIds: ['intro'], dryRun: false, pid: 4242 };
    fs.writeFileSync(path.join(runDir(), 'run-events.jsonl'), `${JSON.stringify(first)}\n{"schemaVersion":1,"se`);

    await recoverStale(temp.path, s, nodeEngineFs, fakeClock());

    const lines = fileLines(path.join(runDir(), 'run-events.jsonl'));
    const last = parseRunEvent(lines[lines.length - 1] ?? '');
    expect(last).toMatchObject({ type: 'run_ended', seq: 1, state: 'interrupted' });
  });

  it('a stale lock without a readable record is recovered and returns recovered_lock_without_record', async () => {
    const s = await staleState();
    const warning = await recoverStale(temp.path, s, nodeEngineFs, fakeClock());
    expect(warning).toMatchObject({ name: 'recovered_lock_without_record', segmentId: null });
    expect(warning?.message).toContain(RUN_ID);
    expect(fs.existsSync(s.path)).toBe(false);
    expect(fs.existsSync(runDir())).toBe(false);
  });

  it('an unreadable record (schemaVersion 2) is not an error either', async () => {
    const s = await staleState();
    fs.mkdirSync(runDir(), { recursive: true });
    fs.writeFileSync(path.join(runDir(), 'run-record.json'), JSON.stringify({ schemaVersion: 2 }));
    const warning = await recoverStale(temp.path, s, nodeEngineFs, fakeClock());
    expect(warning?.name).toBe('recovered_lock_without_record');
    expect(warning?.message).toContain('schemaVersion 2');
    expect(fs.readFileSync(path.join(runDir(), 'run-record.json'), 'utf8')).toBe('{"schemaVersion":2}');
    expect(fs.existsSync(s.path)).toBe(false);
  });
});

describe('T031: the run journal (FR-054, FR-057, SC-018 module cases)', () => {
  const temp = useTempDir('krate-demo-p10-jobs-');
  const runDir = (): string => path.join(temp.path, 'execution', 'runs', RUN_ID);
  const eventsPath = (): string => path.join(runDir(), 'run-events.jsonl');

  it('recordPath is execution/runs/<runId>/run-record.json', () => {
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), noListeners());
    expect(j.recordPath).toBe(path.join(runDir(), 'run-record.json'));
  });

  it('every events line validates: one line per event, consecutive seq, each parses with parseRunEvent', async () => {
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), noListeners());
    for (const e of SEGMENT_EVENTS) j.emit(e);
    await j.flush();
    const lines = fileLines(eventsPath());
    expect(lines).toHaveLength(SEGMENT_EVENTS.length);
    const parsed = lines.map(parseRunEvent);
    expect(parsed.map((e) => e.seq)).toEqual(SEGMENT_EVENTS.map((_, i) => i));
    expect(parsed.map((e) => e.type)).toEqual(SEGMENT_EVENTS.map((e) => e.type));
    for (const e of parsed) {
      expect(e.runId).toBe(RUN_ID);
      expect(e.schemaVersion).toBe(1);
    }
    expect(fs.readFileSync(eventsPath(), 'utf8').endsWith('\n')).toBe(true);
  });

  it('listener order equals the file lines: delivered synchronously, in emit order, before the append', async () => {
    const received: RunEvent[] = [];
    const order: string[] = [];
    const listeners: Listeners = {
      listeners: new Set([
        (e: RunEvent) => {
          received.push(e);
          order.push(`a${String(e.seq)}`);
        },
        (e: RunEvent) => {
          order.push(`b${String(e.seq)}`);
        },
      ]),
      onError: () => undefined,
    };
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), listeners);
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    expect(received).toHaveLength(1);  // synchronous delivery
    for (const e of SEGMENT_EVENTS.slice(1)) j.emit(e);
    await j.flush();
    expect(order.slice(0, 4)).toEqual(['a0', 'b0', 'a1', 'b1']);
    expect(received).toEqual(fileLines(eventsPath()).map(parseRunEvent));
  });

  it('a listener that throws is reported through onError and the next listener still runs', async () => {
    const errors: string[] = [];
    const second: number[] = [];
    const listeners: Listeners = {
      listeners: new Set([
        () => {
          throw new Error('listener broke');
        },
        (e: RunEvent) => {
          second.push(e.seq);
        },
      ]),
      onError: (m) => {
        errors.push(m);
      },
    };
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), listeners);
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    j.emit(SEGMENT_EVENTS[1] as RunEventInput);
    await j.flush();
    expect(second).toEqual([0, 1]);
    expect(errors).toHaveLength(2);
    expect(errors[0]).toContain('listener broke');
    expect(fileLines(eventsPath())).toHaveLength(2);
  });

  it('a listener that mutates its event does not change the line written', async () => {
    const listeners: Listeners = {
      listeners: new Set([(e: RunEvent) => {
        (e as { seq: number }).seq = 99;
      }]),
      onError: () => undefined,
    };
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), listeners);
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    await j.flush();
    expect(parseRunEvent(fileLines(eventsPath())[0] ?? '').seq).toBe(0);
  });

  it('emit refuses an event that fails its schema (invariant), writes nothing and keeps seq', async () => {
    const received: RunEvent[] = [];
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(),
      { listeners: new Set([(e: RunEvent) => received.push(e)]), onError: () => undefined });
    const bad = { type: 'segment_started', segmentId: 'Not An Id', segmentIndex: 0, attemptId: `${RUN_ID}-0-1`,
      attempt: 1 } as const;
    const error = engineErrorOf(() => {
      j.emit(bad);
    });
    expect(error.name_).toBe('invariant');
    expect(error.message).toContain('/segmentId');
    expect(received).toEqual([]);
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    await j.flush();
    const lines = fileLines(eventsPath());
    expect(lines).toHaveLength(1);
    expect(parseRunEvent(lines[0] ?? '').seq).toBe(0);
  });

  it("each event's at is the wall time on the journal's clock", async () => {
    vi.useFakeTimers({ toFake: ['Date'], now: new Date('2026-12-19T12:00:00.000Z') });
    const clock = fakeClock();
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, clock, noListeners());
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    clock.advance(1500);
    j.emit(SEGMENT_EVENTS[1] as RunEventInput);
    await j.flush();
    expect(fileLines(eventsPath()).map((l) => parseRunEvent(l).at))
      .toEqual(['2026-12-19T12:00:00.000Z', '2026-12-19T12:00:01.500Z']);
  });

  it('appends stay in emit order when the fs settles out of order (one promise chain)', async () => {
    let call = 0;
    const slow: EngineFs = { ...nodeEngineFs, appendFile: async (p, data) => {
      call += 1;
      await new Promise((r) => setTimeout(r, Math.max(0, 20 - call * 4)));
      await nodeEngineFs.appendFile(p, data);
    } };
    const j = new RunJournal(temp.path, RUN_ID, slow, fakeClock(), noListeners());
    for (const e of SEGMENT_EVENTS.slice(0, 6)) j.emit(e);
    await j.flush();
    expect(fileLines(eventsPath()).map((l) => parseRunEvent(l).seq)).toEqual([0, 1, 2, 3, 4, 5]);
  });

  it('update rewrites run-record.json atomically through a temporary file and a rename', async () => {
    const renamed: string[] = [];
    const directWrites: string[] = [];
    const spy: EngineFs = {
      ...nodeEngineFs,
      writeFile: (p, data, opts) => {
        directWrites.push(p);
        return nodeEngineFs.writeFile(p, data, opts);
      },
      rename: (from, to) => {
        renamed.push(to);
        return nodeEngineFs.rename(from, to);
      },
    };
    const j = new RunJournal(temp.path, RUN_ID, spy, fakeClock(), noListeners());
    await j.update(fillRecord);
    await j.update((d) => {
      d.state = 'completed';
      d.exitCode = 0;
    });
    expect(renamed).toEqual([j.recordPath, j.recordPath]);
    expect(directWrites).not.toContain(j.recordPath);
    const text = fs.readFileSync(j.recordPath, 'utf8');
    expect(text.endsWith('}\n')).toBe(true);
    const r = readRunRecord(text);
    expect(r).toMatchObject({ schemaVersion: 1, runId: RUN_ID, pid: process.pid, state: 'completed', exitCode: 0,
      demoSha256: SHA_A, segmentIds: ['intro'] });
    expect(fs.readdirSync(runDir()).filter((f) => f.endsWith('.tmp'))).toEqual([]);
  });

  it('update refuses a draft that fails the schema (invariant) and leaves the file and the record unchanged',
    async () => {
      const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), noListeners());
      await j.update(fillRecord);
      const before = fs.readFileSync(j.recordPath, 'utf8');
      const error: unknown = await j.update((d) => {
        d.demoSha256 = 'not a hash';
      }).catch((e: unknown) => e);
      expect(error).toBeInstanceOf(EngineError);
      expect((error as EngineError).name_).toBe('invariant');
      expect((error as EngineError).message).toContain('/demoSha256');
      await j.flush();
      expect(fs.readFileSync(j.recordPath, 'utf8')).toBe(before);
      await j.update((d) => {
        d.state = 'paused';
      });
      expect(readRunRecord(fs.readFileSync(j.recordPath, 'utf8'))).toMatchObject({ demoSha256: SHA_A,
        state: 'paused' });
    });

  it('the first update refuses a draft the change left incomplete', async () => {
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), noListeners());
    const error: unknown = await j.update(() => undefined).catch((e: unknown) => e);
    expect((error as EngineError).name_).toBe('invariant');
    expect(fs.existsSync(j.recordPath)).toBe(false);
  });

  it('flush resolves after every queued write', async () => {
    const j = new RunJournal(temp.path, RUN_ID, nodeEngineFs, fakeClock(), noListeners());
    const pending = j.update(fillRecord);
    for (const e of SEGMENT_EVENTS) j.emit(e);
    const second = j.update((d) => {
      d.state = 'failed';
      d.exitCode = 4;
      d.category = 'capture_failed';
      d.reason = 'frames_dropped';
    });
    await j.flush();
    expect(fileLines(eventsPath())).toHaveLength(SEGMENT_EVENTS.length);
    expect(readRunRecord(fs.readFileSync(j.recordPath, 'utf8')).state).toBe('failed');
    await pending;
    await second;
  });

  it('flush rejects when a queued append failed', async () => {
    const failing: EngineFs = { ...nodeEngineFs, appendFile: () => Promise.reject(errnoError('ENOSPC')) };
    const j = new RunJournal(temp.path, RUN_ID, failing, fakeClock(), noListeners());
    j.emit(SEGMENT_EVENTS[0] as RunEventInput);
    await expect(j.flush()).rejects.toThrow('ENOSPC');
  });
});

describe('T031: the readers check the version first (FR-069)', () => {
  it('readRunRecord accepts a valid record and refuses schemaVersion 2 by name before the schema', () => {
    const r = runningRecord(RUN_ID);
    expect(readRunRecord(JSON.stringify(r))).toEqual(r);
    const e = engineErrorOf(() => readRunRecord(JSON.stringify({ schemaVersion: 2 })));
    expect(e.name_).toBe('invariant');
    expect(e.message).toBe('run-record.json: schemaVersion 2, this build reads 1');
    expect(engineErrorOf(() => readRunRecord(JSON.stringify({ ...r, state: 'bogus' }))).message)
      .toContain('/state');
    expect(engineErrorOf(() => readRunRecord('{')).name_).toBe('invariant');
  });

  it('parseRunEvent refuses schemaVersion 2 by name before the schema', () => {
    const e = engineErrorOf(() => parseRunEvent(JSON.stringify({ schemaVersion: 2, type: 'nonsense' })));
    expect(e.name_).toBe('invariant');
    expect(e.message).toBe('run-events.jsonl: schemaVersion 2, this build reads 1');
    expect(engineErrorOf(() => parseRunEvent(JSON.stringify({ schemaVersion: 1, type: 'nonsense' }))).name_)
      .toBe('invariant');
  });
});

describe('T031: run and attempt ids (PD6)', () => {
  it('newRunId is <yyyymmddThhmmssZ>-<4 hex> in UTC', () => {
    const id = newRunId(new Date('2026-12-19T12:34:56.789Z'));
    expect(id).toMatch(/^[0-9]{8}T[0-9]{6}Z-[0-9a-f]{4}$/);
    expect(id.startsWith('20261219T123456Z-')).toBe(true);
    expect(newRunId(new Date('2027-01-02T03:04:05.000Z')).startsWith('20270102T030405Z-')).toBe(true);
  });

  it('attemptIdOf gives <runId>-<segIndex>-<attempt>, 27 characters at most, a valid capture take id', () => {
    const id = attemptIdOf('20261219T120000Z-ab12', 99, 99);
    expect(id).toBe('20261219T120000Z-ab12-99-99');
    expect(id).toHaveLength(27);
    expect(id).toMatch(TAKE_ID);
    expect(attemptIdOf(RUN_ID, 0, 1)).toBe(`${RUN_ID}-0-1`);
  });
});
