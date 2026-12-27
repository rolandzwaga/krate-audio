// The final narration timeline (specs/krate-demo-phase14/plan.md section 3.12 "Fit" and "segmentResult"; spec SC-009,
// FR-027 to FR-033, FR-048; tasks.md T040). The limits are written out here, not read from the constants under test, and
// the random timelines are checked by this file's own arithmetic, in whole samples at 48 kHz.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { validateCommand } from '../../src/cli/validate.ts';
import { NarrationError } from '../../src/narration/errors.ts';
import { judgeSegments, layOut } from '../../src/narration/fit.ts';
import type { SegmentLog } from '../../src/narration/fit.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { FitGap, FitSegment, NarrationFit, VoiceTiming, VoiceTimings } from '../../src/narration/index.ts';
import type { ProjectManager, StatusReport } from '../../src/project/index.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import type { HoldPointRef } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction } from '../../src/validator/types.ts';
import { listTree } from '../helpers/listing.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const END: HoldPointRef = { actionIndex: null, marker: null };
const CONTENT_START = 96_000;

const wait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs });
const marker = (id: string): DemoFileAction => ({ type: 'capture_marker', marker: id });
const sum = (values: readonly number[]): number => values.reduce((a, b) => a + b, 0);

// ---- In-memory timelines ---------------------------------------------------------------------------------------------

interface Part {
  readonly id: string;
  readonly startTimeMs: number;
  readonly actions: readonly DemoFileAction[];
  /** Default 3000. */
  readonly estimatedDurationMs?: number;
  /** A `current` voice's length, or another state. */
  readonly voice: number | 'missing' | 'stale' | 'unusable';
  readonly log: SegmentLog;
}

interface LogOptions {
  readonly contentSamples: number;
  /** Marker IDs with their samples after the content's start. */
  readonly markers?: readonly (readonly [string, number])[];
  /** Absent: a log without `narrationTiming`. */
  readonly holdPoints?: readonly HoldPointRef[];
  readonly rate?: number;
}

function logOf({ contentSamples, markers = [], holdPoints, rate = 48_000 }: LogOptions): SegmentLog {
  return {
    capture: {
      content: { startSample: CONTENT_START, endSample: CONTENT_START + contentSamples },
      // The path names another segment, as after an insertion: only the marker's ID may count (FR-028).
      markers: markers.map(([id, sample]) => ({
        path: '/segments/99/actions/99', marker: id, sample: CONTENT_START + sample, videoMs: 0, frameIndex: 0,
      })),
      audio: { peak: [0.5, 0.5], rmsDbfs: -20, frames: contentSamples, sampleRate: rate, channels: 2 },
    },
    ...(holdPoints === undefined ? {} : {
      narrationTiming: {
        narrationSegmentId: 'any_voice', voiceState: 'missing', source: 'file', reason: 'no_current_voice', holdPoints, holds: [],
      },
    }),
  };
}

const demoOf = (parts: readonly Part[]): DemoFile => ({
  schemaVersion: 1, pluginId: 'any', pluginVersion: '1.0.0', title: 'Fit', targetDurationMs: 60_000,
  segments: parts.map((p) => ({
    id: p.id, title: p.id, purpose: p.id, documentationReferences: [], startTimeMs: p.startTimeMs, actions: p.actions,
    narrationSegmentId: `${p.id}_voice`,
  })),
  narration: parts.map((p) => ({
    id: `${p.id}_voice`, demoSegmentId: p.id, text: 'Text.', estimatedDurationMs: p.estimatedDurationMs ?? 3000,
  })),
});

const voicesOf = (parts: readonly Part[]): VoiceTimings => new Map(parts.map((p): [string, VoiceTiming] => {
  const ids = { narrationSegmentId: `${p.id}_voice`, demoSegmentId: p.id };
  return [p.id, typeof p.voice === 'number' ? { ...ids, state: 'current', sha256: 'a'.repeat(64), durationMs: p.voice }
    : { ...ids, state: p.voice }];
}));

function fitOf(parts: readonly Part[], voiceFirst = true): NarrationFit {
  const demo = demoOf(parts);
  return layOut(demo, judgeSegments(demo, voicesOf(parts), new Map(parts.map((p) => [p.id, p.log])), voiceFirst));
}

