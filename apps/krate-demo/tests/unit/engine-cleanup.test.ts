// The attempt cleanup at the module level (specs/krate-demo-phase10/spec.md FR-042, FR-043, FR-050's first clause,
// FR-051; plan section 3.8, PD18; tasks.md T033 and correction 15). Every case runs on a `RunContext` from
// `makeRunContext` (tests/helpers/engine-run-context.ts): the fake engine host (T018), the scripted capture (T019) and
// vitest fake timers. Order is read from the fake's `received[]` (every request the session got, in order); the
// FR-043 invariant is checked on every result `cleanupAttempt` returns. The presentation reset between the loop's stop and
// the editor's close is specs/krate-demo-phase12/spec.md FR-048 (plan section 3.13; its tasks.md T070).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import type { TakeStarted } from '../../src/capture/types.ts';
import { cleanupAttempt, fireClearAndPanic, resetPresentation } from '../../src/engine/cleanup.ts';
import type {
  CleanupRecord, CleanupStepName, CleanupStepResult, TakeHandle, TakePresentation,
} from '../../src/engine/cleanup.ts';
import type { CompiledMidi } from '../../src/engine/compile.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext, SessionHandle } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { PresentationSchemaDocument, PresentationStateDocument } from '../../src/host/presentation-types.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import { readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, openTestSession, prepareTestRun } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import { FAKE_CRASH_EXIT_CODE } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHostOptions, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentationOptions } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-cleanup-');

const GAIN = 'global.output_gain';
const WALL_TIME = /^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}Z$/;
const STEPS: readonly CleanupStepName[] = ['scheduleCleared', 'notesReleased', 'captureStopped', 'processStopped',
  'editorClosed', 'stateReset'];
const IN_PROGRESS = ['starting', 'recording', 'finishing'];

// ---- Settling the event loop on the fake clock ---------------------------------------------------------------------

async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

async function advance(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await flush();
}

type Settled<T> = { ok: true; value: T } | { ok: false; error: unknown };

function watch<T>(promise: Promise<T>): { settled: Settled<T> | undefined } {
  const box: { settled: Settled<T> | undefined } = { settled: undefined };
  promise.then((value) => {
    box.settled = { ok: true, value };
  }, (error: unknown) => {
    box.settled = { ok: false, error };
  });
  return box;
}

/** Runs `promise` to settlement, moving the fake clock 10 ms at a time; real time is only a 10 s safety limit. */
async function run<T>(promise: Promise<T>): Promise<T> {
  const box = watch(promise);
  const deadline = Date.now() + 10_000;
  while (box.settled === undefined) {
    if (Date.now() > deadline) throw new Error('gave up driving the call (it never settled)');
    await vi.advanceTimersByTimeAsync(10);
    await flush(2);
  }
  if (!box.settled.ok) throw box.settled.error;
  return box.settled.value;
}

// ---- The harness ---------------------------------------------------------------------------------------------------

let live: TestRunContext | undefined;

async function context(host: FakeEngineHostOptions = {}): Promise<{ rc: TestRunContext; session: SessionHandle;
  fake: FakeEngineSession }> {
  const rc = await makeRunContext(temp.path, { host });
  live = rc;
  const session = await run(openTestSession(rc));
  const fake = rc.host.sessions[0];
  if (fake === undefined) throw new Error('no fake session');
  return { rc, session, fake };
}

/** Starts a scripted take on the session (its loop running), as `runAttempt` step 8 does. */
async function startTake(rc: TestRunContext, session: SessionHandle, takeId: string): Promise<TakeStarted> {
  const dir = path.join(rc.ctx.projectDir, 'execution', 'segments', 'test', 'attempts', takeId);
  fs.mkdirSync(dir, { recursive: true });
  return run(rc.capture.start({
    takeId, host: session.host, editorTitle: `Krate Demo ${takeId}`,
    process: { ...rc.ctx.cfg.process, pacing: 'realtime' }, env: rc.ctx.request.env,
    paths: { video: path.join(dir, 'screen-recording.mkv'), wav: path.join(dir, 'plugin-audio.wav'),
      record: path.join(dir, 'capture-record.json'), log: path.join(dir, 'capture-log.jsonl') },
    configuration: rc.ctx.cfg.capture,
  }));
}

