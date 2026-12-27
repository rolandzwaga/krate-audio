// A segment with a narration wait after its recording (specs/krate-demo-phase22/plan.md section 3.3, PD6, PD7; spec FR-015,
// FR-018, SC-009; tasks.md T050): where the picture freezes, and what the assembly makes of it. The limits and the
// recorded moments are written out here.

import { describe, expect, it } from 'vitest';

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import type { AssemblyInput, Format, SegmentRecording } from '../../src/assembly/index.ts';
import { layPluginParts } from '../../src/assembly/mix.ts';
import { layPieces } from '../../src/assembly/timeline.ts';
import type { ActionRecord } from '../../src/engine/execution-log.ts';
import { judgeSegments, layOut } from '../../src/narration/fit.ts';
import type { SegmentLog } from '../../src/narration/fit.ts';
import { planLiveHolds } from '../../src/narration/holds.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { FitSegment, NarrationFit, VoiceTiming, VoiceTimings } from '../../src/narration/index.ts';
import type { HoldPointRef } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction } from '../../src/validator/types.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p22-wait-fit-');

const END: HoldPointRef = { actionIndex: null, marker: null };
const waitPoint = (actionIndex: number): HoldPointRef => ({ actionIndex, marker: null });
const CONTENT_START = 48_000;

const wait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs });
const narrationWait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs, untilNarrationEnds: true });
const marker = (id: string): DemoFileAction => ({ type: 'capture_marker', marker: id });
const note: DemoFileAction = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 };
const loadPreset: DemoFileAction = { type: 'load_preset', presetId: 'preset.bass.round' };

// ---- One recorded segment --------------------------------------------------------------------------------------------

interface Part {
  readonly id: string;
  readonly startTimeMs: number;
  readonly actions: readonly DemoFileAction[];
  readonly voiceMs: number;
  readonly log: SegmentLog;
}

interface LogOptions {
  readonly actions: readonly DemoFileAction[];
  /** The recorded moment of each action, in ms from the content's start. */
  readonly atMs: readonly number[];
  readonly contentMs: number;
  readonly holdPoints: readonly HoldPointRef[];
  readonly rate?: number;
  /** How much later than planned the live actions were issued. */
  readonly issuedLateMs?: number;
  /** The recorded moment of a marker that waited for a live action, by its ID. */
  readonly markerMs?: Readonly<Record<string, number>>;
}

function logOf({ actions, atMs, contentMs, holdPoints, rate = 48_000, issuedLateMs = 0, markerMs = {} }: LogOptions): SegmentLog {
  const samples = (ms: number): number => Math.round((ms * rate) / 1000);
  const wallTime = '2026-12-27T10:00:00.000Z';
  const at = (sample: number): { wallTime: string; sample: number; absoluteSample: number } =>
    ({ wallTime, sample, absoluteSample: CONTENT_START + sample });
  const records = actions.map((a, i): ActionRecord => {
    const planned = atMs[i] ?? NaN;
    const issued = at(samples(planned + (a.type === 'load_preset' ? issuedLateMs : 0)));
    return {
      // The path names another segment, as after an insertion: only the action's index may count.
      path: `/segments/99/actions/${String(i)}`, type: a.type, timingClass: a.type === 'load_preset' ? 'must_complete' : 'fixed',
      cursorMs: planned, sample: samples(planned), absoluteSample: CONTENT_START + samples(planned), status: 'ok',
      started: issued, ended: issued,
    };
  });
  return {
    capture: {
      content: { startSample: CONTENT_START, endSample: CONTENT_START + samples(contentMs) },
      markers: actions.flatMap((a, i) => (a.type === 'capture_marker' ? [{ path: `/segments/99/actions/${String(i)}`,
        marker: a.marker, sample: CONTENT_START + samples(markerMs[a.marker] ?? atMs[i] ?? NaN), videoMs: 0, frameIndex: 0 }] : [])),
      audio: { peak: [0.5, 0.5], rmsDbfs: -20, frames: samples(contentMs), sampleRate: rate, channels: 2 },
    },
    actions: records,
    narrationTiming: {
      narrationSegmentId: 'any_voice', voiceState: 'missing', source: 'file', reason: 'no_current_voice', holdPoints, holds: [],
    },
  };
}

const demoOf = (parts: readonly Part[]): DemoFile => ({
  schemaVersion: 1, pluginId: 'any', pluginVersion: '1.0.0', title: 'Fit', targetDurationMs: 60_000,
  segments: parts.map((p) => ({
    id: p.id, title: p.id, purpose: p.id, documentationReferences: [], startTimeMs: p.startTimeMs, actions: p.actions,
    narrationSegmentId: `${p.id}_voice`,
  })),
  narration: parts.map((p) => ({ id: `${p.id}_voice`, demoSegmentId: p.id, text: 'Text.', estimatedDurationMs: 3000 })),
});