const segmentsOf = (fit: NarrationFit): readonly FitSegment[] => fit.items.filter((i) => i.kind === 'segment');
const gapsOf = (fit: NarrationFit): readonly FitGap[] => fit.items.filter((i) => i.kind === 'gap');
const holdsOf = (s: FitSegment | undefined): readonly number[] | undefined => s?.holds.map((h) => h.holdMs);

function only(fit: NarrationFit): FitSegment {
  const first = segmentsOf(fit)[0];
  if (first === undefined || fit.items.length !== 1) throw new Error(`one segment expected, got ${String(fit.items.length)}`);
  return first;
}

/** One segment of 10000 ms with markers at 2000 and 5000 ms: three freeze points. */
const threePoints = (voice: Part['voice'], log: Partial<LogOptions> = {}): Part => ({
  id: 'a', startTimeMs: 0, voice,
  actions: [wait(2000), marker('one'), wait(3000), marker('two'), wait(5000)],
  log: logOf({
    contentSamples: 480_000, markers: [['one', 96_000], ['two', 240_000]],
    holdPoints: [{ actionIndex: 1, marker: 'one' }, { actionIndex: 3, marker: 'two' }, END], ...log,
  }),
});

/** A segment of one wait whose recording has the file's own length. */
const plain = (id: string, startTimeMs: number, contentMs: number, voice: Part['voice']): Part => ({
  id, startTimeMs, voice, actions: [wait(contentMs)], log: logOf({ contentSamples: contentMs * 48, holdPoints: [END] }),
});

// ---- Random timelines ------------------------------------------------------------------------------------------------

/** mulberry32: a seeded 32-bit PRNG in [0, 1), so a failing seed can be run again. */
function mulberry32(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 2 ** 32;
  };
}

/** What the test knows about a random segment, in whole samples or whole ms. */
interface Truth {
  readonly part: Part;
  readonly contentMs: number;
  readonly contentSamples: number;
  readonly gapMs: number;
  readonly voiceFrames: number | null;
  readonly freezeMarkers: readonly string[];
  readonly markerSamples: ReadonlyMap<string, number>;
  readonly livePoints: number;
}

/** `calm`: recorded with the file's own timing, and every voice shorter than its room. */
function randomTimeline(seed: number, calm: boolean): readonly Truth[] {
  const next = mulberry32(seed);
  const int = (from: number, to: number): number => from + Math.floor(next() * (to - from + 1));
  const chance = (p: number): boolean => next() < p;

  const truths: Truth[] = [];
  let startTimeMs = chance(0.3) ? int(1, 3000) : 0;
  const count = int(1, 6);
  for (let i = 0; i < count; i += 1) {
    const id = `s${String(i)}`;
    const actions: DemoFileAction[] = [];
    const holdPoints: HoldPointRef[] = [];
    const markerSamples = new Map<string, number>();
    const freezeMarkers: string[] = [];
    let contentMs = 0;
    let recorded = 0; // in samples; live holds and late actions make it longer than the file's content
    const steps = int(1, 4);
    for (let k = 0; k < steps; k += 1) {
      const ms = int(400, 4000);
      actions.push(wait(ms));
      contentMs += ms;
      recorded += ms * 48 + (calm || chance(0.6) ? 0 : int(1, 96_000));
      if (k === steps - 1) break;
      const boundary = int(0, 3); // 0 and 1: a marker; 2: a quiet wait; 3: nothing
      if (boundary <= 1) {
        const name = `m${String(k)}`;
        actions.push(marker(name));
        markerSamples.set(name, recorded);
        if (chance(0.7)) {
          freezeMarkers.push(name);
          holdPoints.push({ actionIndex: actions.length - 1, marker: name });
        }
      } else if (boundary === 2) {
        holdPoints.push({ actionIndex: actions.length - 1, marker: null });
      }
    }
    holdPoints.push(END);

    const oldLog = chance(0.15);
    const isLast = i === count - 1;
    const gapMs = isLast || chance(0.5) ? 0 : int(1, 6000);
    const roomFrames = recorded + (isLast ? 0 : (gapMs - 300) * 48);
    let voiceFrames: number | null = null;
    if (!chance(0.2)) {
      voiceFrames = calm ? int(1, roomFrames) : Math.max(1, roomFrames + int(-100_000, chance(0.3) ? 2_400_000 : 480_000));
    }
    truths.push({
      contentMs, contentSamples: recorded, gapMs, voiceFrames, markerSamples,
      freezeMarkers: oldLog ? [] : freezeMarkers,
      livePoints: oldLog ? steps : holdPoints.length, // without the member every wait's end counts; the last is the end
      part: {
        id, startTimeMs, actions, estimatedDurationMs: int(200, 20_000),
        voice: voiceFrames === null ? (['missing', 'stale', 'unusable'] as const)[int(0, 2)] ?? 'missing' : voiceFrames / 48,
        log: logOf({ contentSamples: recorded, markers: [...markerSamples], ...(oldLog ? {} : { holdPoints }) }),
      },
    });
    startTimeMs += contentMs + gapMs;
  }
  return truths;
}