/** A take mid-way: editor open, a note sounding, a parameter moved off its baseline value. */
async function midTake(rc: TestRunContext, session: SessionHandle, fake: FakeEngineSession): Promise<void> {
  await run(session.host.presentation.openEditor('Krate Demo mid-take'));
  const started = await startTake(rc, session, 'mid-take');
  await run(session.host.uploadSchedule([{ kind: 'note', atMs: 0, note: 36, velocity: 100, durationMs: 20_000 },
    { kind: 'note', atMs: 0, note: 43, velocity: 100, durationMs: 20_000 }], { atSample: started.contentStartSample }));
  await advance(1700); // content starts 1500 ms after the loop (the scripted pre-roll)
  await run(session.host.setParameter(GAIN, 0.123));
  expect(fake.soundingNotes()).toHaveLength(2);
  expect(fake.stateHash()).not.toBe(session.baselineSha256);
  expect(rc.capture.status().state).toBe('recording');
}

function methodsAfter(fake: FakeEngineSession, mark: number): string[] {
  return fake.received.slice(mark).map((m) => m.method);
}

function stepsOf(record: CleanupRecord): CleanupStepResult[] {
  return STEPS.map((name) => record[name]);
}

/**
 * FR-043: `sessionEnded`, or the last three steps `ok`, the reset verified and the fake in its baseline state.
 * `reset`: the result of the presentation reset, for a take with the Presentation API.
 */
function expectInvariant(result: { record: CleanupRecord; sessionEnded: boolean }, session: SessionHandle,
  fake: FakeEngineSession, reset?: CleanupStepResult['result']): void {
  const { record, sessionEnded } = result;
  const alive = record.processStopped.result === 'ok' && record.editorClosed.result === 'ok'
    && record.stateReset.result === 'ok' && fake.stateHash() === session.baselineSha256
    && fake.soundingNotes().length === 0;
  expect(sessionEnded || alive).toBe(true);
  expect(sessionEnded).toBe(session.ended);
  if (reset === undefined) expect(record.presentationReset).toBe('not_applicable');
  else expect(record.presentationReset).toMatchObject({ result: reset });
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const rc = live;
  live = undefined;
  if (rc !== undefined) {
    for (const session of rc.host.sessions) if (!session.exited) session.process.exitWith(1, null);
    const deadline = Date.now() + 5000;
    while (!rc.host.sessions.every((s) => s.exited) && Date.now() < deadline) await advance(10);
    await flush();
  }
  vi.useRealTimers();
});

// ---- fireClearAndPanic (PD18, FR-050's first clause) ---------------------------------------------------------------

describe('fireClearAndPanic', () => {
  it('puts schedule.clear then transport.panic on the wire in one turn, without waiting for the first reply', async () => {
    const { rc, session, fake } = await context();
    let clearId: unknown;
    fake.core.on('schedule.clear', (_params, id) => {
      clearId = id; // held: answered below, after transport.panic has arrived
      return 'none';
    });
    const mark = fake.received.length;
    const early = watch(fireClearAndPanic(session.host, rc.ctx.deps.clock));
    await flush();
    expect(methodsAfter(fake, mark)).toEqual(['schedule.clear', 'transport.panic']);
    expect(early.settled).toBeUndefined(); // the clear is still unanswered, the panic went out anyway
    fake.core.reply(clearId, { dropped: 3 });
    await flush();
    const settled = early.settled as Settled<{ cleared: CleanupStepResult; released: CleanupStepResult }> | undefined;
    if (settled?.ok !== true) throw new Error('fireClearAndPanic did not resolve');
    expect(settled.value.cleared.result).toBe('ok');
    expect(settled.value.released.result).toBe('ok');
    expect(settled.value.cleared.at).toMatch(WALL_TIME);
    expect(settled.value.released.at).toMatch(WALL_TIME);
  });

  it('a refused request is a failed step, never a rejection', async () => {
    const { rc, session, fake } = await context();
    fake.core.on('transport.panic', (_params, id) => {
      fake.core.replyError(id, -32603, 'Internal error');
      return 'none';
    });
    const { cleared, released } = await run(fireClearAndPanic(session.host, rc.ctx.deps.clock));
    expect(cleared.result).toBe('ok');
    expect(released.result).toBe('failed');
    expect(released.at).toMatch(WALL_TIME);
    expect(released.detail).toEqual(expect.any(String));
  });
});

