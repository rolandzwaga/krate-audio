// One segment's attempts on the fakes (specs/krate-demo-phase10/spec.md FR-006, FR-011, FR-019 to FR-026, SC-009,
// SC-020's attempt-level cases, SC-025, SC-026; plan section 3.5, PD4, PD5, PD18; tasks.md T040). Every case runs
// `openSession`, `runAttempt` or `runSegmentWithRetries` on a `RunContext` from `makeRunContext` (the fake engine host,
// the scripted capture, vitest fake timers), the run prepared as `runEngine` leaves it before its first segment.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it, vi } from 'vitest';

import type { TakeContent, TakeRequest } from '../../src/capture/types.ts';
import { audibleIntervals } from '../../src/engine/pieces.ts';
import { openSession, runAttempt, runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import { attemptIdOf } from '../../src/engine/jobs.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import { HostAdapterError } from '../../src/host/errors.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { msToSamples } from '../../src/host/transitions.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, settleEngine, testStateSha256, useEngineHarness }
  from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-segment-');
const track = useEngineHarness();

const THE_MASS = 0;
const BASS_MORPH = 1;
const GLIDE_LINE = 2;
const RATE = 48000;
const IN_PROGRESS = ['starting', 'recording', 'finishing'];

/** The fake `param.get` answers for the three run-time ramps' parameters (FR-022). */
const RUN_TIME_VALUES: Readonly<Record<string, number>> = {
  'macro.mass': 0.41, 'macro.morph_position': 0.27, 'note.portamento': 0.13,
};

type Json = Record<string, unknown>;

function profundumDemo(): Json {
  return JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as Json;
}

function segmentsOf(demo: Json): Json[] {
  return demo.segments as Json[];
}

function at<T>(list: readonly T[], i: number): T {
  const v = list[i];
  if (v === undefined) throw new Error(`no element ${String(i)}`);
  return v;
}

async function context(o: RunContextOverrides = {}): Promise<TestRunContext> {
  const rc = track(await makeRunContext(temp.path, o));
  await prepareTestRun(rc);
  return rc;
}

function runSegment(rc: TestRunContext, i: number, each?: () => void | Promise<void>): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(rc.ctx, i), each);
}

function logOf(result: SegmentRunResult, k = 0): ExecutionLog {
  const log = at(result.attempts, k).log;
  if (log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

function fakeAt(rc: TestRunContext, k = 0): FakeEngineSession {
  return at(rc.host.sessions, k);
}

function methods(fake: FakeEngineSession, from = 0): string[] {
  return fake.received.slice(from).map((m) => m.method);
}

function startCalls(rc: TestRunContext): TakeRequest[] {
  return rc.capture.calls.flatMap((c) => (c.method === 'start' ? [c.take] : []));
}

function finishCalls(rc: TestRunContext): TakeContent[] {
  return rc.capture.calls.flatMap((c) => (c.method === 'finish' ? [c.content] : []));
}

function eventsOf<T extends RunEvent['type']>(rc: TestRunContext, type: T): Extract<RunEvent, { type: T }>[] {
  return rc.events.filter((e): e is Extract<RunEvent, { type: T }> => e.type === type);
}

/** A Proxy over the adapter whose `override` members replace the adapter's (bound to it). */
function wrapWith(override: (host: HostAdapter) => Partial<HostAdapter>): (host: HostAdapter) => HostAdapter {
  return (host) => {
    const replaced = override(host);
    return new Proxy(host, {
      get(target, prop) {
        if (Object.hasOwn(replaced, prop)) return (replaced as Record<string | symbol, unknown>)[prop];
        const value: unknown = Reflect.get(target, prop, target);
        return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
      },
    });
  };
}

/** Every file below `dir` with its SHA-256 (an empty map when it does not exist). */
function listing(dir: string): Map<string, string> {
  const out = new Map<string, string>();
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { recursive: true, withFileTypes: true })) {
    if (!entry.isFile()) continue;
    const file = path.join(entry.parentPath, entry.name);
    out.set(path.relative(dir, file), sha256Hex(fs.readFileSync(file)));
  }
  return out;
}

function vstIdOf(rc: TestRunContext, semanticId: string): number {
  const entry = adapterMaps(rc.ctx.snapshot).parameterMap.entries.find((e) => e.semanticId === semanticId);
  if (entry === undefined) throw new Error(`no parameter ${semanticId}`);
  return entry.vstId;
}