describe('fit: the invariants of SC-009', () => {
  it('200 seeded random timelines', () => {
    const seen = new Map<string, number>();
    const count = (what: string): void => {
      seen.set(what, (seen.get(what) ?? 0) + 1);
    };

    for (let seed = 1; seed <= 200; seed += 1) {
      const calm = seed % 5 === 0;
      const truths = randomTimeline(seed, calm);
      const fit = fitOf(truths.map((t) => t.part));
      const segments = segmentsOf(fit);
      expect(segments.map((s) => s.segmentId), `seed ${String(seed)}`).toEqual(truths.map((t) => t.part.id));

      let start = (truths[0]?.part.startTimeMs ?? 0) * 48; // this test's own running position, in whole samples
      truths.forEach((t, i) => {
        const s = segments[i];
        if (s === undefined) throw new Error('unreachable: the IDs were compared above');
        const what = `seed ${String(seed)}, segment ${t.part.id}`;
        const isLast = i === truths.length - 1;
        const { narration } = s;

        expect(s.startMs, what).toBeCloseTo(start / 48, 5);
        expect(s.contentMs, what).toBeCloseTo(t.contentSamples / 48, 5);
        expect(narration.startMs, what).toBe(s.startMs);

        // Each hold is at a marker of the log or at the end, at its recorded place, in time order.
        for (const h of s.holds) {
          expect(h.marker === null || t.freezeMarkers.includes(h.marker), what).toBe(true);
          const at = h.marker === null ? t.contentSamples : t.markerSamples.get(h.marker);
          expect(h.atContentMs, what).toBeCloseTo((at ?? -1) / 48, 5);
          expect(Number.isInteger(h.holdMs) && h.holdMs > 0, what).toBe(true);
          if (s.result === 'fits') expect(h.holdMs, what).toBeLessThanOrEqual(3000);
        }
        const positions = s.holds.map((h) => h.atContentMs);
        expect(positions, what).toEqual([...positions].sort((a, b) => a - b));

        let deficit = 0;
        if (t.voiceFrames === null) {
          expect(s.result, what).toBe('no_voice');
          expect(s.holds, what).toEqual([]);
          expect(narration.source, what).toBe('estimate');
          expect(narration.voicePath, what).toBeNull();
          count('no_voice');
        } else {
          const pause = isLast ? 0 : 300 * 48;
          const gap = isLast ? 0 : t.gapMs * 48;
          deficit = Math.max(0, Math.ceil((t.voiceFrames + pause - t.contentSamples - gap) / 48));
          const bound = (t.freezeMarkers.length + 1) * 3000;
          expect(s.result === 'fits', what).toBe(deficit <= bound);
          if (deficit > bound) {
            // No random timeline comes near the 120000 and 7680000 ms limits, so only the live bound can refuse.
            const live = Math.ceil((t.voiceFrames + pause - t.contentMs * 48 - gap) / 48);
            expect(s.result, what).toBe(live <= t.livePoints * 10_000 ? 'needs_rerecording' : 'does_not_fit');
          }
          expect(sum(s.holds.map((h) => h.holdMs)), what).toBe(deficit);
          expect(narration.source, what).toBe('voice');
          expect(narration.voicePath, what).toBe(`voice/${t.part.id}_voice.wav`);
          expect(narration.endMs, what).toBe(s.startMs + t.voiceFrames / 48);
          count(s.result);
          if (s.result === 'fits' && deficit > 0) count('fits with holds');
        }
        expect(s.missingMs, what).toBe(deficit);

        start += t.contentSamples + (deficit + t.gapMs) * 48;
        const nextStart = segments[i + 1]?.startMs ?? fit.durationMs;
        expect(narration.endMs, what).toBeLessThanOrEqual(nextStart + 1e-5);
        if (t.voiceFrames !== null && !isLast) {
          expect(nextStart - narration.endMs, what).toBeGreaterThanOrEqual(300 - 1e-5);
        }
        if (calm) {
          expect(s.startMs, what).toBeCloseTo(t.part.startTimeMs, 5);
          count('calm');
        }
      });

      expect(fit.durationMs, `seed ${String(seed)}`).toBeCloseTo(start / 48, 5);
      expect(gapsOf(fit).map((g) => [g.afterSegmentId, g.lengthMs]), `seed ${String(seed)}`)
        .toEqual(truths.filter((t) => t.gapMs > 0).map((t) => [t.part.id, t.gapMs]));
    }

    for (const what of ['no_voice', 'fits', 'fits with holds', 'needs_rerecording', 'does_not_fit', 'calm']) {
      expect(seen.get(what) ?? 0, what).toBeGreaterThan(20);
    }
  });
});