// ---- cleanupAttempt (FR-042, FR-043) -------------------------------------------------------------------------------

describe('cleanupAttempt', () => {
  it('after a mid-take failure runs the six steps in order, each ok with a wall time, and leaves the baseline', async () => {
    const { rc, session, fake } = await context();
    await midTake(rc, session, fake);
    const mark = fake.received.length;
    const take: TakeHandle = { captureStarted: true, editorOpen: true, hostFailed: false };
    const result = await run(cleanupAttempt(rc.ctx, session, take, null, 'action_failed at /segments/0/actions/3'));

    expect(Object.keys(result.record)).toEqual([...STEPS, 'presentationReset']);
    for (const step of stepsOf(result.record)) {
      expect(step.result).toBe('ok');
      expect(step.at).toMatch(WALL_TIME);
    }
    const ats = stepsOf(result.record).map((s) => Date.parse(s.at ?? ''));
    expect(ats).toEqual([...ats].sort((a, b) => a - b));
    expect(result.sessionEnded).toBe(false);

    // Steps 1 and 2: the schedule is cleared before the panic, and nothing sounds.
    const sent = methodsAfter(fake, mark);
    expect(sent.slice(0, 2)).toEqual(['schedule.clear', 'transport.panic']);
    expect(fake.soundingNotes()).toHaveLength(0);
    // Step 3: capture.abort ended the take (it stops the recorder and the loop); the controller has no take running.
    const aborts = rc.capture.calls.filter((c) => c.method === 'abort');
    expect(aborts).toEqual([expect.objectContaining({ reason: 'action_failed at /segments/0/actions/3' })]);
    expect(IN_PROGRESS).not.toContain(rc.capture.status().state);
    // Step 4: capture.abort stopped the loop, so the cleanup read the stats and sent no second process.stop.
    expect(sent.filter((m) => m === 'process.stop')).toHaveLength(1);
    expect(sent.lastIndexOf('process.stats')).toBeGreaterThan(sent.indexOf('process.stop'));
    expect((await run(session.host.stats())).processing).toBe(false);
    // The order schedule.clear < transport.panic < process.stop < editor.close < state.apply < state.capture.
    const order = ['schedule.clear', 'transport.panic', 'process.stop', 'editor.close', 'state.apply'].map((m) =>
      sent.indexOf(m));
    expect(order.every((i) => i >= 0)).toBe(true);
    expect(order).toEqual([...order].sort((a, b) => a - b));
    expect(sent.lastIndexOf('state.capture')).toBeGreaterThan(sent.indexOf('state.apply'));
    // Step 6: the reset is verified by hash.
    expect(fake.stateHash()).toBe(session.baselineSha256);
    // Without the Presentation API there is nothing to reset, and nothing was asked.
    expect(sent.filter((m) => m.startsWith('presentation.'))).toEqual([]);
    expect(fake.value(GAIN)).not.toBe(0.123);
    expectInvariant(result, session, fake);
  });

  it('takes steps 1 and 2 from the hook\'s early promise and sends no second clear', async () => {
    const { rc, session, fake } = await context();
    await midTake(rc, session, fake);
    const mark = fake.received.length;
    const early = fireClearAndPanic(session.host, rc.ctx.deps.clock); // what control.onAbortOrPause fired
    const result = await run(cleanupAttempt(rc.ctx, session, { captureStarted: true, editorOpen: true,
      hostFailed: false }, early, 'abort: user'));
    const sent = methodsAfter(fake, mark);
    expect(sent.filter((m) => m === 'schedule.clear')).toHaveLength(1);
    expect(sent.slice(0, 2)).toEqual(['schedule.clear', 'transport.panic']);
    expect(stepsOf(result.record).map((s) => s.result)).toEqual(STEPS.map(() => 'ok'));
    expect(fake.soundingNotes()).toHaveLength(0);
    expectInvariant(result, session, fake);
  });

  it('sends process.stop only when stats().processing, and editor.close only when the editor is open', async () => {
    const { rc, session, fake } = await context();
    await run(session.host.configure({ ...rc.ctx.cfg.process, pacing: 'realtime' }));
    await run(session.host.start(path.join(temp.path, 'loop.wav')));
    await advance(100);
    const mark = fake.received.length;
    const result = await run(cleanupAttempt(rc.ctx, session, { captureStarted: false, editorOpen: false,
      hostFailed: false }, null, 'entry_state_failed'));
    const sent = methodsAfter(fake, mark);
    expect(sent.indexOf('process.stop')).toBeGreaterThan(sent.indexOf('process.stats'));
    expect(sent.indexOf('process.stats')).toBeGreaterThan(sent.indexOf('transport.panic'));
    expect(sent).not.toContain('editor.close');
    expect(rc.capture.calls.filter((c) => c.method === 'abort')).toEqual([]); // no take: status idle
    expect(stepsOf(result.record).map((s) => s.result)).toEqual(STEPS.map(() => 'ok'));
    expect((await run(session.host.stats())).processing).toBe(false);
    expectInvariant(result, session, fake);

    // A second cleanup with the loop already stopped reads the stats and sends no process.stop.
    const mark2 = fake.received.length;
    const again = await run(cleanupAttempt(rc.ctx, session, { captureStarted: false, editorOpen: false,
      hostFailed: false }, null, 'end of run'));
    expect(methodsAfter(fake, mark2)).toContain('process.stats');
    expect(methodsAfter(fake, mark2)).not.toContain('process.stop');
    expect(again.record.processStopped.result).toBe('ok');
    expectInvariant(again, session, fake);
  });

  it('a failed step (editor.close refused) aborts the session: outcome killed, later steps skipped', async () => {
    const { rc, session, fake } = await context({ editorCloseError: true });
    await midTake(rc, session, fake);
    const mark = fake.received.length;
    const result = await run(cleanupAttempt(rc.ctx, session, { captureStarted: true, editorOpen: true,
      hostFailed: false }, null, 'action_failed at /segments/0/actions/3'));
    const { record } = result;
    expect([record.scheduleCleared, record.notesReleased, record.captureStopped, record.processStopped]
      .map((s) => s.result)).toEqual(['ok', 'ok', 'ok', 'ok']);
    expect(record.editorClosed.result).toBe('failed');
    expect(record.editorClosed.at).toMatch(WALL_TIME);
    expect(record.editorClosed.detail).toContain('editor_unavailable');
    expect(record.stateReset).toEqual({ result: 'skipped', at: null });
    expect(methodsAfter(fake, mark)).not.toContain('state.apply');
    expect(result.sessionEnded).toBe(true);
    expect(session.ended).toBe(true);
    expect((await run(session.host.shutdown())).outcome).toBe('killed');
    expect(fake.exited).toBe(true);
    expectInvariant(result, session, fake);
  });

  it('a reset whose hash differs from the baseline is a failed step and aborts the session', async () => {
    const { rc, session: opened, fake } = await context();
    // A handle whose baseline the adapter's reset does not reach (the plugin no longer restores it).
    await run(opened.host.setParameter(GAIN, 0.321));
    const moved = await run(opened.host.captureState());
    const session: SessionHandle = { ...opened, baseline: moved, baselineSha256: fake.stateHash() };
    expect(session.baselineSha256).not.toBe(opened.baselineSha256);
    const result = await run(cleanupAttempt(rc.ctx, session, { captureStarted: false, editorOpen: false,
      hostFailed: false }, null, 'action_failed'));
    expect(STEPS.slice(0, 5).map((name) => result.record[name].result)).toEqual(['ok', 'ok', 'ok', 'ok', 'ok']);
    expect(result.record.stateReset.result).toBe('failed');
    expect(result.record.stateReset.at).toMatch(WALL_TIME);
    expect(result.record.stateReset.detail).toContain(session.baselineSha256);
    expect(result.sessionEnded).toBe(true);
    expect((await run(session.host.shutdown())).outcome).toBe('killed');
    expectInvariant(result, session, fake);
  });

  it('after hostFailed sends nothing to the session: steps 1, 2, 4, 5, 6 not_applicable, step 3 runs', async () => {
    const { rc, session, fake } = await context();
    await midTake(rc, session, fake);
    fake.process.exitWith(FAKE_CRASH_EXIT_CODE);
    while (!fake.exited) await advance(10);
    await advance(10);
    const mark = fake.received.length;
    const result = await run(cleanupAttempt(rc.ctx, session, { captureStarted: true, editorOpen: true,
      hostFailed: true }, null, 'host_failed(crashed)'));
    const { record } = result;
    for (const name of ['scheduleCleared', 'notesReleased', 'processStopped', 'editorClosed', 'stateReset'] as const) {
      expect(record[name]).toEqual({ result: 'not_applicable', at: null });
    }
    expect(['ok', 'failed']).toContain(record.captureStopped.result);
    expect(record.captureStopped.at).toMatch(WALL_TIME);
    expect(rc.capture.calls.filter((c) => c.method === 'abort'))
      .toEqual([expect.objectContaining({ reason: 'host_failed(crashed)' })]);
    expect(fake.received.length).toBe(mark);
    expect(result.sessionEnded).toBe(true);
    expect(session.ended).toBe(true);
    expectInvariant(result, session, fake);
  });
});