/** Every uploaded entry of the session as `<kind> <id or channel:note> @ <sample relative to the content start>`. */
function uploadedItems(fake: FakeEngineSession, contentStart: number): string[] {
  return fake.uploads.filter((u) => !u.refused).flatMap((u) => u.entries.map((e) => {
    const sample = Number(u.baseSample) + Number(e.sample) - contentStart;
    const what = e.kind === 'param' ? String(e.id) : `${String(e.channel)}:${String(e.note)}`;
    return `${String(e.kind)} ${what} @ ${String(sample)}`;
  })).sort();
}

// ---- SC-009, FR-022: run-time starts and the pieces --------------------------------------------------------------

describe('run-time starts', () => {
  const cases = [
    { name: 'the_mass', index: THE_MASS, parameter: 'macro.mass', uploads: 1, clearedBy: 'entry', transition: 1 },
    { name: 'bass_morph', index: BASS_MORPH, parameter: 'macro.morph_position', uploads: 1,
      clearedBy: '/segments/1/actions/0', transition: 1 },
    { name: 'glide_line', index: GLIDE_LINE, parameter: 'note.portamento', uploads: 2,
      clearedBy: '/segments/2/actions/0', transition: 2 },
  ];

  it.each(cases)('run-time starts: $name', async (c) => {
    const calls: { method: string; atMs: number }[] = [];
    const rc = await context({
      host: { paramGet: (id) => RUN_TIME_VALUES[id], presetLoadDelayMs: 40 },
      wrapHost: wrapWith((host) => ({
        loadPreset: async (id) => {
          await host.loadPreset(id);
          calls.push({ method: 'loadPreset resolved', atMs: performance.now() });
        },
        uploadSchedule: (items, o) => {
          calls.push({ method: 'uploadSchedule', atMs: performance.now() });
          return host.uploadSchedule(items, o);
        },
      })),
    });
    const result = await runSegment(rc, c.index);
    expect(result.outcome).toBe('completed');
    const fake = fakeAt(rc);
    const seg = at(rc.ctx.compiled.segments, c.index);
    const take = at(eventsOf(rc, 'take_started'), 0);

    // The ramp's first point is the value param.get gave at the clearing point.
    const id = vstIdOf(rc, c.parameter);
    const first = fake.uploads.flatMap((u) => u.entries).find((e) => e.kind === 'param' && e.id === id);
    expect(first?.value).toBe(RUN_TIME_VALUES[c.parameter]);

    // No param.get while the take's loop runs (process.start .. process.stop of the take).
    const sent = methods(fake);
    const loopStart = sent.indexOf('process.start');
    const loopStop = sent.indexOf('process.stop', loopStart);
    expect(loopStart).toBeGreaterThan(-1);
    expect(loopStop).toBeGreaterThan(loopStart);
    expect(sent.slice(loopStart, loopStop)).not.toContain('param.get');
    expect(sent.filter((m) => m === 'schedule.upload')).toHaveLength(c.uploads);

    if (c.index === GLIDE_LINE) {
      const resolved = calls.filter((x) => x.method === 'loadPreset resolved');
      const resolvedAt = at(resolved, resolved.length - 1).atMs;
      const uploads = calls.filter((x) => x.method === 'uploadSchedule');
      expect(at(uploads, 1).atMs).toBeGreaterThanOrEqual(resolvedAt);
    }

    // Item by item, the uploads place every entry where one whole upload of the segment would (the dry expansion).
    const dry = [
      ...seg.dry.params.map((e) => `param ${String(e.id)} @ ${String(e.sample)}`),
      ...seg.dry.notes.map((e) => `${e.kind} ${String(e.channel)}:${String(e.note)} @ ${String(e.sample)}`),
    ].sort();
    expect(uploadedItems(fake, take.contentStartSample)).toEqual(dry);

    // FR-022: the log's runTimeStarts.
    expect(logOf(result).runTimeStarts).toEqual([{ parameter: c.parameter, clearedBy: c.clearedBy,
      value: RUN_TIME_VALUES[c.parameter], valueString: String(RUN_TIME_VALUES[c.parameter]),
      transitionPath: `/segments/${String(c.index)}/actions/${String(c.transition)}` }]);
  });

  it('runTimeStarts in the log', async () => {
    const rc = await context({ host: { paramGet: (id) => RUN_TIME_VALUES[id] } });
    const logs = [];
    for (const i of [THE_MASS, BASS_MORPH, GLIDE_LINE]) logs.push(logOf(await runSegment(rc, i)));
    expect(logs.map((l) => l.runTimeStarts.map((s) => [s.parameter, s.clearedBy, s.value, s.transitionPath])))
      .toEqual(cases.map((c) => [[c.parameter, c.clearedBy, RUN_TIME_VALUES[c.parameter],
        `/segments/${String(c.index)}/actions/${String(c.transition)}`]]));
  });

  it('runTimeStarts in the log: entry parameters do not hide the action that cleared', async () => {
    const demo = profundumDemo();
    at(segmentsOf(demo), BASS_MORPH).entry = { parameters: [{ parameterId: 'core.edge', value: 0.4 }] };
    const rc = await context({ demo });
    expect(logOf(await runSegment(rc, BASS_MORPH)).runTimeStarts.map((s) => [s.parameter, s.clearedBy]))
      .toEqual([['macro.morph_position', '/segments/1/actions/0']]);
  });
});