describe('fit: directed cases', () => {
  it('8998, 8999, 9000 and 9001 ms over three freeze points', () => {
    const fitted = [8998, 8999, 9000, 9001].map((deficit) => only(fitOf([threePoints(10_000 + deficit)])));
    expect(fitted.map(holdsOf)).toEqual([[2999, 2999, 3000], [2999, 3000, 3000], [3000, 3000, 3000], [3000, 3000, 3001]]);
    expect(fitted.map((s) => s.result)).toEqual(['fits', 'fits', 'fits', 'needs_rerecording']);
    expect(fitted.map((s) => s.missingMs)).toEqual([8998, 8999, 9000, 9001]);
    for (const s of fitted) {
      expect(s.holds.map((h) => [h.marker, h.atContentMs])).toEqual([['one', 2000], ['two', 5000], [null, 10_000]]);
    }
  });

  it('a deficit over the live bound does not fit, and its holds still sum to it', () => {
    const at = only(fitOf([threePoints(40_000)]));
    expect([at.result, holdsOf(at)]).toEqual(['needs_rerecording', [10_000, 10_000, 10_000]]);
    const over = only(fitOf([threePoints(40_001)]));
    expect([over.result, holdsOf(over)]).toEqual(['does_not_fit', [10_000, 10_000, 10_001]]);
  });

  it('a freeze point that gets no time has no hold', () => {
    expect(only(fitOf([threePoints(10_001)])).holds).toEqual([{ marker: null, atContentMs: 10_000, holdMs: 1 }]);
  });

  it('positions and lengths follow the rate of the recording', () => {
    const s = only(fitOf([threePoints(12_100, {
      rate: 44_100, contentSamples: 485_100, markers: [['one', 88_200], ['two', 242_550]],
    })]));
    expect(s.contentMs).toBe(11_000);
    expect(s.holds).toEqual([
      { marker: 'one', atContentMs: 2000, holdMs: 366 }, { marker: 'two', atContentMs: 5500, holdMs: 367 },
      { marker: null, atContentMs: 11_000, holdMs: 367 },
    ]);
  });

  it('a marker recorded at the very end counts once, as the end', () => {
    const s = only(fitOf([threePoints(13_000, { markers: [['one', 96_000], ['two', 480_000]] })]));
    expect(s.holds.map((h) => [h.marker, h.holdMs])).toEqual([['one', 1500], [null, 1500]]);
  });

  it('a 5000 ms gap is its own item', () => {
    const withVoice = (voice: number): NarrationFit => fitOf([plain('a', 0, 5000, voice), plain('b', 10_000, 5000, 4000)]);
    // Speech that ends inside the gap, with the pause kept.
    const inside = withVoice(9700);
    expect(inside.items.map((i) => i.kind)).toEqual(['segment', 'gap', 'segment']);
    expect(gapsOf(inside)).toEqual([{ kind: 'gap', afterSegmentId: 'a', startMs: 5000, lengthMs: 5000 }]);
    expect(segmentsOf(inside).map((s) => [s.startMs, holdsOf(s), s.result])).toEqual([[0, [], 'fits'], [10_000, [], 'fits']]);

    // 3000 ms beyond it: the gap does not count toward the freeze limit.
    const beyond = withVoice(12_700);
    expect(segmentsOf(beyond).map((s) => [s.startMs, holdsOf(s), s.result]))
      .toEqual([[0, [3000], 'fits'], [13_000, [], 'fits']]);
    expect(gapsOf(beyond)).toEqual([{ kind: 'gap', afterSegmentId: 'a', startMs: 8000, lengthMs: 5000 }]);
    expect(beyond.durationMs).toBe(18_000);

    expect(segmentsOf(withVoice(12_701))[0]?.result).toBe('needs_rerecording');
  });

  it("the first segment keeps the file's start time", () => {
    const fit = fitOf([plain('a', 1500, 5000, 5700), plain('b', 6500, 5000, 5000)]);
    expect(segmentsOf(fit).map((s) => s.startMs)).toEqual([1500, 7500]);
    expect(gapsOf(fit)).toEqual([]);
    expect(fit.durationMs).toBe(12_500);
  });

  it("an estimate is cut at the next narration's start, the last one at the timeline's end", () => {
    const missing = (id: string, start: number, estimatedDurationMs: number): Part =>
      ({ ...plain(id, start, 5000, 'missing'), estimatedDurationMs });
    const fitted = segmentsOf(fitOf([missing('a', 0, 4000), missing('b', 5000, 9000), missing('c', 12_000, 9000)]));
    expect(fitted.map((s) => s.narration)).toEqual([
      { narrationSegmentId: 'a_voice', source: 'estimate', startMs: 0, endMs: 4000, voicePath: null },
      // The gap of 2000 ms after b is room too.
      { narrationSegmentId: 'b_voice', source: 'estimate', startMs: 5000, endMs: 12_000, voicePath: null },
      { narrationSegmentId: 'c_voice', source: 'estimate', startMs: 12_000, endMs: 17_000, voicePath: null },
    ]);
    for (const s of fitted) expect(s).toMatchObject({ voiceState: 'missing', result: 'no_voice', missingMs: 0, holds: [] });
  });

  it('a log without narrationTiming, deficit over 3000 ms, quiet waits: needs_rerecording', () => {
    const { capture } = threePoints(0).log;
    const old = (voice: number): FitSegment => only(fitOf([{ ...threePoints(voice), log: { capture } }]));
    expect(old(13_000)).toMatchObject({ result: 'fits', holds: [{ marker: null, atContentMs: 10_000, holdMs: 3000 }] });
    // 15000 ms is more than a live hold at the end alone can add, so the waits' ends and the markers count.
    expect(old(25_000)).toMatchObject({ result: 'needs_rerecording', holds: [{ marker: null, holdMs: 15_000 }] });
    expect(old(40_001).result).toBe('does_not_fit');
  });

  it("the live rule uses the file's own length, not the recorded one", () => {
    // Recorded with a live hold of 5000 ms at the end.
    const part = (voice: number): Part =>
      ({ ...plain('a', 0, 5000, voice), log: logOf({ contentSamples: 480_000, holdPoints: [END] }) });
    expect(only(fitOf([part(14_000)]))).toMatchObject({ contentMs: 10_000, missingMs: 4000, result: 'needs_rerecording' });
    // 6000 ms over the recording, 11000 ms over the file.
    expect(only(fitOf([part(16_000)]))).toMatchObject({ missingMs: 6000, result: 'does_not_fit' });
  });

  it('voice first off: above the freeze bound a new recording still helps', () => {
    expect(only(fitOf([plain('a', 0, 5000, 8000)], false)).result).toBe('fits');
    expect(only(fitOf([plain('a', 0, 5000, 8001)], false)).result).toBe('needs_rerecording');
    expect(only(fitOf([plain('a', 0, 5000, 15_001)], false)).result).toBe('does_not_fit');
  });
});