// ---- The controllers at the end of an attempt (specs/krate-demo-phase25/spec.md FR-049, SC-014) ----------------------

describe('notesReleased with a note held and the bend and the pedal away from their defaults', () => {
  const BEND = 9001;
  const PEDAL = 9002;
  const HELD: readonly CompiledMidi[] = [
    { kind: 'control', type: 'pitchBend', atMs: 0, value: 12288, path: '/segments/0/actions/0' },
    { kind: 'control', type: 'controlChange', controller: 64, atMs: 0, value: 127, path: '/segments/0/actions/1' },
    { kind: 'note', note: 36, velocity: 100, atMs: 0, durationMs: 60_000, path: '/segments/0/actions/3' },
  ];
  const NOT_APPLICABLE: CleanupStepResult = { result: 'not_applicable', at: null };
  const released = (notes: number, controllers: number): CleanupStepResult => ({ result: 'ok',
    at: expect.stringMatching(WALL_TIME) as string,
    detail: expect.stringMatching(new RegExp(`^released ${String(notes)} notes and ${String(controllers)} controllers \\(`)) as string });

  interface Row {
    readonly name: string;
    readonly overrides: RunContextOverrides;
    /** Ends the attempt while the note sounds. */
    readonly midTake?: (rc: TestRunContext) => void;
    readonly outcome: string;
    /** The requests that release, in order, with the counts their reply lists (null: the reply has no such list). */
    readonly requests: readonly (readonly [string, number | null, number | null])[];
    readonly step: CleanupStepResult;
  }

  it.each<Row>([
    { name: 'aborted: the step\'s own panic returns them', overrides: {}, outcome: 'aborted',
      midTake: (rc) => {
        rc.ctx.control.requestAbort('user');
      },
      requests: [['schedule.clear', null, null], ['transport.panic', 1, 2]], step: released(1, 2) },
    { name: 'the capture ended the take: its panic returned them',
      overrides: { capture: { attempts: [{ fail: { at: 'recording', category: 'recorder_exited', afterMs: 2000 } }] } },
      outcome: 'failed', requests: [['schedule.clear', null, null], ['transport.panic', 1, 2]], step: released(0, 0) },
    { name: 'completed: the panic of capture.finish returns them, and cleanup does not run', overrides: {},
      outcome: 'completed', requests: [['schedule.clear', null, null], ['transport.panic', 1, 2]], step: NOT_APPLICABLE },
    { name: 'the host has died: nothing is sent', overrides: { capturePerTake: true, host: { crashAtSample: 48000 * 3 } },
      outcome: 'failed', requests: [], step: NOT_APPLICABLE },
  ])('$name', async ({ overrides, midTake, outcome, requests, step }) => {
    // What the plugin has away from its default. The first reply that can list it empties it, as the host's tracker does.
    const away = [{ id: BEND, value: 0.5 }, { id: PEDAL, value: 0 }];
    const rc = await makeRunContext(temp.path, { cfg: { retries: 0 }, ...overrides, host: { ...overrides.host,
      midi: { controllers: [{ kind: 'pitchBend', channel: 0, id: BEND, default: 8192 },
        { kind: 'controlChange', controller: 64, channel: 0, id: PEDAL, default: 0 }], programs: [] },
      returnedControllers: away } });
    live = rc;
    await prepareTestRun(rc);
    const ctx: RunContext = { ...rc.ctx, compiled: { ...rc.ctx.compiled,
      segments: rc.ctx.compiled.segments.map((s) => (s.index === 0 ? { ...s, midi: HELD } : s)) } };

    const seen: (readonly [string, number | null, number | null])[] = [];
    let watched = false;
    let held = false;
    const result = await driveEngine(runSegmentWithRetries(ctx, 0), () => {
      const fake = rc.host.sessions[0];
      if (fake === undefined) return;
      if (!watched) {
        watched = true;
        const reply = fake.core.reply.bind(fake.core);
        vi.spyOn(fake.core, 'reply').mockImplementation((id, answer) => {
          reply(id, answer);
          const method = fake.received.find((m) => m.id === id)?.method ?? '';
          if (!['schedule.clear', 'transport.panic', 'process.stop'].includes(method)) return;
          const lists = answer as { released?: unknown[]; returnedControllers?: unknown[] };
          seen.push([method, lists.released?.length ?? null, lists.returnedControllers?.length ?? null]);
          if (lists.returnedControllers !== undefined) away.length = 0;
        });
      }
      if (!held && fake.soundingNotes().length === 1) {
        held = true;
        midTake?.(rc);
      }
    });

    expect(held).toBe(true);
    expect(result.outcome).toBe(outcome);
    expect(seen.slice(0, requests.length)).toEqual(requests);
    // Every later request of the attempt, the stop included, finds nothing left to release.
    const later = seen.slice(requests.length);
    for (const [, notes, controllers] of later) expect([notes ?? 0, controllers ?? 0]).toEqual([0, 0]);
    expect(later.some(([method]) => method === 'process.stop')).toBe(requests.length > 0);
    const cleanup = result.attempts[0]?.log?.cleanup;
    expect(cleanup?.notesReleased).toEqual(step);
    expect(Object.keys(cleanup ?? {})).toEqual([...STEPS, 'presentationReset']);
  });
});