// ---- FR-019 to FR-021: reset and entry ----------------------------------------------------------------------------

describe('reset and entry', () => {
  it('reset verified', async () => {
    const rc = await context();
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('completed');
    const log = logOf(result);
    const session = at(rc.ctx.sessions, 0);
    expect(log.entry.resetVerified).toBe(true);
    expect(log.entry.baselineSha256).toBe(session.baselineSha256);
    expect(log.entry.presetId).toBe('preset.sub.heavy_mass');
    const sent = methods(fakeAt(rc));
    // resetToKnownState applies the session's baseline (src/host/adapter.ts:290-294), before the entry preset.
    expect(sent.indexOf('state.apply')).toBeGreaterThan(-1);
    expect(sent.indexOf('preset.load')).toBeGreaterThan(sent.indexOf('state.apply'));
  });

  it('reset hash differs → entry_state_failed', async () => {
    let captures = 0;
    const rc = await context({
      wrapHost: wrapWith((host) => ({
        captureState: async () => {
          captures += 1;
          const blob = await host.captureState();
          // Capture 1 is the session's baseline; capture 2 is the attempt's verified reset (step 3).
          return captures === 2 ? { ...blob, component: { ...blob.component, sha256: 'f'.repeat(64) } } : blob;
        },
      })),
    });
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'entry_state_failed', path: '/segments/0' });
    expect(result.attempts).toHaveLength(1);
    expect(methods(fakeAt(rc))).not.toContain('schedule.upload');
    expect(startCalls(rc)).toHaveLength(0);
    expect(logOf(result).entry.resetVerified).toBe(false);
  });

  it('entry preset refused → path /entry/presetId', async () => {
    const rc = await context({ host: { refusePresets: ['preset.sub.heavy_mass'] } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.failure).toMatchObject({ category: 'entry_state_failed', path: '/segments/0/entry/presetId' });
    expect(startCalls(rc)).toHaveLength(0);
  });

  it('entry parameter refused → /entry/parameters/1', async () => {
    const demo = profundumDemo();
    at(segmentsOf(demo), THE_MASS).entry = { presetId: 'preset.sub.heavy_mass', parameters: [
      { parameterId: 'macro.mass', value: 0.5 }, { parameterId: 'core.edge', value: 0.4 }] };
    const rc = await context({
      demo,
      wrapHost: wrapWith((host) => ({
        setParameter: (id, value, o) => (id === 'core.edge'
          ? Promise.reject(new HostAdapterError('value_out_of_range', 'refused by the test'))
          : host.setParameter(id, value, o)),
      })),
    });
    const result = await runSegment(rc, THE_MASS);
    expect(result.failure).toMatchObject({ category: 'entry_state_failed', path: '/segments/0/entry/parameters/1' });
    expect(logOf(result).entry.parameters).toEqual([{ parameterId: 'macro.mass', value: 0.5 },
      { parameterId: 'core.edge', value: 0.4 }]);
  });

  it('entry.state embedded', async () => {
    const rc = await context();
    const result = await runSegment(rc, THE_MASS);
    const { state } = logOf(result).entry;
    if (state === null) throw new Error('no entry state');
    expect(state.sha256).toBe(testStateSha256({ component: state.component, controller: state.controller }));
    expect(sha256Hex(Buffer.from(state.component.base64, 'base64'))).toBe(state.component.sha256);
    const applied = at(eventsOf(rc, 'entry_applied'), 0);
    expect(applied.entryStateSha256).toBe(state.sha256);
    expect(applied.baselineSha256).toBe(at(rc.ctx.sessions, 0).baselineSha256);
  });
});

// ---- FR-023, FR-011: what the capture and the host are given -----------------------------------------------------