const voicesOf = (parts: readonly Part[]): VoiceTimings => new Map(parts.map((p): [string, VoiceTiming] => [p.id, {
  narrationSegmentId: `${p.id}_voice`, demoSegmentId: p.id, state: 'current', sha256: 'a'.repeat(64), durationMs: p.voiceMs,
}]));

function fitOf(parts: readonly Part[]): NarrationFit {
  const demo = demoOf(parts);
  return layOut(demo, judgeSegments(demo, voicesOf(parts), new Map(parts.map((p) => [p.id, p.log])), true));
}

const segmentsOf = (fit: NarrationFit): readonly FitSegment[] => fit.items.filter((i) => i.kind === 'segment');
function firstOf(fit: NarrationFit): FitSegment {
  const first = segmentsOf(fit)[0];
  if (first === undefined) throw new Error('a segment expected');
  return first;
}

/** The assembly's input without cards, so that its times are those of the fit. */
function assemblyInputOf(parts: readonly Part[]): AssemblyInput {
  const { title, pluginId, segments, narration } = demoOf(parts);
  return {
    profile: 'export', demo: { title, pluginId, segments, narration }, fit: fitOf(parts),
    recordings: new Map(parts.map(({ id, log: { capture } }): [string, SegmentRecording] => {
      if (capture?.content == null || capture.audio === null) throw new Error('a recorded content expected');
      return [id, {
        video: { path: `${id}.mkv`, sha256: 'b'.repeat(64) }, audio: { path: `${id}.wav`, sha256: 'c'.repeat(64) },
        videoSize: { width: 960, height: 600 }, frameRate: 60, sampleRate: capture.audio.sampleRate, channels: 2,
        content: capture.content, preRollOffsetMs: 0,
      }];
    })),
    settings: { ...DEFAULT_RENDER_SETTINGS, closingLines: ['Plugin'], openingTitleMs: 0, closingCardMs: 0 },
    narrationTrack: { path: 'media/narration.wav', sha256: 'd'.repeat(64) },
  };
}

const FORMAT: Format = {
  width: 1920, height: 1080, frameRate: 60, videoCodec: 'h264', videoPreset: 'medium', crf: 18, audioCodec: 'aac',
  audioRate: 48_000, audioBitRate: 256_000,
};

/** The wait ends at 5000 ms in the file and the preset and the note follow it. No other freeze point lies before it. */
const ACTIONS = [narrationWait(5000), loadPreset, wait(500), note, wait(3000), marker('heard'), wait(500)];
const HOLD_POINTS = [waitPoint(0), waitPoint(2), { actionIndex: 5, marker: 'heard' }, END];

interface Recorded {
  readonly name: string; readonly log: SegmentLog;
  /** The recorded end of the wait and of the content, in ms. */
  readonly waitEndMs: number; readonly contentMs: number;
}

/** Recorded with `heldMs` of live hold at the end of the wait. */
function recorded(name: string, heldMs: number, options: Partial<LogOptions> = {}): Recorded {
  const atMs = [0, 5000, 5000, 5500, 5500, 8500, 8500].map((ms, i) => (i === 0 ? ms : ms + heldMs));
  const contentMs = 9000 + heldMs;
  return { name, waitEndMs: 5000 + heldMs, contentMs,
    log: logOf({ actions: ACTIONS, atMs, contentMs, holdPoints: HOLD_POINTS, ...options }) };
}

const LOGS: readonly Recorded[] = [
  recorded('a content start other than 0', 0),
  recorded('at 44.1 kHz', 0, { rate: 44_100 }),
  recorded("with a live hold before the wait's end", 1230),
  recorded('with a live action after the wait, issued 40 ms late', 0, { issuedLateMs: 40 }),
  recorded('with all of it', 1230, { rate: 44_100, issuedLateMs: 40 }),
];