// ---- The presentation reset (specs/krate-demo-phase12/spec.md FR-048) ----------------------------------------------

describe('cleanupAttempt with the Presentation API', () => {
  const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
  const REASON = 'action_failed at /segments/0/actions/3';
  const MID_TAKE = { captureStarted: true, editorOpen: true, hostFailed: false };

  /** A plugin with the API, mid-take; `presentation` is what the attempt knows of it, nothing captured. */
  async function midPresentation(plugin: Partial<FakePresentationOptions> = {}, host: FakeEngineHostOptions = {}):
  Promise<Awaited<ReturnType<typeof context>> & { readonly presentation: TakePresentation }> {
    const at = await context({ ...host, presentation: { schema: SCHEMA, ...plugin } });
    await midTake(at.rc, at.session, at.fake);
    const { pluginId, schemaRevision, schemaGeneration } = SCHEMA;
    const io = { api: at.session.host.presentationApi, clock: systemClock, index: indexSchema(SCHEMA),
      identity: { pluginId, schemaRevision, schemaGeneration }, sampleNow: () => Promise.resolve(0) };
    return { ...at, presentation: { io, captured: null, reset: null, restored: null } };
  }

  async function stateNow(session: SessionHandle): Promise<PresentationStateDocument> {
    const state = await run(session.host.presentationApi.getState());
    if (!state.ok) throw new Error('the scripted plugin refused its state');
    return state.value;
  }

  it('runs seven steps: the reset comes after the loop has stopped and before the editor closes', async () => {
    const { rc, session, fake, presentation } = await midPresentation();
    fake.presentation?.change('filter.cutoff_control', 'highlighted', true);
    const mark = fake.received.length;
    const result = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, presentation }, null, REASON));

    expect(Object.keys(result.record)).toEqual([...STEPS, 'presentationReset']);
    expect(stepsOf(result.record).map((s) => s.result)).toEqual(STEPS.map(() => 'ok'));
    expect(result.record.presentationReset).toEqual({ result: 'ok', at: expect.stringMatching(WALL_TIME) as string });
    expect(presentation.restored?.state.elements['filter.cutoff_control']?.highlighted).toBeUndefined();

    const sent = methodsAfter(fake, mark);
    const order = ['schedule.clear', 'transport.panic', 'process.stop', 'presentation.resetState', 'editor.close',
      'state.apply'].map((m) => sent.indexOf(m));
    expect(order.every((i) => i >= 0)).toBe(true);
    expect(order).toEqual([...order].sort((a, b) => a - b));
    expect(sent.lastIndexOf('process.stats')).toBeLessThan(sent.indexOf('presentation.resetState'));
    expectInvariant(result, session, fake, 'ok');
  });

  it('brings back the captured state', async () => {
    const { rc, session, fake, presentation } = await midPresentation();
    fake.presentation?.change('page.filter', 'selected', true);
    presentation.captured = await stateNow(session);
    fake.presentation?.change('page.main', 'selected', true);
    const { record } = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, presentation }, null, REASON));
    expect(record.presentationReset).toMatchObject({ result: 'ok' });
    expect(presentation.restored?.state.elements['page.filter']?.selected).toBe(true);
  });

  it('a failed reset aborts the session at once: the editor and state steps are skipped', async () => {
    const { rc, session, fake, presentation } = await midPresentation({ script: (call) =>
      (call.method === 'presentation.resetState' ? { transportFails: true } : undefined) });
    const mark = fake.received.length;
    const result = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, presentation }, null, REASON));
    const { record } = result;
    expect(record.presentationReset).toEqual({ result: 'failed', at: expect.stringMatching(WALL_TIME) as string,
      detail: expect.stringContaining('presentation_transport_failed') as string });
    expect(record.processStopped.result).toBe('ok');
    expect(record.editorClosed).toEqual({ result: 'skipped', at: null });
    expect(record.stateReset).toEqual({ result: 'skipped', at: null });
    expect(methodsAfter(fake, mark)).not.toContain('editor.close');
    expect((await run(session.host.shutdown())).outcome).toBe('killed');
    expectInvariant(result, session, fake, 'failed');
  });

  it('is skipped without an open editor, and the later steps run', async () => {
    const { rc, session, fake, presentation } = await midPresentation();
    const mark = fake.received.length;
    const { record } = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, editorOpen: false, presentation }, null,
      REASON));
    expect(record.presentationReset).toEqual({ result: 'skipped', at: null });
    expect(record.stateReset.result).toBe('ok');
    expect(methodsAfter(fake, mark).filter((m) => m.startsWith('presentation.'))).toEqual([]);
  });

  it('is skipped after a failed earlier step and after the host failed', async () => {
    const { rc, session, fake, presentation } = await midPresentation();
    const gone = await run(cleanupAttempt(rc.ctx, { ...session }, { ...MID_TAKE, hostFailed: true, presentation }, null,
      REASON));
    expect(gone.record.presentationReset).toEqual({ result: 'skipped', at: null });

    fake.core.on('transport.panic', (_params, id) => {
      fake.core.replyError(id, -32603, 'Internal error');
      return 'none';
    });
    const mark = fake.received.length;
    const { record } = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, presentation }, null, REASON));
    expect(record.notesReleased.result).toBe('failed');
    expect(record.presentationReset).toEqual({ result: 'skipped', at: null });
    expect(methodsAfter(fake, mark).filter((m) => m.startsWith('presentation.'))).toEqual([]);
  });

  it('is not run again when it ran after the take', async () => {
    const { rc, session, fake, presentation } = await midPresentation();
    const first = await run(resetPresentation(presentation, true));
    const mark = fake.received.length;
    const { record } = await run(cleanupAttempt(rc.ctx, session, { ...MID_TAKE, editorOpen: false, presentation }, null,
      REASON));
    expect(record.presentationReset).toBe(first);
    expect(first.result).toBe('ok');
    expect(methodsAfter(fake, mark)).not.toContain('presentation.resetState');
  });
});