describe('take request and session options', () => {
  it('TakeRequest fields', async () => {
    const rc = await context();
    const result = await runSegment(rc, BASS_MORPH);
    expect(result.outcome).toBe('completed');
    const attemptId = attemptIdOf(rc.ctx.runId, BASS_MORPH, 1);
    const take = at(startCalls(rc), 0);
    const dir = path.join(rc.ctx.projectDir, 'execution', 'segments', 'bass_morph', 'attempts', attemptId);
    expect(take.takeId).toBe(attemptId);
    expect(take.editorTitle).toBe(`Krate Demo ${attemptId}`);
    expect(take.process).toEqual({ ...rc.ctx.cfg.process, pacing: 'realtime' });
    expect(take.env).toBe(rc.ctx.request.env);
    expect(take.env).not.toBe(process.env);
    expect(take.configuration).toBe(rc.ctx.cfg.capture);
    expect(take.host).toBe(at(rc.ctx.sessions, 0).host);
    const files = [take.paths.video, take.paths.wav, take.paths.record, take.paths.log];
    expect(new Set(files).size).toBe(4);
    for (const file of files) {
      expect(path.isAbsolute(file)).toBe(true);
      expect(path.dirname(file)).toBe(dir);
    }
    expect(fs.existsSync(path.join(dir, 'capture-record.json'))).toBe(true);
  });

  it('seeds and zoomSeed passed unchanged', async () => {
    const seen: unknown[] = [];
    const rc0 = await makeRunContext(temp.path, {
      cfg: {
        seeds: [{ relativePath: 'settings/editor.json', content: '{"lastOpened":0}', sessionStartKeys: ['lastOpened'] }],
        zoomSeed: { relativePath: 'settings/zoom.json', key: 'zoom', steps: [1, 1.25, 1.5, 2] },
      },
    });
    const rc = track({ ...rc0, ctx: { ...rc0.ctx, deps: { ...rc0.ctx.deps, openHost: (options) => {
      seen.push(options);
      return rc0.host.openHost(options);
    } } } });
    await prepareTestRun(rc);
    const session = await driveEngine(openSession(rc.ctx));
    expect(seen).toHaveLength(1);
    const options = at(seen, 0) as { seeds?: unknown; zoomSeed?: unknown; env?: unknown; recordDir?: string;
      workDir?: string; modulePath?: string; hostExe?: string };
    expect(options.seeds).toBe(rc.ctx.cfg.seeds);
    expect(options.zoomSeed).toBe(rc.ctx.cfg.zoomSeed);
    expect(options.env).toBe(rc.ctx.request.env);
    expect(options.modulePath).toBe(rc.ctx.bundlePath);
    expect(options.hostExe).toBe(rc.ctx.request.hostExe);
    const sessionDir = path.join(rc.ctx.projectDir, 'execution', 'runs', rc.ctx.runId, 'host-sessions', '1');
    expect(options.recordDir).toBe(path.join(sessionDir, 'record'));
    expect(options.workDir).toBe(path.join(sessionDir, 'work'));
    expect(session.number).toBe(1);
    expect(session.ready?.method).toBe('host.ready');
    expect(eventsOf(rc, 'host_started')).toEqual([expect.objectContaining({ hostSessionNumber: 1 })]);
  });
});

// ---- SC-025, FR-025: the live action ------------------------------------------------------------------------------

describe('the take poll (FR-025)', () => {
  /**
   * the_mass on a host whose k-th `stats()` takes `roundTripMs(k)`: the most time between two questions and between two
   * answers in the content.
   */
  async function maxGaps(roundTripMs: (k: number) => number): Promise<{ asked: number; answered: number }> {
    const asks: number[] = [];
    const looks: number[] = [];
    const rc = await context({
      wrapHost: wrapWith((host) => ({
        stats: async () => {
          const wait = roundTripMs(asks.length);
          asks.push(systemClock.now());
          await new Promise<void>((resolve) => {
            systemClock.setTimeout(resolve, wait);
          });
          const stats = await host.stats();
          looks.push(systemClock.now());
          return stats;
        },
      })),
    });
    // The fake clock moves 1 ms at a time: `driveEngine`'s 10 ms steps would hide what the period really is.
    let from = Number.POSITIVE_INFINITY;
    const running = runSegmentWithRetries(rc.ctx, THE_MASS);
    const settled = { done: false };
    void running.finally(() => {
      settled.done = true;
    });
    while (!settled.done) {
      await vi.advanceTimersByTimeAsync(1);
      await settleEngine(2);
      if (eventsOf(rc, 'take_started').length > 0) from = Math.min(from, systemClock.now());
    }
    expect((await running).outcome).toBe('completed');
    const to = rc.capture.calls.find((c) => c.method === 'finish')?.atMs ?? Number.NaN;
    const max = (times: readonly number[]): number => {
      const during = times.filter((ms) => ms > from && ms <= to);
      const gaps = during.slice(1).map((ms, i) => ms - at(during, i));
      expect(gaps.length).toBeGreaterThan(400); // the_mass has 5.5 s of content
      return Math.max(...gaps);
    };
    return { asked: max(asks), answered: max(looks) };
  }

  it('looks at the processed sample at least every 10 ms, the round trip included', async () => {
    expect((await maxGaps(() => 4)).answered).toBeLessThanOrEqual(10);
  });

  it('polls at least every 10 ms when an answer of the host takes longer than that', async () => {
    const { asked, answered } = await maxGaps((k) => (k % 50 === 49 ? 30 : 1));
    expect(asked).toBeLessThanOrEqual(10);
    expect(answered).toBeLessThanOrEqual(10);
  });
});

