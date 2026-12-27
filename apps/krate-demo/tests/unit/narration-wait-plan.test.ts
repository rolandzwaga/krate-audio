// The live plan of a segment with a narration wait (specs/krate-demo-phase22/plan.md section 3.3, PD5; spec FR-011, FR-013,
// FR-014, FR-016, FR-017, SC-007, SC-008; tasks.md T050): `planNarration` with the real live rule and the real `compile`.
// The limits are written out here. What a segment without a narration wait gets is compared with the kept copy of the
// arithmetic in tests/helpers/old-hold-plan.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { applyHolds } from '../../src/engine/apply-holds.ts';
import { compile } from '../../src/engine/compile.ts';
import type { CompiledSegment } from '../../src/engine/compile.ts';
import { planNarration } from '../../src/engine/narration-plan.ts';
import type { RunNarration } from '../../src/engine/narration-plan.ts';
import { judgeSegments, layOut } from '../../src/narration/fit.ts';
import type { SegmentLog } from '../../src/narration/fit.ts';
import { planLiveHolds } from '../../src/narration/holds.ts';
import type { FitSegment, NarrationTiming, SegmentFacts, VoiceState, VoiceTiming, VoiceTimings } from '../../src/narration/index.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo } from '../../src/validator/gate.ts';
import { narrationWaitOf, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { ResolvedSegment, SegmentHold } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment } from '../../src/validator/types.ts';
import { seededRandom } from '../helpers/capture-frames.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';
import { fixtureImporter } from '../helpers/fixture-importer.ts';
import { oldJudgeSegments, oldPlanLiveHolds } from '../helpers/old-hold-plan.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p22-wait-plan-');
const CATALOG = indexCatalog(exampleSnapshot());

const wait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs });
const narrationWait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs, untilNarrationEnds: true });
const marker = (id: string): DemoFileAction => ({ type: 'capture_marker', marker: id });
const set = (value: number): DemoFileAction => ({ type: 'set_parameter', parameterId: 'filter.cutoff', value });
const ramp = (value: number, rampDurationMs: number): DemoFileAction =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value, rampDurationMs });
const note = (durationMs: number, pitch = 60): DemoFileAction =>
  ({ type: 'midi', action: 'play_note', note: pitch, velocity: 100, durationMs });
const loadPreset: DemoFileAction = { type: 'load_preset', presetId: 'preset.bass.round' };

// ---- One plan --------------------------------------------------------------------------------------------------------

interface SegmentInput { readonly id: string; readonly startTimeMs: number; readonly actions: readonly DemoFileAction[] }

