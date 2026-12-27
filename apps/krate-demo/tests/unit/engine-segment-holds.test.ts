// One segment's attempt with live holds (specs/krate-demo-phase14/tasks.md T043; plan section 3.6 "segment.ts", PD1;
// spec FR-022, FR-023, DS7). Every case runs `runSegmentWithRetries` on a `RunContext` from `makeRunContext` whose demo
// is compiled again with holds, as `runEngine` compiles it. Expected times are written out here at 48 kHz.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { TakeContent } from '../../src/capture/types.ts';
import type { Warning } from '../../src/engine/categories.ts';
import { compile, compiledFrom } from '../../src/engine/compile.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext, SegmentRunResult } from '../../src/engine/segment.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { NarrationTiming } from '../../src/narration/index.ts';
import type { SegmentHold } from '../../src/validator/timeline.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-segment-');
const track = useEngineHarness();

const THE_MASS = 0;
const GLIDE_LINE = 2;
const IN_PROGRESS = ['starting', 'recording', 'finishing'];

type Json = Record<string, unknown>;

const at48k = (ms: number): number => ms * 48;

function at<T>(list: readonly T[], i: number): T {
  const v = list[i];
  if (v === undefined) throw new Error(`no element ${String(i)}`);
  return v;
}

const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const on = (timeMs: number, note: number): Json => ({ timeMs, type: 'noteOn', channel: 0, note, velocity: 100 });
const off = (timeMs: number, note: number): Json => ({ timeMs, type: 'noteOff', channel: 0, note });

/**
 * The last segment's actions. The marker (action 2, 3000 ms) and the end (7600 ms) are hold points, and action 0's
 * second note lies after the marker. The live `load_preset` (action 4) cuts the segment into two uploads.
 */
const ACTIONS: readonly Json[] = [
  { type: 'midi', action: 'play_events', events: [on(0, 36), off(400, 36), on(4000, 43), off(4300, 43)] },
  wait(3000),
  { type: 'capture_marker', marker: 'middle' },
  wait(200),
  { type: 'load_preset', presetId: 'preset.resonant.glide_path' },
  wait(300),
  { type: 'set_parameter', parameterId: 'note.portamento', value: 0.6, rampDurationMs: 500 },
  { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 300 },
  wait(4100),
  { type: 'capture_marker', marker: 'last' },
];
const HOLDS: readonly SegmentHold[] = [{ actionIndex: 2, holdMs: 1000 }, { actionIndex: null, holdMs: 1001 }];
/** Each action's time with `HOLDS`: 1000 ms later after the marker; the end's hold moves nothing. */
const HELD_MS = [0, 0, 3000, 4000, 4200, 4200, 4500, 4500, 4500, 8600];
const FILE_MS = [0, 0, 3000, 3000, 3200, 3200, 3500, 3500, 3500, 7600];
/** `[note, on, off]`, in ms, with `HOLDS`: only what comes after the marker moves, and no note gets longer. */
const HELD_NOTES = [[36, 0, 400], [48, 4500, 4800], [43, 5000, 5300]] as const;

const VOICE: NarrationTiming = {
  narrationSegmentId: 'glide_line_voice', voiceState: 'current', voiceSha256: 'a'.repeat(64), voiceDurationMs: 9601,
  source: 'voice',
  holdPoints: [{ actionIndex: 2, marker: 'middle' }, { actionIndex: 3, marker: null }, { actionIndex: null, marker: null }],
  holds: HOLDS,
};

function demoWithActions(actions: readonly Json[] = ACTIONS): Json {
  const demo = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as Json;
  at(demo.segments as Json[], GLIDE_LINE).actions = actions;
  demo.targetDurationMs = 10500 + 7600;
  return demo;
}

interface Options {
  readonly run?: RunContextOverrides;
  readonly holds?: readonly SegmentHold[];
  readonly narration?: RunContext['narration'];
  readonly narrationWarnings?: RunContext['narrationWarnings'];
}

/** The run's context after stage 2: the demo compiled with the last segment's holds, the narration maps filled. */
async function context(o: Options = {}): Promise<TestRunContext> {
  const made = track(await makeRunContext(temp.path, { demo: demoWithActions(), ...o.run }));
  const { ctx: plain } = made;
  const validated = compiledFrom(plain.compiled);
  if (validated === undefined) throw new Error('the compiled demo was not issued');
  const compiled = await compile(validated, { demoFilePath: plain.demoFilePath, sampleRate: 48000,
    blockSize: plain.cfg.process.blockSize, holds: new Map(o.holds === undefined ? [] : [['glide_line', o.holds]]) });
  const rc: TestRunContext = { ...made, ctx: { ...plain, compiled, narration: o.narration ?? new Map(),
    narrationWarnings: o.narrationWarnings ?? new Map() } };
  await prepareTestRun(rc);
  return rc;
}