describe('the live load_preset', () => {
  it('late preset fails and later actions unrun', async () => {
    const rc = await context({ host: { presetLoadDelayMs: 400 } });
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'action_failed', path: '/segments/2/actions/0' });
    expect(result.attempts).toHaveLength(1); // action_failed is never retried
    const log = logOf(result);
    expect(log.actions.map((a) => a.status)).toEqual(['failed', ...Array<string>(6).fill('not_run')]);
    expect(log.uploads.map((u) => u.result === 'not_sent' ? 'not_sent' : 'sent')).toEqual(['sent', 'not_sent']);
    const fake = fakeAt(rc);
    // No upload holds a later action's item: the one upload is piece 0, which is empty for glide_line.
    expect(fake.uploads).toHaveLength(1);
    expect(at(fake.uploads, 0).entries).toHaveLength(0);
    const sent = methods(fake);
    const afterLoad = sent.slice(sent.lastIndexOf('preset.load') + 1).filter((m) => m !== 'process.stats');
    expect(afterLoad.slice(0, 2)).toEqual(['schedule.clear', 'transport.panic']);
  });

  it('late live action is not issued', async () => {
    let target: number | null = null;
    let jumped = false;
    const jumpSamples = msToSamples(60, RATE);
    const rc = await context({
      wrapHost: wrapWith((host) => ({
        stats: async () => {
          const stats = await host.stats();
          const loop = Number(stats.samples);
          if (target !== null && !jumped && loop >= target - 256) {
            jumped = true;
            return { ...stats, samples: target + jumpSamples };
          }
          return stats;
        },
      })),
    });
    const result = await runSegment(rc, GLIDE_LINE, () => {
      const take = eventsOf(rc, 'take_started')[0];
      if (take !== undefined) target = take.contentStartSample;
    });
    expect(result.failure).toMatchObject({ category: 'action_failed', path: '/segments/2/actions/0' });
    const sent = methods(fakeAt(rc));
    expect(sent.slice(sent.indexOf('process.start'))).not.toContain('preset.load');
    const live = at(logOf(result).actions, 0).live;
    expect(Object.keys(live ?? {})).toEqual(['latenessMs']);
    expect(live?.latenessMs).toBeGreaterThan(50);
    expect(logOf(result).actions.slice(1).every((a) => a.status === 'not_run')).toBe(true);
  });

  it('next piece schedule_in_past', async () => {
    let uploads = 0;
    let atRefusal = 0;
    const rc = await context({
      wrapHost: wrapWith((host) => ({
        uploadSchedule: (items, o) => {
          uploads += 1;
          if (uploads === 2) atRefusal = fakeAt(rc).received.length;
          return uploads === 2
            ? Promise.reject(new HostAdapterError('schedule_in_past', 'refused by the test', { path: '/params/baseSample' }))
            : host.uploadSchedule(items, o);
        },
      })),
    });
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.failure).toMatchObject({ category: 'action_failed', path: '/segments/2/actions/0' });
    const log = logOf(result);
    expect(at(log.uploads, 1).result).toEqual({ refused: { name: 'schedule_in_past', message: 'refused by the test' } });
    expect(log.actions.slice(1).every((a) => a.status === 'not_run')).toBe(true);
    // The same bars as the late preset: the host got no later action's item, and the cleanup starts with these two.
    const fake = fakeAt(rc);
    expect(uploads).toBe(2);
    expect(fake.uploads).toHaveLength(1);
    expect(at(fake.uploads, 0).entries).toHaveLength(0);
    expect(methods(fake, atRefusal).filter((m) => m !== 'process.stats').slice(0, 2))
      .toEqual(['schedule.clear', 'transport.panic']);
  });

  it('in-time preset runs later actions', async () => {
    const rc = await context({ host: { presetLoadDelayMs: 100 } });
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    const log = logOf(result);
    expect(log.actions.every((a) => a.status === 'ok')).toBe(true);
    const live = at(log.actions, 0).live;
    expect(live).toMatchObject({ issueSample: expect.any(Number) as unknown, issuedAt: expect.any(String) as unknown,
      completedAt: expect.any(String) as unknown, completionSample: expect.any(Number) as unknown });
    expect(live?.latenessMs).toBeLessThanOrEqual(50);
    const cs = log.take?.contentStartSample ?? Number.NaN;
    expect(live?.issueSample).toBeGreaterThanOrEqual(cs);
    expect(live?.completionSample).toBeGreaterThan(live?.issueSample ?? Number.POSITIVE_INFINITY);
    expect(live?.completionSample).toBeLessThanOrEqual(cs + msToSamples(300, RATE));
    expect(log.uploads.map((u) => typeof u.result === 'object' && 'accepted' in u.result)).toEqual([true, true]);
  });
});