/** The issued result for a file of these segments, and its bytes. */
function validatedOf(segments: readonly SegmentInput[]): { readonly validated: ValidatedDemo; readonly bytes: Uint8Array } {
  const files = segments.map(({ id, startTimeMs, actions }) => oneSegmentFile(actions, {
    segment: { id, startTimeMs, narrationSegmentId: `${id}_voice` },
    narration: { id: `${id}_voice`, demoSegmentId: id },
  }));
  const membersOf = (key: 'segments' | 'narration'): unknown[] => files.flatMap((f) => f[key] as unknown[]);
  const bytes = demoBytes({ ...files[0], targetDurationMs: 60_000, segments: membersOf('segments'),
    narration: membersOf('narration') });
  const { report, validated } = validateDemo(bytes, exampleContext());
  expect(report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (validated === undefined) throw new Error('not issued');
  return { validated, bytes };
}

const voiceOf = (id: string, durationMs: number, state: VoiceState = 'current'): VoiceTiming =>
  ({ narrationSegmentId: `${id}_voice`, demoSegmentId: id, state, sha256: 'c'.repeat(64), durationMs });

/** `planNarration` with the real live rule; `facts` is what the importer was given. */
function planOf(validated: ValidatedDemo, voices: VoiceTimings): RunNarration & { readonly facts: readonly SegmentFacts[] } {
  let facts: readonly SegmentFacts[] = [];
  const importer = fixtureImporter({ members: {
    planHolds: (segments, v) => {
      facts = segments;
      return planLiveHolds(segments, v, { voiceFirst: true });
    },
  } });
  return { ...planNarration(importer, validated, validated.document, voices), facts };
}

async function compiledOf({ validated, bytes }: ReturnType<typeof validatedOf>,
  holds: RunNarration['holds'] = new Map()): Promise<readonly CompiledSegment[]> {
  const demoFilePath = path.join(temp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { sampleRate, blockSize } = validated.runConfiguration;
  return (await compile(validated, { demoFilePath, sampleRate, blockSize, holds })).segments;
}

/** A compiled form's own moment in ms; the forms without one do not come from a demo file. */
const atMsOf = (form: object | undefined): number =>
  (form !== undefined && 'atMs' in form && typeof form.atMs === 'number' ? form.atMs : NaN);

/** The compiled moment, in ms, of everything that belongs to an action after `after`: `[path, what, ms]`. */
function momentsAfter(segment: CompiledSegment, after: number): readonly (readonly [string, string, number])[] {
  return [
    ...segment.transitions.map((t) => [t.path, 'transition', atMsOf(t)] as const),
    ...segment.midi.map((m) => [m.path, 'midi', atMsOf(m)] as const),
    ...segment.liveActions.map((a) => [a.path, 'live', a.atMs] as const),
    ...segment.markers.map((m) => [m.path, 'marker', m.atMs] as const),
  ].filter(([p]) => Number(p.split('/')[4]) > after);
}

/** One segment `a`, planned with a voice of `voiceMs` and compiled without and with its holds. */
async function heldBy(actions: readonly DemoFileAction[], voiceMs: number): Promise<{
  readonly plan: RunNarration; readonly timing: NarrationTiming | undefined;
  readonly plain: CompiledSegment; readonly held: CompiledSegment;
}> {
  const file = validatedOf([{ id: 'a', startTimeMs: 0, actions }]);
  const plan = planOf(file.validated, new Map([['a', voiceOf('a', voiceMs)]]));
  const [plain] = await compiledOf(file);
  const [held] = await compiledOf(file, plan.holds);
  if (plain === undefined || held === undefined) throw new Error('one segment expected');
  return { plan, timing: plan.timings.get('a'), plain, held };
}

const movedBy = (moments: ReturnType<typeof momentsAfter>, ms: number): ReturnType<typeof momentsAfter> =>
  moments.map(([p, what, atMs]) => [p, what, atMs + ms] as const);

describe('five voices (SC-007)', () => {
  // The wait ends at 5000 ms, and its end is the only hold point before the sound.
  const ACTIONS = [set(0.4), narrationWait(5000), loadPreset, wait(400), note(500), ramp(0.9, 1000), wait(3000),
    marker('heard'), set(0.5), wait(1000)];

  it.each([[4000, 0], [4700, 0], [4701, 1], [9000, 4300], [14_700, 10_000]])('%i ms add %i ms', async (voiceMs, added) => {
    const { plan, timing, plain, held } = await heldBy(ACTIONS, voiceMs);
    const holds: readonly SegmentHold[] = added === 0 ? [] : [{ actionIndex: 1, holdMs: added }];
    expect(timing).toMatchObject({ source: 'voice', voiceDurationMs: voiceMs, holds });
    expect(plan.warnings.size).toBe(0);
    // The log keeps the full list: the fit reads its markers from it.
    expect(timing?.holdPoints).toEqual([
      { actionIndex: 1, marker: null }, { actionIndex: 3, marker: null }, { actionIndex: 7, marker: 'heard' },
      { actionIndex: null, marker: null },
    ]);

    const later = momentsAfter(plain, 1);
    expect(later.map(([, what]) => what).sort()).toEqual(['live', 'marker', 'midi', 'transition', 'transition']);
    expect(momentsAfter(held, 1)).toEqual(movedBy(later, added));
    expect(held.durationMs).toBe(plain.durationMs + added);
    expect(atMsOf(held.transitions[0]), 'the action before the wait stays').toBe(0);
  });

  it('14701 ms: a misfit with the numbers, no hold and the file\'s own timing', async () => {
    const { plan, timing, plain, held } = await heldBy(ACTIONS, 14_701);
    expect(timing).toMatchObject({ source: 'file', reason: 'live_bound', holds: [] });
    expect(plan.holds.size).toBe(0);
    expect([...plan.warnings]).toEqual([['a', {
      name: 'narration_does_not_fit', segmentId: 'a',
      message: 'the narration needs 15001 ms, the segment has 5000 ms and live holds can add 10000 ms: '
        + "recorded with the file's timing",
    }]]);
    expect(held).toEqual(plain);
  });

  it('a second point before the wait: 4300 ms are split 2150 / 2150', async () => {
    const actions = [wait(2000), set(0.4), narrationWait(3000), note(500), wait(3000)];
    const { timing, plain, held } = await heldBy(actions, 9000);
    expect(timing?.holds).toEqual([{ actionIndex: 0, holdMs: 2150 }, { actionIndex: 2, holdMs: 2150 }]);
    expect(momentsAfter(held, 2)).toEqual(movedBy(momentsAfter(plain, 2), 4300));
    expect(atMsOf(held.transitions[0])).toBe(2000 + 2150);
  });

  it('two points before the sound can take 20000 ms', async () => {
    const actions = [wait(2000), set(0.4), narrationWait(3000), note(500), wait(3000)];
    expect((await heldBy(actions, 24_700)).timing?.holds.map((h) => h.holdMs)).toEqual([10_000, 10_000]);
    expect((await heldBy(actions, 24_701)).timing).toMatchObject({ reason: 'live_bound', holds: [] });
  });
});

describe('which wait and which moment (FR-013, PD5)', () => {
  it('the gap and the content after the wait give no room, and every segment gets the 300 ms, also the last', () => {
    const actions = [narrationWait(5000), note(500), wait(5000)];
    const { validated } = validatedOf([
      { id: 'a', startTimeMs: 0, actions }, { id: 'b', startTimeMs: 20_000, actions },
    ]);
    const { timings } = planOf(validated, new Map([['a', voiceOf('a', 5000)], ['b', voiceOf('b', 5000)]]));
    expect([...timings.values()].map((t) => t.holds)).toEqual([[{ actionIndex: 0, holdMs: 300 }], [{ actionIndex: 0, holdMs: 300 }]]);
  });

  it('the wait is the last action: its end is the segment\'s end, and the 300 ms count there too', () => {
    const { validated } = validatedOf([{ id: 'a', startTimeMs: 0, actions: [wait(2000), set(0.4), narrationWait(3000)] }]);
    const plan = planOf(validated, new Map([['a', voiceOf('a', 5000)]]));
    expect(plan.facts[0]?.narrationWait).toEqual({ actionIndex: 2, endMs: 5000, isLastAction: true });
    expect(plan.timings.get('a')?.holds).toEqual([{ actionIndex: 0, holdMs: 150 }, { actionIndex: null, holdMs: 150 }]);
  });

  it('two narration waits: the first decides, the second adds nothing', async () => {
    const actions = [narrationWait(3000), note(500), wait(2500), narrationWait(1000), set(0.4), wait(500)];
    const { timing, plain, held } = await heldBy(actions, 6000);
    expect(timing?.holds).toEqual([{ actionIndex: 0, holdMs: 3300 }]);
    expect(momentsAfter(held, 0)).toEqual(movedBy(momentsAfter(plain, 0), 3300));
  });

  it('a marker at the end of the wait does not take its place: the marker moves too', async () => {
    const { timing, plain, held } = await heldBy([narrationWait(5000), marker('ready'), wait(100), note(500), wait(2500)], 5000);
    expect(timing?.holdPoints).toContainEqual({ actionIndex: 0, marker: null });
    expect(timing?.holds).toEqual([{ actionIndex: 0, holdMs: 300 }]);
    expect(plain.markers.map((m) => m.atMs)).toEqual([5000]);
    expect(held.markers.map((m) => m.atMs)).toEqual([5300]);
  });

  it("an action after the wait at the segment's last moment moves", async () => {
    const { timing, plain, held } = await heldBy([narrationWait(5000), set(0.9)], 5000);
    expect(timing?.holdPoints).toEqual([{ actionIndex: 0, marker: null }, { actionIndex: null, marker: null }]);
    expect(timing?.holds).toEqual([{ actionIndex: 0, holdMs: 300 }]);
    expect([atMsOf(plain.transitions[0]), atMsOf(held.transitions[0])]).toEqual([5000, 5300]);
    expect(held.durationMs).toBe(5300);
  });
});

describe('without a current voice', () => {
  it('the flag alone changes nothing (FR-011)', async () => {
    const files = [narrationWait(5000), wait(5000)].map((first) =>
      validatedOf([{ id: 'a', startTimeMs: 0, actions: [set(0.4), first, note(500), wait(3000), marker('heard'), wait(500)] }]));
    const resolved = files.map(({ validated: { document, runConfiguration, pluginFacts } }) => {
      const source = document.segments[0];
      if (source === undefined) throw new Error('one segment expected');
      return resolveSegment(source, 0, CATALOG, releaseModel(runConfiguration, pluginFacts));
    });
    const withoutFlag = (r: ResolvedSegment | undefined): unknown =>
      ({ ...r, actions: r?.actions.map((a) => Object.fromEntries(Object.entries(a).filter(([k]) => k !== 'untilNarrationEnds'))) });
    expect(resolved[0]).not.toEqual(resolved[1]);
    expect(withoutFlag(resolved[0])).toEqual(withoutFlag(resolved[1]));

    const compiled: (readonly CompiledSegment[])[] = [];
    for (const file of files) {
      const { holds } = planOf(file.validated, new Map([['a', { narrationSegmentId: 'a_voice', demoSegmentId: 'a', state: 'missing' }]]));
      expect(holds.size).toBe(0);
      compiled.push(await compiledOf(file, holds));
    }
    expect(compiled[0]).toEqual(compiled[1]);
  });

  // An object, so that a new state is a type error here until it is judged too.
  const NOT_CURRENT: Readonly<Record<Exclude<VoiceState, 'current'>, true>> = { missing: true, stale: true, unusable: true };
  it.each(Object.keys(NOT_CURRENT) as (keyof typeof NOT_CURRENT)[])("a voice that is not current: %s (FR-016)", (state) => {
    const { validated } = validatedOf([{ id: 'a', startTimeMs: 0, actions: [narrationWait(5000), note(500), wait(3000)] }]);
    const plan = planOf(validated, new Map([['a', voiceOf('a', 12_000, state)]]));
    expect(plan.timings.get('a')).toMatchObject({ source: 'file', reason: 'no_current_voice', voiceState: state, holds: [] });
    expect(plan.holds.size).toBe(0);
    expect(plan.warnings.size).toBe(0);
  });
});

// ---- Random segments -------------------------------------------------------------------------------------------------

const PER_FILE = 50;
const FILES = 20;
/** The release the validator assumes, and the time an action like `load_preset` needs. */
const RELEASE_MS = 2000;
const SETTLE_MS = 300;

interface Random {
  readonly int: (from: number, to: number) => number;
  readonly chance: (share: number) => boolean;
}

function randomOf(seed: number): Random {
  const next = seededRandom(seed);
  return { int: (from, to) => from + Math.floor(next() * (to - from + 1)), chance: (share) => next() < share };
}

/** A valid segment: with `withWait` its wait `untilNarrationEnds` is quiet at its end, and is any place in the segment. */
function randomActions({ int, chance }: Random, withWait: boolean): readonly DemoFileAction[] {
  const actions: DemoFileAction[] = [];
  let cursorMs = 0;
  let busyUntilMs = 0;
  let rampUntilMs = 0;
  let markers = 0;
  let pitch = 36;
  const waitFor = (ms: number, untilNarrationEnds = false): void => {
    actions.push(untilNarrationEnds ? narrationWait(ms) : wait(ms));
    cursorMs += ms;
  };
  const mark = (): void => {
    markers += 1;
    actions.push(marker(`m${String(markers)}`));
  };
  const step = (): void => {
    const kind = int(0, 5);
    if (kind === 0) mark();
    if (kind === 1) {
      const ms = int(50, 1500);
      pitch += 1;
      actions.push(note(ms, pitch));
      busyUntilMs = Math.max(busyUntilMs, cursorMs + ms + RELEASE_MS);
    }
    if (kind === 2 && cursorMs >= rampUntilMs) {
      const ms = int(10, 1500);
      actions.push(ramp(int(1, 9) / 10, ms));
      rampUntilMs = cursorMs + ms;
      busyUntilMs = Math.max(busyUntilMs, rampUntilMs);
    }
    if (kind === 3 && cursorMs >= busyUntilMs) {
      actions.push(loadPreset);
      busyUntilMs = cursorMs + SETTLE_MS;
      waitFor(SETTLE_MS);
    }
    if (kind >= 4) waitFor(int(50, 2500));
  };

  for (let n = int(0, 5); n > 0; n -= 1) step();
  waitFor(Math.max(int(1000, 6000), busyUntilMs - cursorMs), withWait);
  if (chance(0.4)) mark(); // at the wait's end
  for (let n = int(0, 5); n > 0; n -= 1) step();
  if (withWait && chance(0.2)) waitFor(Math.max(int(1, 1000), busyUntilMs - cursorMs), true); // a second one
  if (busyUntilMs > cursorMs) waitFor(busyUntilMs - cursorMs + int(0, 500));
  if (chance(0.3)) mark(); // at the last moment
  if (chance(0.3)) actions.push(set(0.5));
  return actions;
}

function randomFile(seed: number, withWait: boolean): { readonly random: Random; readonly validated: ValidatedDemo } {
  const random = randomOf(seed);
  let startTimeMs = 0;
  const segments = Array.from({ length: PER_FILE }, (_, i): SegmentInput => {
    const actions = randomActions(random, withWait);
    const segment = { id: `s${String(i)}`, startTimeMs, actions };
    startTimeMs += actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), 0)
      + (random.chance(0.5) ? 0 : random.int(1, 3000));
    return segment;
  });
  return { random, validated: validatedOf(segments).validated };
}