describe('the freeze at the recorded end of the wait (SC-009)', () => {
  const partOf = ({ log, waitEndMs }: Recorded, missingMs: number): Part =>
    ({ id: 'a', startTimeMs: 0, actions: ACTIONS, voiceMs: waitEndMs - 300 + missingMs, log });

  it.each(LOGS)('$name: 3000 ms missing are one freeze, 3001 ms need a new recording', (r) => {
    const fits = firstOf(fitOf([partOf(r, 3000)]));
    expect(fits).toMatchObject({ result: 'fits', missingMs: 3000, contentMs: r.contentMs });
    expect(fits.holds).toEqual([{ marker: null, place: 'narration_wait', atContentMs: r.waitEndMs, holdMs: 3000 }]);

    const over = firstOf(fitOf([partOf(r, 3001)]));
    expect(over).toMatchObject({ result: 'needs_rerecording', missingMs: 3001 });
    // As without a narration wait, a preview still shows the whole missing time (krate-demo-phase14 FR-032).
    expect(over.holds).toEqual([{ marker: null, place: 'narration_wait', atContentMs: r.waitEndMs, holdMs: 3001 }]);

    const enough = firstOf(fitOf([partOf(r, 0)]));
    expect(enough).toMatchObject({ result: 'fits', missingMs: 0, holds: [] });
  });

  it.each(LOGS)('$name: the assembly holds the picture there, and the sound goes on 300 ms after the voice', (r) => {
    const voiceMs = r.waitEndMs - 300 + 2000;
    const input = assemblyInputOf([partOf(r, 2000)]);
    const frame = (ms: number): number => Math.round((ms * 60) / 1000);
    const { pieces } = layPieces(input, FORMAT);
    expect(pieces.map((p) => [p.kind, p.fromFrame, p.fromFrame + p.frames])).toEqual([
      ['run', 0, frame(r.waitEndMs)], ['held', frame(r.waitEndMs), frame(r.waitEndMs + 2000)],
      ['run', frame(r.waitEndMs + 2000), frame(r.contentMs + 2000)],
    ]);

    const parts = layPluginParts(input);
    expect(parts).toHaveLength(2);
    const [before, after] = parts;
    const rate = input.recordings.get('a')?.sampleRate ?? NaN;
    const cut = CONTENT_START + Math.round((r.waitEndMs * rate) / 1000);
    expect([before?.toSample, after?.fromSample]).toEqual([cut, cut]);
    expect(after?.atSample).toBeGreaterThanOrEqual((voiceMs + 300) * 48);
    expect(after?.atSample).toBe((r.waitEndMs + 2000) * 48);
  });

  it('no freeze lies after the wait; the points before it share the time', () => {
    const actions = [wait(2000), marker('shown'), narrationWait(3000), marker('ready'), note, wait(3000), marker('heard'), wait(500)];
    const log = logOf({ actions, atMs: [0, 2000, 2000, 5000, 5000, 5000, 8000, 8000], contentMs: 8500, holdPoints: [
      { actionIndex: 1, marker: 'shown' }, waitPoint(2), { actionIndex: 6, marker: 'heard' }, END,
    ] });
    const at = (voiceMs: number): FitSegment => firstOf(fitOf([{ id: 'a', startTimeMs: 0, actions, voiceMs, log }]));
    expect(at(10_699)).toMatchObject({ result: 'fits', missingMs: 5999, holds: [
      { marker: 'shown', atContentMs: 2000, holdMs: 2999 },
      { marker: null, place: 'narration_wait', atContentMs: 5000, holdMs: 3000 },
    ] });
    expect(at(10_700).result).toBe('fits');
    expect(at(10_701).result).toBe('needs_rerecording');
  });

  it('a marker before the wait that was recorded at or after its end is no freeze point', () => {
    const actions = [loadPreset, wait(1000), marker('shown'), narrationWait(3000), note, wait(3000)];
    const fit = (shown: number): FitSegment => firstOf(fitOf([{ id: 'a', startTimeMs: 0, actions, voiceMs: 4700, log: logOf({
      actions, atMs: [0, 0, 1000, 1000, 4000, 4000], contentMs: 7000, markerMs: { shown },
      holdPoints: [{ actionIndex: 2, marker: 'shown' }, waitPoint(3), END],
    }) }]));
    expect(fit(1000).holds.map((h) => [h.atContentMs, h.holdMs])).toEqual([[1000, 500], [4000, 500]]);
    const atWait = [{ marker: null, place: 'narration_wait', atContentMs: 4000, holdMs: 1000 }];
    expect(fit(4000).holds).toEqual(atWait);
    expect(fit(4200).holds).toEqual(atWait);
  });

  it("an action at the segment's last moment comes after the freeze", () => {
    const actions = [narrationWait(5000), marker('done')];
    const log = logOf({ actions, atMs: [0, 5000], contentMs: 5000, holdPoints: [waitPoint(0), END] });
    expect(firstOf(fitOf([{ id: 'a', startTimeMs: 0, actions, voiceMs: 5000, log }])).holds)
      .toEqual([{ marker: null, place: 'narration_wait', atContentMs: 5000, holdMs: 300 }]);
  });

  it('the first of two narration waits decides', () => {
    const actions = [narrationWait(3000), note, wait(2500), narrationWait(1000), note, wait(2500)];
    const log = logOf({ actions, atMs: [0, 3000, 3000, 5500, 6500, 6500], contentMs: 9000,
      holdPoints: [waitPoint(0), waitPoint(2), waitPoint(3), END] });
    expect(firstOf(fitOf([{ id: 'a', startTimeMs: 0, actions, voiceMs: 4000, log }])).holds)
      .toEqual([{ marker: null, place: 'narration_wait', atContentMs: 3000, holdMs: 1300 }]);
  });
});