// ---- FR-026, SC-026: markers and audible intervals ---------------------------------------------------------------

describe('take content', () => {
  it('marker effective sample after a delayed live action', async () => {
    const demo = profundumDemo();
    const glide = at(segmentsOf(demo), GLIDE_LINE);
    const actions = glide.actions as Json[];
    // load_preset at 0, a marker 100 ms later, the rest of the 300 ms wait after it.
    glide.actions = [at(actions, 0), { type: 'wait', durationMs: 100 }, { type: 'capture_marker', marker: 'after_load' },
      { type: 'wait', durationMs: 200 }, ...actions.slice(2)];
    const rc = await context({ demo, host: { presetLoadDelayMs: 190 } });
    const seg = at(rc.ctx.compiled.segments, GLIDE_LINE);
    const marker = at(seg.markers, 0);
    expect(marker.holdable).toBe(false);
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.outcome).toBe('completed');
    const log = logOf(result);
    const cs = log.take?.contentStartSample ?? Number.NaN;
    const completion = at(log.actions, 0).live?.completionSample ?? Number.NaN;
    expect(completion).toBeGreaterThan(cs + msToSamples(100, RATE));
    const content = at(finishCalls(rc), 0);
    expect(at(content.markers, 0)).toEqual({ path: marker.path, marker: 'after_load', sample: completion });
    const logged = log.actions.find((a) => a.path === marker.path);
    expect(logged?.sample).toBe(marker.sample);
    expect(logged?.live).toEqual({ effectiveSample: completion, delayedBy: completion - (cs + marker.sample) });
  });

  it('a marker with no earlier live action keeps its sample', async () => {
    const rc = await context();
    const result = await runSegment(rc, THE_MASS);
    const seg = at(rc.ctx.compiled.segments, THE_MASS);
    const marker = at(seg.markers, 0);
    const cs = logOf(result).take?.contentStartSample ?? Number.NaN;
    expect(at(finishCalls(rc), 0).markers).toEqual([{ path: marker.path, marker: marker.marker, sample: cs + marker.sample }]);
    expect(logOf(result).actions.find((a) => a.path === marker.path)?.live)
      .toEqual({ effectiveSample: cs + marker.sample, delayedBy: 0 });
  });

  it('audible intervals default', async () => {
    const rc = await context();
    const result = await runSegment(rc, BASS_MORPH);
    const seg = at(rc.ctx.compiled.segments, BASS_MORPH);
    const cs = logOf(result).take?.contentStartSample ?? Number.NaN;
    const content = at(finishCalls(rc), 0);
    expect(rc.ctx.cfg.audibleWindowMs).toBe(250);
    expect(content.audibleIntervals).toEqual(audibleIntervals(seg, cs, RATE, 250));
    expect(content.audibleIntervals.length).toBeGreaterThan(0);
    expect(content.contentEndSample).toBe(cs + seg.durationSamples);
    expect(content.visibleChanges).toEqual([]);
  });

  // Phase 18 SC-012a: window 0 asks for one audible window in a segment with a note.
  it('sound expected: a note and window 0', async () => {
    const rc = await context({ cfg: { audibleWindowMs: 0 } });
    expect((await runSegment(rc, BASS_MORPH)).outcome).toBe('completed');
    const content = at(finishCalls(rc), 0);
    expect(content.audibleIntervals).toEqual([]);
    expect(content.soundExpected).toBe(true);
  });

  it('sound expected: never with a note and window 250', async () => {
    const rc = await context();
    expect((await runSegment(rc, BASS_MORPH)).outcome).toBe('completed');
    expect(Object.hasOwn(at(finishCalls(rc), 0), 'soundExpected')).toBe(false);
  });

  it('sound expected: never without a note, window 0', async () => {
    const demo = profundumDemo();
    const mass = at(segmentsOf(demo), THE_MASS);
    mass.actions = (mass.actions as Json[]).filter((a) => a.type !== 'midi');
    const rc = await context({ demo, cfg: { audibleWindowMs: 0 } });
    expect(at(rc.ctx.compiled.segments, THE_MASS).midi).toHaveLength(0);
    expect((await runSegment(rc, THE_MASS)).outcome).toBe('completed');
    const content = at(finishCalls(rc), 0);
    expect(content.audibleIntervals).toEqual([]);
    expect(Object.hasOwn(content, 'soundExpected')).toBe(false);
  });

  it('sound expected: the run configuration has no new member', () => {
    const schema = JSON.parse(fs.readFileSync(new URL('../../contracts/execution/run-configuration.schema.json',
      import.meta.url), 'utf8')) as { properties: Json };
    expect(Object.keys(schema.properties)).toEqual(['schemaVersion', 'process', 'capture', 'seeds', 'zoomSeed', 'retries',
      'audibleWindowMs']);
  });
});