// ---- Projects on disk ------------------------------------------------------------------------------------------------

const temp = useTempDir('krate-demo-p14-fit-');
const importer = createNarrationImporter();

const fitProject = async (project: NarrationTestProject): Promise<NarrationFit> => importer.fit(await project.open());

describe('fit on a project', () => {
  it('reads the logs and the voices, and writes nothing', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', markers: [{ marker: 'middle', atMs: 2000 }], voice: { durationMs: 6700 } },
      { id: 'two', voice: { state: 'stale' } },
      { id: 'three', voice: { durationMs: 7000 }, recording: { holds: [{ actionIndex: null, holdMs: 2000 }] } },
    ]);
    const before = listTree(temp.path);
    const fit = await fitProject(project);
    expect(listTree(temp.path)).toEqual(before);
    expect(fit).toEqual({ durationMs: 19_000, items: [
      {
        kind: 'segment', segmentId: 'one', startMs: 0, contentMs: 5000, voiceState: 'current', result: 'fits', missingMs: 2000,
        holds: [{ marker: 'middle', atContentMs: 2000, holdMs: 1000 }, { marker: null, atContentMs: 5000, holdMs: 1000 }],
        narration: { narrationSegmentId: 'one_voice', source: 'voice', startMs: 0, endMs: 6700, voicePath: 'voice/one_voice.wav' },
      },
      {
        kind: 'segment', segmentId: 'two', startMs: 7000, contentMs: 5000, voiceState: 'stale', result: 'no_voice', missingMs: 0,
        holds: [],
        narration: { narrationSegmentId: 'two_voice', source: 'estimate', startMs: 7000, endMs: 10_000, voicePath: null },
      },
      {
        kind: 'segment', segmentId: 'three', startMs: 12_000, contentMs: 7000, voiceState: 'current', result: 'fits',
        missingMs: 0, holds: [],
        narration: {
          narrationSegmentId: 'three_voice', source: 'voice', startMs: 12_000, endMs: 19_000,
          voicePath: 'voice/three_voice.wav',
        },
      },
    ] });
  });

  it('validate after the recording changes no fit, nor does a deleted report', async () => {
    // The loaded plugin's tail was short in `one`, so its marker is holdable, and long in `two`, so its marker is not.
    // The validator assumes 2000 ms and says the opposite of both.
    const note: DemoFileAction = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 200 };
    const project = await buildNarrationProject(temp.path, [
      {
        id: 'one', actions: [note, wait(1000), marker('early'), wait(4000)], voice: { durationMs: 6700 },
        recording: { holdPoints: [{ actionIndex: 2, marker: 'early' }, END] },
      },
      {
        id: 'two', actions: [note, wait(3000), marker('late'), wait(2000)], voice: { durationMs: 7000 },
        recording: { holdPoints: [END] },
      },
    ]);
    const reportFile = path.join(project.dir, 'validation', 'validation-report.json');

    const before = await fitProject(project);
    expect(segmentsOf(before).map((s) => s.holds)).toEqual([
      [{ marker: 'early', atContentMs: 1000, holdMs: 1000 }, { marker: null, atContentMs: 5000, holdMs: 1000 }],
      [{ marker: null, atContentMs: 5000, holdMs: 2000 }],
    ]);

    fs.rmSync(reportFile);
    expect(await fitProject(project)).toEqual(before);

    const io = { cwd: temp.path, env: project.env, stdout: (): void => undefined, stderr: (): void => undefined };
    expect(await validateCommand([project.dir], io)).toBe(0);
    const report = JSON.parse(fs.readFileSync(reportFile, 'utf8')) as ValidationReport;
    expect(report.outline.flatMap((s) => s.markers.map((m) => m.holdable))).toEqual([false, true]);
    expect(await fitProject(project)).toEqual(before);
  });

  it('an inserted segment changes nothing else', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one' },
      { id: 'two', markers: [{ marker: 'middle', atMs: 2000 }], voice: { durationMs: 7700 } },
      { id: 'three', voice: { durationMs: 6000 } },
    ]);
    const before = segmentsOf(await fitProject(project));
    expect(before.map(holdsOf)).toEqual([[], [1500, 1500], [1000]]);

    await project.editDemo((demo) => {
      const [first, ...rest] = demo.segments;
      if (first === undefined) throw new Error('the project has no segment');
      const extra = { ...first, id: 'extra', startTimeMs: 5000, actions: [wait(4000)], narrationSegmentId: 'extra_voice' };
      return {
        ...demo, targetDurationMs: demo.targetDurationMs + 4000,
        segments: [first, extra, ...rest.map((s) => ({ ...s, startTimeMs: s.startTimeMs + 4000 }))],
        narration: [...demo.narration,
          { id: 'extra_voice', demoSegmentId: 'extra', text: 'More.', estimatedDurationMs: 2000 }],
      };
    });
    // Only the new segment has no recording.
    await expect(fitProject(project)).rejects.toMatchObject({ data: ['extra'] });
    await project.recordSegment('extra');

    const after = segmentsOf(await fitProject(project));
    expect(after.map((s) => s.segmentId)).toEqual(['one', 'extra', 'two', 'three']);
    const kept = (s: FitSegment | undefined): unknown => [s?.contentMs, s?.holds, s?.result, s?.missingMs];
    expect([after[0], after[2], after[3]].map(kept)).toEqual(before.map(kept));
  });

  it('a log without narrationTiming has one freeze point, the end', async () => {
    const project = await buildNarrationProject(temp.path, [{
      id: 'one', markers: [{ marker: 'middle', atMs: 2000 }], voice: { durationMs: 7000 },
      recording: { narrationTiming: false },
    }]);
    expect(only(await fitProject(project)).holds).toEqual([{ marker: null, atContentMs: 5000, holdMs: 2000 }]);
  });

  it('refuses without a recording, naming the segments', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', recording: false }, { id: 'two' }, { id: 'three', recording: false },
    ]);
    const error: unknown = await fitProject(project).catch((e: unknown) => e);
    if (!(error instanceof NarrationError)) throw new Error(`a NarrationError expected, got ${String(error)}`);
    expect(error.name_).toBe('not_recorded');
    expect(error.data).toEqual(['one', 'three']);
    expect(error.message).toMatch(/one, three$/);
  });

  it('reads the status once, and not at all when the caller gives one', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'one' }]);
    const { demo, pm } = await project.open();
    let reads = 0;
    const counted: ProjectManager = { ...pm, status: (): Promise<StatusReport> => {
      reads += 1;
      return pm.status();
    } };
    const fit = await importer.fit({ demo, pm: counted });
    expect(reads).toBe(1);
    expect(await importer.fit({ demo, pm: counted, status: await pm.status() })).toEqual(fit);
    expect(reads).toBe(1);
  });
});