describe('the other cases of FR-015', () => {
  it("the wait is the last action: the freeze is at the content's end, and the gap after it gives no room", () => {
    const actions = [wait(1000), marker('shown'), narrationWait(4000)];
    const log = (holdPoints: readonly HoldPointRef[]): SegmentLog =>
      logOf({ actions, atMs: [0, 1000, 1000], contentMs: 5200, holdPoints });
    const partsWith = (holdPoints: readonly HoldPointRef[]): readonly Part[] => [
      { id: 'a', startTimeMs: 0, actions, voiceMs: 6000, log: log(holdPoints) },
      { id: 'b', startTimeMs: 7000, actions, voiceMs: 5000, log: log(holdPoints) },
    ];
    // A freeze at the content's end is the same place as ever, so it has no `place`.
    const [a, b] = segmentsOf(fitOf(partsWith([END])));
    expect(a).toMatchObject({ result: 'fits', missingMs: 1100, startMs: 0 });
    expect(a?.holds).toStrictEqual([{ marker: null, atContentMs: 5200, holdMs: 1100 }]);
    // The last segment gets the 300 ms too.
    expect(b).toMatchObject({ missingMs: 100, startMs: 5200 + 1100 + 2000 });
    expect(b?.holds).toStrictEqual([{ marker: null, atContentMs: 5200, holdMs: 100 }]);

    const [shared] = segmentsOf(fitOf(partsWith([{ actionIndex: 1, marker: 'shown' }, END])));
    expect(shared?.holds).toStrictEqual([
      { marker: 'shown', atContentMs: 1000, holdMs: 550 }, { marker: null, atContentMs: 5200, holdMs: 550 },
    ]);
  });

  it('does not fit: the live plan is a misfit too', () => {
    // Recorded with the file's timing. 10000 ms are what one live hold can add; 1 ms more does not fit.
    const { log } = recorded('', 0);
    const partOf = (voiceMs: number): Part => ({ id: 'a', startTimeMs: 0, actions: ACTIONS, voiceMs, log });
    expect(firstOf(fitOf([partOf(14_700)]))).toMatchObject({ result: 'needs_rerecording', missingMs: 10_000 });

    const parts = [partOf(14_701)];
    const [live] = planLiveHolds([{ id: 'a', startTimeMs: 0, contentMs: 9000, holdPoints: HOLD_POINTS,
      narrationWait: { actionIndex: 0, endMs: 5000, isLastAction: false } }], voicesOf(parts));
    expect(live?.misfit).toEqual({ neededMs: 15_001, roomMs: 5000, limitMs: 10_000, limit: 'live_bound' });
    expect(live?.timing.holds).toEqual([]);

    const fit = firstOf(fitOf(parts));
    expect(fit).toMatchObject({ result: 'does_not_fit', missingMs: 10_001 });
    // Not one freeze that is allowed: a preview shows the whole missing time, and an export is refused (P14 FR-032).
    expect(fit.holds).toEqual([{ marker: null, place: 'narration_wait', atContentMs: 5000, holdMs: 10_001 }]);
  });

  it('a log without the action after the wait is an error that names the segment', () => {
    const { log } = recorded('', 0);
    const fit = (changed: SegmentLog) => (): NarrationFit =>
      fitOf([{ id: 'a', startTimeMs: 0, actions: ACTIONS, voiceMs: 4000, log: changed }]);
    expect(fit(log)).not.toThrow();
    expect(fit({ ...log, actions: (log.actions ?? []).filter((a) => !a.path.endsWith('/1')) })).toThrow(/segment a .*action 1/);
    const { capture, narrationTiming } = log;
    expect(fit({ capture, ...(narrationTiming === undefined ? {} : { narrationTiming }) })).toThrow(/segment a .*action 1/);
  });
});

describe('a recorded project at 44.1 kHz', () => {
  it('the fit reads the wait from the execution log on disk', async () => {
    const actions = [narrationWait(3000), note, wait(4000)];
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'one', actions, voice: { durationMs: 5000 },
        recording: { holds: [{ actionIndex: 0, holdMs: 1000 }], sampleRate: 44_100, startSample: 44_100 } },
    ] });
    const fit = await createNarrationImporter().fit(await project.open());
    // Recorded with 1000 ms at the wait, so it ends at 4000 ms, and the voice needs 5300 ms.
    expect(firstOf(fit)).toMatchObject({ contentMs: 8000, result: 'fits', missingMs: 1300 });
    expect(firstOf(fit).holds).toEqual([{ marker: null, place: 'narration_wait', atContentMs: 4000, holdMs: 1300 }]);
  });
});