// ---- FR-006: the rehash ------------------------------------------------------------------------------------------

describe('rehash', () => {
  it('rehash first in every attempt', async () => {
    const rc = await context();
    const session = await driveEngine(openSession(rc.ctx));
    const fake = fakeAt(rc);
    const mark = fake.received.length;
    fs.appendFileSync(rc.ctx.demoFilePath, '\n');
    const attemptId = attemptIdOf(rc.ctx.runId, 0, 1);
    const result = await driveEngine(runAttempt(rc.ctx, session, at(rc.ctx.compiled.segments, 0), attemptId, 1));
    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'precondition_failed', reason: 'demo_file_changed',
      path: '/segments/0' });
    expect(result.log).toBeNull();
    expect(fake.received.length).toBe(mark);
    expect(fs.existsSync(path.join(rc.ctx.projectDir, 'execution', 'segments', 'the_mass', 'attempts', attemptId)))
      .toBe(false);
    expect(eventsOf(rc, 'segment_started')).toHaveLength(0);
  });

  it('a changed file ends the segment not_run, run-ending', async () => {
    const rc = await context();
    fs.appendFileSync(rc.ctx.demoFilePath, '\n');
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('not_run');
    expect(result.runEnding).toBe(true);
    expect(result.failure).toMatchObject({ category: 'precondition_failed', reason: 'demo_file_changed' });
    expect(startCalls(rc)).toHaveLength(0);
  });
});

// ---- SC-020, attempt level: abort and pause -------------------------------------------------------------------------