const resolvedIn = ({ document, runConfiguration, pluginFacts }: ValidatedDemo, i: number): ResolvedSegment => {
  const source = document.segments[i];
  if (source === undefined) throw new Error(`no segment ${String(i)}`);
  return resolveSegment(source, i, CATALOG, releaseModel(runConfiguration, pluginFacts));
};

/** The log of a recording at 48 kHz of the segment as it was planned. */
function logOf(held: ResolvedSegment, narrationTiming: NarrationTiming | undefined): SegmentLog {
  const start = 48_000;
  return {
    capture: {
      content: { startSample: start, endSample: start + held.durationMs * 48 },
      markers: held.markers.map((m) => ({ path: m.path, marker: m.marker, sample: start + m.atMs * 48, videoMs: 0, frameIndex: 0 })),
      audio: { peak: [0.5, 0.5], rmsDbfs: -20, frames: held.durationMs * 48, sampleRate: 48_000, channels: 2 },
    },
    actions: held.actions.map((a) => ({ path: a.path, sample: a.atMs * 48 })),
    ...(narrationTiming === undefined ? {} : { narrationTiming }),
  };
}

const indexIn = (p: string): number => Number(p.split('/')[4]);

describe('1000 random segments (SC-008)', () => {
  it('with a narration wait and a voice that fits: nothing after the wait starts under the voice', () => {
    const seen = { segments: 0, held: 0, frozen: 0, later: 0, lastMoment: 0, markerAtWait: 0, lastAction: 0 };
    for (let seed = 1; seed <= FILES; seed += 1) {
      const { random, validated } = randomFile(seed, true);
      const { document } = validated;
      const inFile = document.segments.map((_, i) => resolvedIn(validated, i));
      const waits = inFile.map((r) => {
        const found = narrationWaitOf(r);
        if (found === undefined) throw new Error('the generator wrote no narration wait');
        return found;
      });
      // In samples at 48 kHz: from much shorter than the wait to 10000 ms too long, which one hold point can take.
      const voices = new Map(document.segments.map((s, i) => {
        const end = waits[i]?.endMs ?? 0;
        return [s.id, voiceOf(s.id, random.int(1000, (end - 300 + 10_000) * 48) / 48)] as const;
      }));
      const plan = planOf(validated, voices);
      const logs = new Map<string, SegmentLog>();
      const held = inFile.map((r, i) => {
        const what = `seed ${String(seed)}, segment ${r.id}`;
        const timing = plan.timings.get(r.id);
        const w = waits[i];
        const voiceMs = voices.get(r.id)?.durationMs;
        if (timing === undefined || w === undefined || voiceMs === undefined) throw new Error(what);
        expect(timing.source, what).toBe('voice');
        const moved = applyHolds(r, timing.holds);
        const starts = [
          ...moved.actions.map((a) => [a.path, a.atMs] as const),
          ...moved.notes.map((n) => [n.path, n.onMs] as const),
          ...moved.transitions.map((t) => [t.path, t.startMs] as const),
          ...moved.markers.map((m) => [m.path, m.atMs] as const),
        ].filter(([p]) => indexIn(p) > w.actionIndex);
        for (const [p, atMs] of starts) {
          expect(atMs - voiceMs, `${what}, ${p}`).toBeGreaterThanOrEqual(300 - 1e-5);
          seen.later += 1;
        }
        // No time is added that the voice does not need.
        const added = moved.durationMs - r.durationMs;
        expect(added, what).toBe(Math.max(0, Math.ceil(voiceMs + 300 - w.endMs - 1e-6)));
        seen.segments += 1;
        if (added > 0) seen.held += 1;
        if (w.actionIndex === r.actions.length - 1) seen.lastAction += 1;
        else if (w.endMs === r.durationMs) seen.lastMoment += 1;
        if (r.markers.some((m) => m.atMs === w.endMs && indexIn(m.path) > w.actionIndex)) seen.markerAtWait += 1;
        logs.set(r.id, logOf(moved, timing));
        return moved;
      });

      // After the recording: another voice, up to 3000 ms longer than the recorded wait has room for.
      const later = new Map(held.map((r) => [r.id,
        voiceOf(r.id, random.int(1000, ((narrationWaitOf(r)?.endMs ?? 0) - 300 + 3000) * 48) / 48)] as const));
      const fit = layOut(document, judgeSegments(document, later, logs, true));
      fit.items.filter((item): item is FitSegment => item.kind === 'segment').forEach((item, i) => {
        const r = held[i];
        const w = waits[i];
        if (r === undefined || w === undefined) throw new Error('unreachable: one item for each segment');
        const what = `seed ${String(seed)}, segment ${r.id}, after the recording`;
        expect(item.result, what).toBe('fits');
        const waitEnd = narrationWaitOf(r)?.endMs ?? 0;
        for (const h of item.holds) expect(h.atContentMs, what).toBeLessThanOrEqual(waitEnd);
        const frozenMs = item.holds.reduce((ms, h) => ms + h.holdMs, 0);
        for (const a of r.actions.filter((x) => x.index > w.actionIndex)) {
          expect(item.startMs + a.atMs + frozenMs - item.narration.endMs, `${what}, ${a.path}`).toBeGreaterThanOrEqual(300 - 1e-5);
        }
        if (frozenMs > 0) seen.frozen += 1;
      });
    }
    expect(seen.segments).toBe(1000);
    for (const [what, count] of Object.entries(seen)) expect(count, what).toBeGreaterThan(20);
  });

  it('without one: plan and judgement are those of the old arithmetic (FR-017)', () => {
    const seen = new Map<string, number>();
    const count = (what: string): void => {
      seen.set(what, (seen.get(what) ?? 0) + 1);
    };
    for (let seed = 1; seed <= FILES; seed += 1) {
      const { random: { int, chance }, validated } = randomFile(1000 + seed, false);
      const document: DemoFile = validated.document;
      const lengthOf = (s: DemoFileSegment): number => s.actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), 0);
      const randomVoices = (): VoiceTimings => new Map(document.segments.map((s) => [s.id, chance(0.15)
        ? { narrationSegmentId: `${s.id}_voice`, demoSegmentId: s.id, state: 'stale' }
        : voiceOf(s.id, int(1000, (lengthOf(s) + int(0, 60_000)) * 48) / 48)] as const));

      const voices = randomVoices();
      const { facts, timings } = planOf(validated, voices);
      expect(facts.filter((f) => 'narrationWait' in f)).toEqual([]);
      for (const voiceFirst of [true, false]) {
        const planned = planLiveHolds(facts, voices, { voiceFirst });
        expect(planned, `seed ${String(seed)}`).toEqual(oldPlanLiveHolds(facts, voices, { voiceFirst }));
        for (const p of planned) count(p.timing.reason ?? (p.timing.holds.length > 0 ? 'held' : 'as it is'));
      }

      const logs = new Map<string, SegmentLog>();
      document.segments.forEach((s, i) => {
        const timing = timings.get(s.id);
        if (timing === undefined) throw new Error(s.id);
        if (chance(0.05)) return; // not recorded
        logs.set(s.id, logOf(applyHolds(resolvedIn(validated, i), timing.holds), chance(0.15) ? undefined : timing));
      });
      const later = randomVoices();
      for (const voiceFirst of [true, false]) {
        const judged = judgeSegments(document, later, logs, voiceFirst);
        expect(judged, `seed ${String(seed)}`).toEqual(oldJudgeSegments(document, later, logs, voiceFirst));
        for (const j of judged) count(j.result);
      }
    }
    for (const what of ['held', 'as it is', 'no_current_voice', 'live_bound', 'voice_first_off', 'fits', 'needs_rerecording',
      'does_not_fit', 'no_voice', 'not_recorded']) expect(seen.get(what) ?? 0, what).toBeGreaterThan(20);
  });
});