describe('segmentResult', () => {
  it('each result, with not_recorded instead of a refusal', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'fits' },
      { id: 'again', voice: { durationMs: 8700 } }, // 4000 ms at one point
      { id: 'never', voice: { durationMs: 15_701 } }, // 11001 ms
      { id: 'mute', voice: { state: 'missing' } },
      { id: 'blank', recording: false },
      { id: 'nothing', voice: { state: 'missing' }, recording: false },
    ]);
    const open = await project.open();
    const results: (readonly [string, string])[] = [];
    for (const { id } of open.demo.segments) results.push([id, await importer.segmentResult(open, id)]);
    expect(results).toEqual([
      ['fits', 'fits'], ['again', 'needs_rerecording'], ['never', 'does_not_fit'], ['mute', 'no_voice'],
      ['blank', 'not_recorded'], ['nothing', 'not_recorded'],
    ]);
    await expect(importer.segmentResult(open, 'nobody')).rejects.toThrow('nobody');
  });

  it("uses the caller's voices when it has them", async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'one' }]);
    const voices: VoiceTimings = new Map([['one', {
      narrationSegmentId: 'one_voice', demoSegmentId: 'one', state: 'current', sha256: 'b'.repeat(64), durationMs: 9000,
    }]]);
    expect(await importer.segmentResult(await project.open(), 'one')).toBe('fits');
    expect(await importer.segmentResult(await project.open(), 'one', voices)).toBe('needs_rerecording');
  });
});