describe('abort and pause', () => {
  function timedHost(log: { method: string; atMs: number }[]): (host: HostAdapter) => HostAdapter {
    return wrapWith((host) => ({
      clearSchedule: () => {
        log.push({ method: 'clearSchedule', atMs: performance.now() });
        return host.clearSchedule();
      },
      panic: () => {
        log.push({ method: 'panic', atMs: performance.now() });
        return host.panic();
      },
    }));
  }

  it('abort mid-take', async () => {
    const calls: { method: string; atMs: number }[] = [];
    const rc = await context({ wrapHost: timedHost(calls) });
    const first = await runSegment(rc, THE_MASS);
    expect(first.outcome).toBe('completed');
    const media = path.join(rc.ctx.projectDir, 'media', 'segments', 'the_mass');
    const before = listing(media);
    const entriesBefore = JSON.stringify(rc.ctx.pm.entries());
    const abort: { at: number | null } = { at: null };
    const second = await runSegment(rc, THE_MASS, () => {
      if (abort.at === null && eventsOf(rc, 'take_started').length === 2) {
        const cs = at(eventsOf(rc, 'take_started'), 1).contentStartSample;
        if (fakeAt(rc).core.sampleClock().loopSample > cs + msToSamples(1000, RATE)) {
          abort.at = performance.now();
          rc.ctx.control.requestAbort('user');
        }
      }
    });
    expect(second.outcome).toBe('aborted');
    expect(at(second.attempts, 0).outcome).toBe('aborted');
    const after = calls.filter((c) => abort.at !== null && c.atMs >= abort.at);
    expect(after.slice(0, 2).map((c) => c.method)).toEqual(['clearSchedule', 'panic']);
    expect(at(after, 1).atMs - (abort.at ?? 0)).toBeLessThanOrEqual(1000);
    expect(fakeAt(rc).soundingNotes()).toHaveLength(0);
    expect(IN_PROGRESS).not.toContain(rc.capture.status().state);
    expect(listing(media)).toEqual(before);
    expect(JSON.stringify(rc.ctx.pm.entries())).toBe(entriesBefore);
    const log = logOf(second);
    expect(log.outcome).toBe('aborted');
    expect(log.cleanup.captureStopped.result).toBe('ok');
  });

  it('abort while capture.start is pending', async () => {
    const calls: { method: string; atMs: number }[] = [];
    const rc = await context({ wrapHost: timedHost(calls), capture: { attempts: [{ startDelayMs: 5000 }] } });
    const abort: { at: number | null } = { at: null };
    let mark = 0;
    const result = await runSegment(rc, THE_MASS, () => {
      if (abort.at === null && rc.capture.calls.some((c) => c.method === 'start')) {
        abort.at = performance.now();
        mark = fakeAt(rc).received.length;
        rc.ctx.control.requestAbort('user');
      }
    });
    expect(result.outcome).toBe('aborted');
    const after = calls.filter((c) => abort.at !== null && c.atMs >= abort.at);
    expect(after.slice(0, 2).map((c) => c.method)).toEqual(['clearSchedule', 'panic']);
    expect(at(after, 1).atMs - (abort.at ?? 0)).toBeLessThanOrEqual(1000);
    expect(rc.capture.calls.some((c) => c.method === 'abort')).toBe(true);
    const sent = methods(fakeAt(rc), mark);
    expect(sent).not.toContain('schedule.upload');
    expect(sent).not.toContain('preset.load');
    expect(at(result.attempts, 0).log?.capture?.category).toBe('aborted');
  });

  it('pause while capture.start is pending', async () => {
    const rc = await context({ capture: { attempts: [{ startDelayMs: 5000 }] } });
    let paused = false;
    let continued = false;
    const result = await runSegment(rc, THE_MASS, () => {
      if (!paused && rc.capture.calls.some((c) => c.method === 'start')) {
        paused = true;
        rc.ctx.control.requestPause();
      }
      if (paused && !continued && eventsOf(rc, 'paused').length === 1) {
        continued = true;
        rc.ctx.control.requestContinue();
      }
    });
    expect(result.outcome).toBe('completed');
    expect(result.attempts.map((a) => [a.outcome, a.countsAsRetry])).toEqual([['paused', false], ['completed', false]]);
    expect(at(fakeAt(rc).uploads, 0).baseSample).toBeDefined();
    expect(eventsOf(rc, 'continued')).toEqual([expect.objectContaining({ segmentId: 'the_mass',
      nextAttemptId: attemptIdOf(rc.ctx.runId, 0, 2) })]);
  });

  it('pause mid-take', async () => {
    const rc = await context();
    const session = await driveEngine(openSession(rc.ctx));
    const attemptId = attemptIdOf(rc.ctx.runId, BASS_MORPH, 1);
    let paused = false;
    const result = await driveEngine(runAttempt(rc.ctx, session, at(rc.ctx.compiled.segments, BASS_MORPH), attemptId,
      1), () => {
      const take = eventsOf(rc, 'take_started')[0];
      if (!paused && take !== undefined
        && fakeAt(rc).core.sampleClock().loopSample > take.contentStartSample + msToSamples(500, RATE)) {
        paused = true;
        rc.ctx.control.requestPause();
      }
    });
    expect(result.outcome).toBe('paused');
    expect(result.log?.capture?.category).toBe('aborted');
    expect(result.log?.outcome).toBe('aborted');
    expect(fs.existsSync(path.join(rc.ctx.projectDir, 'media', 'segments', 'bass_morph'))).toBe(false);
    expect(rc.ctx.pm.entries().filter((e) => e.key === 'bass_morph')).toEqual([]);
    expect(fakeAt(rc).soundingNotes()).toHaveLength(0);
    expect(fakeAt(rc).stateHash()).toBe(session.baselineSha256);
  });

  it('abort during promotion', async () => {
    let armed = false;
    let rcRef: TestRunContext | undefined = undefined;
    const base = nodeEngineFs;
    const rc = await context({
      deps: {
        fs: {
          ...base,
          rename: async (from, to) => {
            if (armed && to.includes('.prev-')) rcRef?.ctx.control.requestAbort('user');
            await base.rename(from, to);
          },
        },
      },
    });
    rcRef = rc;
    expect((await runSegment(rc, THE_MASS)).outcome).toBe('completed');
    const media = path.join(rc.ctx.projectDir, 'media', 'segments', 'the_mass');
    const logFile = path.join(rc.ctx.projectDir, 'execution', 'segments', 'the_mass', 'execution-log.json');
    const before = listing(media);
    const logBefore = sha256Hex(fs.readFileSync(logFile));
    const entriesBefore = JSON.stringify(rc.ctx.pm.entries());
    armed = true;
    const second = await runSegment(rc, THE_MASS);
    expect(second.outcome).toBe('aborted');
    expect(listing(media)).toEqual(before);
    expect(sha256Hex(fs.readFileSync(logFile))).toBe(logBefore);
    expect(JSON.stringify(rc.ctx.pm.entries())).toBe(entriesBefore);
    expect([...listing(path.dirname(logFile)).keys()].filter((f) => f.includes('.prev-'))).toEqual([]);
    expect([...before.keys()].length).toBe(2);
  });
});