function heldContext(run?: RunContextOverrides): Promise<TestRunContext> {
  return context({ holds: HOLDS, narration: new Map([['glide_line', VOICE]]), ...(run === undefined ? {} : { run }) });
}

function runSegment(rc: TestRunContext, i: number, each?: () => void): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(rc.ctx, i), each);
}

function logOf(result: SegmentRunResult, k = 0): ExecutionLog {
  const log = at(result.attempts, k).log;
  if (log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

function eventsOf<T extends RunEvent['type']>(rc: TestRunContext, type: T): Extract<RunEvent, { type: T }>[] {
  return rc.events.filter((e): e is Extract<RunEvent, { type: T }> => e.type === type);
}

function finishCalls(rc: TestRunContext): TakeContent[] {
  return rc.capture.calls.flatMap((c) => (c.method === 'finish' ? [c.content] : []));
}

/** The entries of `count` uploads from `from` on, as `<kind> <id or note> @ <sample relative to the content start>`. */
function uploadedItems(fake: FakeEngineSession, contentStart: number, from = 0, count = Infinity): string[] {
  return fake.uploads.slice(from, from + count).flatMap((u) => u.entries.map((e) =>
    `${String(e.kind)} ${String(e.kind === 'param' ? e.id : e.note)} @ ` +
      String(Number(u.baseSample) + Number(e.sample) - contentStart))).sort();
}

/** The same form from the compiled segment's dry expansion. */
function dryItems(rc: TestRunContext): string[] {
  const { dry } = at(rc.ctx.compiled.segments, GLIDE_LINE);
  return [...dry.params.map((e) => `param ${String(e.id)} @ ${String(e.sample)}`),
    ...dry.notes.map((e) => `${e.kind} ${String(e.note)} @ ${String(e.sample)}`)].sort();
}

describe('a completed attempt with holds', () => {
  it("each logged action's cursorMs and sample equal the compiled ones", async () => {
    const rc = await heldContext();
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    const log = logOf(result);
    expect(log.actions.map((a) => a.cursorMs)).toEqual(HELD_MS);
    expect(log.actions.map((a) => a.sample)).toEqual(HELD_MS.map(at48k));

    const seg = at(rc.ctx.compiled.segments, GLIDE_LINE);
    const logged = new Map(log.actions.map((a) => [a.path, a]));
    const compiled = [...seg.transitions, ...seg.midi, ...seg.liveActions, ...seg.markers];
    expect(compiled).toHaveLength(6);
    for (const c of compiled) expect(logged.get(c.path)?.cursorMs, c.path).toBe('atMs' in c ? c.atMs : 'none');
    for (const c of [...seg.liveActions, ...seg.markers]) expect(logged.get(c.path)?.sample, c.path).toBe(c.sample);

    // The ends move too: the events of action 0 end after the marker, and the ramp keeps its length.
    expect(at(log.actions, 0).ended.sample).toBe(at48k(5300));
    expect(at(log.actions, 6).ended.sample).toBe(at48k(5000));
    expect(at(log.actions, 0).midi?.map((e) => e.sample)).toEqual([0, 400, 5000, 5300].map(at48k));
    // The run events give the same times.
    for (const type of ['action_started', 'action_ended'] as const) {
      const wave = eventsOf(rc, type).find((e) => e.path.endsWith('/actions/7'));
      expect(wave?.sample, type).toBe(at48k(type === 'action_started' ? 4500 : 4800));
    }
  });

  it('the fake host received the shifted schedule', async () => {
    const rc = await heldContext();
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    const cs = logOf(result).take?.contentStartSample ?? Number.NaN;
    const items = uploadedItems(at(rc.host.sessions, 0), cs);
    expect(items).toEqual(dryItems(rc));
    expect(items.filter((i) => i.startsWith('note'))).toEqual(HELD_NOTES.flatMap(([note, onMs, offMs]) =>
      [`noteOn ${String(note)} @ ${String(at48k(onMs))}`, `noteOff ${String(note)} @ ${String(at48k(offMs))}`]).sort());
    // The live action is issued at its moved time, and the take lasts 2001 ms longer.
    const live = at(logOf(result).actions, 4).live;
    expect(live?.issueSample).toBeGreaterThanOrEqual(cs + at48k(4200));
    const content = at(finishCalls(rc), 0);
    expect(content.contentEndSample).toBe(cs + at48k(7600 + 2001));
    expect(content.markers.map((m) => m.sample)).toEqual([cs + at48k(3000), cs + at48k(8600)]);
  });
});

describe('krate-demo-phase25 SC-014: controllers and one hold (T070)', () => {
  it('the later movements and their ramps are sent and logged 1000 ms later, the earlier ones at their own time', async () => {
    const midi = (action: string, members: Json): Json => ({ type: 'midi', action, ...members });
    const bend = (timeMs: number, value: number): Json => ({ timeMs, type: 'pitchBend', channel: 0, value });
    const actions = [
      midi('play_events', { events: [on(0, 36), bend(100, 9000), bend(300, 8192), off(400, 36), bend(4000, 7000), bend(4300, 8192)] }),
      midi('mod_wheel', { value: 100, rampDurationMs: 500 }),
      wait(3000),
      { type: 'capture_marker', marker: 'middle' },
      wait(200),
      midi('mod_wheel', { value: 0, rampDurationMs: 400 }),
      midi('sustain_pedal', { down: true }),
      wait(600),
      midi('sustain_pedal', { down: false }),
      wait(3800),
    ];
    const read = (name: string): ReturnType<typeof readSnapshot> => readSnapshot(path.join(DEMO_FILES_DIR, 'profundum', name));
    const { midi: mapping } = read('plugin-metadata-presentation.json');
    if (mapping === undefined) throw new Error('the snapshot has no midi member');
    const rc = await context({ holds: [{ actionIndex: 3, holdMs: 1000 }],
      run: { demo: demoWithActions(actions), snapshot: { ...read('plugin-metadata.json'), midi: mapping } } });
    const seg = at(rc.ctx.compiled.segments, GLIDE_LINE);
    expect(seg.midi.map((m) => ('atMs' in m ? m.atMs : 'none'))).toEqual([0, 0, 4200, 4200, 4800]);
    expect(seg.midi[2]).toMatchObject({ kind: 'control', value: 0, ramp: { from: 100, durationMs: 400 } });

    const samplesOf = (kind: string, controller?: number): number[] => seg.dry.controllers
      .filter((e) => e.kind === kind && (e.kind !== 'controlChange' || e.controller === controller)).map((e) => Number(e.sample));
    expect(samplesOf('pitchBend')).toEqual([100, 300, 5000, 5300].map(at48k));
    expect(samplesOf('controlChange', 64)).toEqual([4200, 4800].map(at48k));
    const wheel = samplesOf('controlChange', 1);
    const before = wheel.filter((s) => s <= at48k(3000));
    expect([wheel[0], before.at(-1), wheel[before.length], wheel.at(-1)]).toEqual([0, 500, 4200, 4600].map(at48k));

    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    const log = logOf(result);
    const cs = log.take?.contentStartSample ?? Number.NaN;
    const sent = at(rc.host.sessions, 0).uploads.flatMap((u) => u.entries
      .filter((e) => ['controlChange', 'pitchBend', 'channelPressure', 'programChange'].includes(String(e.kind)))
      .map((e) => ({ ...e, sample: Number(u.baseSample) + Number(e.sample) - cs })));
    expect(sent).toEqual(seg.dry.controllers);
    expect(log.actions.map((a) => a.cursorMs)).toEqual([0, 0, 0, 3000, 4000, 4200, 4200, 4200, 4800, 4800]);
    const logged = at(log.actions, 5).midi ?? [];
    expect([logged[0]?.sample, logged.at(-1)?.sample]).toEqual([4200, 4600].map(at48k));
  });
});

describe('narrationTiming in the log (FR-023)', () => {
  it('is exactly what the context gave', async () => {
    const rc = await heldContext();
    expect(logOf(await runSegment(rc, GLIDE_LINE)).narrationTiming).toEqual(VOICE);
    // The promoted file is the same log.
    const file = path.join(rc.ctx.projectDir, 'execution', 'segments', 'glide_line', 'execution-log.json');
    expect((JSON.parse(fs.readFileSync(file, 'utf8')) as ExecutionLog).narrationTiming).toEqual(VOICE);
  });

  it('a segment without an entry writes none', async () => {
    const rc = await context({ narration: new Map([['the_mass', { ...VOICE, narrationSegmentId: 'the_mass_voice' }]]) });
    const log = logOf(await runSegment(rc, GLIDE_LINE));
    expect(Object.keys(log)).not.toContain('narrationTiming');
    expect(log.actions.map((a) => a.cursorMs)).toEqual(FILE_MS);
  });
});

describe('the narration warning (FR-022)', () => {
  it("an attempt's warnings hold it and the run's list does not get it again", async () => {
    const own: Warning = { name: 'narration_does_not_fit', segmentId: 'glide_line', message: 'glide_line does not fit' };
    const other: Warning = { ...own, segmentId: 'the_mass', message: 'the_mass does not fit' };
    const timing: NarrationTiming = { ...VOICE, source: 'file', reason: 'live_bound', holds: [] };
    const rc = await context({ narration: new Map([['glide_line', timing]]),
      narrationWarnings: new Map([['the_mass', other], ['glide_line', own]]),
      run: { capture: { notificationsNotSuppressed: true, attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } } });
    rc.ctx.warnings.push(other, own); // as the run does before the first take
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    expect(result.attempts).toHaveLength(2);
    const captured: unknown = expect.objectContaining({ name: 'notifications_not_suppressed' });
    for (const [k, attempt] of result.attempts.entries()) {
      expect(attempt.warnings).toEqual([own, captured]);
      expect(logOf(result, k).warnings).toEqual([own, captured]);
      expect(logOf(result, k).narrationTiming).toEqual(timing);
    }
    expect(rc.ctx.warnings).toEqual([other, own, captured, captured]);
    await rc.ctx.journal.flush();
    expect(readRunRecord(fs.readFileSync(rc.ctx.journal.recordPath, 'utf8')).warnings).toEqual(rc.ctx.warnings);
  });

  it('a segment without one has none', async () => {
    const own: Warning = { name: 'narration_does_not_fit', segmentId: 'glide_line', message: 'glide_line does not fit' };
    const rc = await context({ narrationWarnings: new Map([['glide_line', own]]) });
    const result = await runSegment(rc, THE_MASS);
    expect(at(result.attempts, 0).warnings).toEqual([]);
    expect(logOf(result).warnings).toEqual([]);
  });
});

describe('retry and abort with holds', () => {
  it('a retried take uses the same holds', async () => {
    const rc = await heldContext({ capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } });
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    expect(result.attempts.map((a) => a.outcome)).toEqual(['failed', 'completed']);
    const takes = eventsOf(rc, 'take_started');
    expect(takes).toHaveLength(2);
    for (const k of [0, 1]) {
      const log = logOf(result, k);
      expect(log.actions.map((a) => a.cursorMs)).toEqual(HELD_MS);
      expect(log.narrationTiming).toEqual(VOICE);
      expect(uploadedItems(at(rc.host.sessions, 0), at(takes, k).contentStartSample, k * 2, 2)).toEqual(dryItems(rc));
    }
  });

  it('an abort during a hold leaves no note and closes the take as without holds', async () => {
    const rc = await heldContext();
    let aborted = false;
    const result = await runSegment(rc, GLIDE_LINE, () => {
      const take = eventsOf(rc, 'take_started')[0];
      if (aborted || take === undefined) return;
      // The marker's hold lasts from 3000 to 4000 ms.
      if (at(rc.host.sessions, 0).core.sampleClock().loopSample > take.contentStartSample + at48k(3500)) {
        aborted = true;
        rc.ctx.control.requestAbort('user');
      }
    });
    expect(result.outcome).toBe('aborted');
    const attempt = at(result.attempts, 0);
    const log = logOf(result);
    // Nothing after the hold point has run: in the file's own times actions 3 to 5 would count as run.
    expect(log.actions.map((a) => a.status)).toEqual(['ok', 'ok', 'ok', ...Array<string>(7).fill('not_run')]);
    expect(log.narrationTiming).toEqual(VOICE);
    expect(log.outcome).toBe('aborted');
    expect(log.cleanup.captureStopped.result).toBe('ok');

    const fake = at(rc.host.sessions, 0);
    expect(fake.uploads).toHaveLength(1);
    expect(fake.soundingNotes()).toHaveLength(0);
    expect(fake.stateHash()).toBe(at(rc.ctx.sessions, 0).baselineSha256);
    expect(fake.received.map((m) => m.method)).toContain('editor.close');
    expect(attempt.sessionEnded).toBe(false);
    expect(fake.exited).toBe(false);
    expect(IN_PROGRESS).not.toContain(rc.capture.status().state);
    expect(rc.ctx.pm.entries().filter((e) => e.key === 'glide_line')).toEqual([]);
  });
});
