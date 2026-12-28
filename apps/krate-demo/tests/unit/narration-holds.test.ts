// The hold arithmetic and the live rule (specs/krate-demo-phase14/plan.md section 3.7, PD4, PD15; spec DS6, DS8, FR-032,
// FR-047; tasks.md T017). The limits are written out here, not read from the constants under test.

import { describe, expect, it } from 'vitest';

import {
  assumedHoldPoints, deficitMs, fileNarrationWait, freezePoints, planLiveHolds, pointsUpTo, splitHold, waitDeficitMs,
} from '../../src/narration/holds.ts';
import type { PlannedSegment, SegmentFacts, VoiceTiming, VoiceTimings } from '../../src/narration/index.ts';
import type { HoldPointRef } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileSegment } from '../../src/validator/types.ts';
import { oneSegmentFile } from '../helpers/demo-files.ts';

const SHA = 'a'.repeat(64);
const END: HoldPointRef = { actionIndex: null, marker: null };
const waitPoint = (actionIndex: number): HoldPointRef => ({ actionIndex, marker: null });
const markerPoint = (actionIndex: number, marker: string): HoldPointRef => ({ actionIndex, marker });

const sum = (values: readonly number[]): number => values.reduce((a, b) => a + b, 0);

const facts = (
  id: string, startTimeMs: number, contentMs: number, holdPoints: readonly HoldPointRef[] = [END],
): SegmentFacts => ({ id, startTimeMs, contentMs, holdPoints });

/** Voices by demo segment ID: a `current` one by its length in ms, any other by its state. */
function voicesOf(entries: Readonly<Record<string, number | 'missing' | 'stale' | 'unusable'>>): VoiceTimings {
  return new Map(Object.entries(entries).map(([id, v]): [string, VoiceTiming] => {
    const base = { narrationSegmentId: `${id}_voice`, demoSegmentId: id };
    return [id, typeof v === 'number' ? { ...base, state: 'current', sha256: SHA, durationMs: v } : { ...base, state: v }];
  }));
}

function only(planned: readonly PlannedSegment[]): PlannedSegment {
  const first = planned[0];
  if (first === undefined || planned.length !== 1) throw new Error(`one segment expected, got ${String(planned.length)}`);
  return first;
}

/** What was decided for one segment: `voice`, or the reason for the file's own timing. */
const decision = (p: PlannedSegment): string => p.timing.reason ?? p.timing.source;
const holdsOf = (p: PlannedSegment): readonly number[] => p.timing.holds.map((h) => h.holdMs);

describe('deficitMs (DS6, PD4)', () => {
  it('the pause is kept after every narration but the last', () => {
    expect(deficitMs(5000, false, 5000, 0)).toBe(300);
    expect(deficitMs(5000, true, 5000, 0)).toBe(0);
    expect(deficitMs(5100, true, 5000, 0)).toBe(100);
  });

  it('the gap the file leaves is used first, and not for the last segment', () => {
    expect(deficitMs(6000, false, 5000, 1000)).toBe(300);
    expect(deficitMs(6000, false, 5000, 5000)).toBe(0);
    expect(deficitMs(6000, true, 5000, 5000)).toBe(1000);
  });

  it('exactly equal gives 0, and a part of a millisecond over gives 1', () => {
    expect(deficitMs(4700, false, 5000, 0)).toBe(0);
    expect(deficitMs(4700.2, false, 5000, 0)).toBe(1);
    expect(deficitMs(5000.2, true, 5000, 0)).toBe(1);
    // One sample at 48 kHz.
    expect(deficitMs(5000 + 1 / 48, true, 5000, 0)).toBe(1);
  });

  it('a value that is whole in exact arithmetic is not rounded up', () => {
    expect(0.1 + 0.2).toBeGreaterThan(0.3);
    expect(deficitMs(0.1 + 0.2, true, 0.3, 0)).toBe(0);
    const three = (0.1 + 0.2) * 10;
    expect(three).toBeGreaterThan(3);
    expect(deficitMs(three, true, 1, 0)).toBe(2);
  });
});

describe('the narration wait (specs/krate-demo-phase22 FR-013)', () => {
  it('waitDeficitMs: up to 300 ms after the voice, rounded up as deficitMs is', () => {
    expect([4000, 4700, 4700.2, 4701, 9000].map((voiceMs) => waitDeficitMs(voiceMs, 5000))).toEqual([0, 0, 1, 1, 4300]);
    // 1e-9 ms over a whole number is a rounding error, not a part of a millisecond.
    expect(waitDeficitMs(4700 + 1e-9, 5000)).toBe(0);
  });

  it('pointsUpTo: every point without a wait or up to a last one, else those at or before it', () => {
    const points = [waitPoint(0), markerPoint(2, 'mid'), waitPoint(3), markerPoint(5, 'late'), END];
    expect(pointsUpTo(undefined, points)).toEqual(points);
    expect(pointsUpTo({ actionIndex: 3, endMs: 4000, isLastAction: false }, points))
      .toEqual([waitPoint(0), markerPoint(2, 'mid'), waitPoint(3)]);
    expect(pointsUpTo({ actionIndex: 6, endMs: 9000, isLastAction: true }, points)).toEqual(points);
  });

  it('voice first off: the freeze bound counts the markers up to the wait, and the wait', () => {
    const segment = { ...facts('a', 0, 9000, [markerPoint(1, 'mid'), waitPoint(2), markerPoint(4, 'late'), END]),
      narrationWait: { actionIndex: 2, endMs: 5000, isLastAction: false } };
    const plan = (voiceMs: number): PlannedSegment =>
      only(planLiveHolds([segment], voicesOf({ a: voiceMs }), { voiceFirst: false }));
    expect(decision(plan(10_700))).toBe('voice_first_off');
    expect(plan(10_701).timing.holds).toEqual([{ actionIndex: 1, holdMs: 3000 }, { actionIndex: 2, holdMs: 3001 }]);
  });
});

describe('splitHold (DS6)', () => {
  it.each([
    [2001, 2, [1000, 1001]],
    [9000, 3, [3000, 3000, 3000]],
    [8999, 3, [2999, 3000, 3000]],
    [8998, 3, [2999, 2999, 3000]],
    [1, 3, [0, 0, 1]],
    [777, 1, [777]],
  ])('%i ms over %i', (deficit, points, expected) => {
    expect(splitHold(deficit, points)).toEqual(expected);
  });

  it('the sum is the deficit, and no hold is more than 1 ms longer than another', () => {
    for (let points = 1; points <= 7; points++) {
      for (const deficit of [1, 2, 6, 7, 8, 299, 2001, 9001, 59_999]) {
        const holds = splitHold(deficit, points);
        const what = `${String(deficit)} over ${String(points)}`;
        expect(holds, what).toHaveLength(points);
        expect(sum(holds), what).toBe(deficit);
        expect(Math.max(...holds) - Math.min(...holds), what).toBeLessThanOrEqual(1);
        // The longer ones are the later ones.
        expect([...holds].sort((a, b) => a - b), what).toEqual(holds);
      }
    }
  });
});

describe('planLiveHolds (plan section 3.7, DS8)', () => {
  it.each(['missing', 'stale', 'unusable'] as const)("a %s voice: the file's timing, no_current_voice", (state) => {
    const planned = only(planLiveHolds([facts('a', 0, 5000)], voicesOf({ a: state })));
    expect(planned).toEqual({
      segmentId: 'a',
      timing: {
        narrationSegmentId: 'a_voice', voiceState: state, source: 'file', reason: 'no_current_voice',
        holdPoints: [END], holds: [],
      },
    });
  });

  it('a voice that fits: voice with no holds', () => {
    const planned = only(planLiveHolds([facts('a', 0, 5000)], voicesOf({ a: 5000 })));
    expect(planned).toEqual({
      segmentId: 'a',
      timing: {
        narrationSegmentId: 'a_voice', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 5000, source: 'voice',
        holdPoints: [END], holds: [],
      },
    });
  });

  it("the holds follow the points' time order, and the points carry no time", () => {
    const points = [
      { ...waitPoint(0), atMs: 1000 }, { ...markerPoint(3, 'mid'), atMs: 2500 }, { ...END, atMs: 5000 },
    ];
    const planned = only(planLiveHolds([facts('a', 0, 5000, points)], voicesOf({ a: 7000 })));
    expect(decision(planned)).toBe('voice');
    expect(planned.timing.holds).toEqual([
      { actionIndex: 0, holdMs: 666 }, { actionIndex: 3, holdMs: 667 }, { actionIndex: null, holdMs: 667 },
    ]);
    expect(planned.timing.holdPoints).toEqual([waitPoint(0), markerPoint(3, 'mid'), END]);
    expect(planned).not.toHaveProperty('misfit');
  });

  it('a point that gets no time has no hold (FR-021 takes positive holds only)', () => {
    const segments = [facts('a', 0, 5000, [waitPoint(0), waitPoint(2), END])];
    const planned = only(planLiveHolds(segments, voicesOf({ a: 5001 })));
    expect(planned.timing.holds).toEqual([{ actionIndex: null, holdMs: 1 }]);
  });

  it('the gap before the next segment and the pause after the narration count', () => {
    const planned = planLiveHolds([facts('a', 0, 5000), facts('b', 7000, 5000)], voicesOf({ a: 7000, b: 5000 }));
    expect(planned.map(holdsOf)).toEqual([[300], []]);
  });

  it('live_bound just above 10000 ms per point', () => {
    const segments = [facts('a', 0, 5000, [markerPoint(1, 'mid'), END])];
    const fits = only(planLiveHolds(segments, voicesOf({ a: 25_000 })));
    expect(decision(fits)).toBe('voice');
    expect(holdsOf(fits)).toEqual([10_000, 10_000]);

    const refused = only(planLiveHolds(segments, voicesOf({ a: 25_001 })));
    expect(decision(refused)).toBe('live_bound');
    expect(refused.timing).toMatchObject({
      source: 'file', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 25_001, holds: [],
    });
    expect(refused.misfit).toEqual({ neededMs: 25_001, roomMs: 5000, limitMs: 20_000, limit: 'live_bound' });
  });

  it('misfit: the needed time holds the pause, the room holds the gap (the example of plan section 3.5)', () => {
    const planned = planLiveHolds([facts('a', 0, 4000), facts('b', 5000, 5000)], voicesOf({ a: 21_000, b: 'missing' }));
    expect(planned[0]?.misfit).toEqual({ neededMs: 21_300, roomMs: 5000, limitMs: 10_000, limit: 'live_bound' });
    expect(planned[1]).not.toHaveProperty('misfit');
  });

  it('segment_limit at 120001 ms and not at 120000 ms', () => {
    const segments = [facts('a', 0, 115_000)];
    const fits = only(planLiveHolds(segments, voicesOf({ a: 120_000 })));
    expect(decision(fits)).toBe('voice');
    expect(holdsOf(fits)).toEqual([5000]);

    const refused = only(planLiveHolds(segments, voicesOf({ a: 120_001 })));
    expect(decision(refused)).toBe('segment_limit');
    expect(refused.timing.holds).toEqual([]);
    expect(refused.misfit).toEqual({ neededMs: 120_001, roomMs: 115_000, limitMs: 120_000, limit: 'segment_limit' });
  });

  it('timeline_limit in file order: an accepted segment uses up the room, a refused one does not', () => {
    // The file ends at 7670000 ms, so 10000 ms can be added in all.
    const segments = [
      facts('a', 0, 5000), facts('b', 5000, 5000), facts('c', 10_000, 5000), facts('d', 15_000, 5000),
      facts('e', 7_665_000, 5000),
    ];
    const planned = planLiveHolds(segments, voicesOf({
      a: 10_700, // 6000 ms: accepted, 4000 ms left
      b: 9701, // 5001 ms: refused by the timeline
      c: 30_000, // refused by the live bound (its gap to d is 0)
      d: 'missing',
      e: 9000, // 4000 ms: exactly the rest
    }));
    expect(planned.map((p) => p.segmentId)).toEqual(['a', 'b', 'c', 'd', 'e']);
    expect(planned.map(decision)).toEqual(['voice', 'timeline_limit', 'live_bound', 'no_current_voice', 'voice']);
    expect(planned.map(holdsOf)).toEqual([[6000], [], [], [], [4000]]);
    expect(planned[1]?.misfit).toEqual({ neededMs: 10_001, roomMs: 5000, limitMs: 7_680_000, limit: 'timeline_limit' });

    const oneMore = planLiveHolds(segments, voicesOf({ a: 10_700, b: 'missing', c: 'missing', d: 'missing', e: 9001 }));
    expect(oneMore.map(decision)).toEqual(
      ['voice', 'no_current_voice', 'no_current_voice', 'no_current_voice', 'timeline_limit']);
  });

  it('a voice that lengthens a run from below 600000 ms to above it gets its time', () => {
    const segments = [facts('a', 0, 5000), facts('b', 590_000, 5000)];
    // The file ends at 595000 ms; the holds end it at 605000 ms.
    const planned = planLiveHolds(segments, voicesOf({ a: 'missing', b: 15_000 }));
    expect(planned.map(decision)).toEqual(['no_current_voice', 'voice']);
    expect(planned.map(holdsOf)).toEqual([[], [10_000]]);
  });

  it('a segment that breaks two limits gets the first', () => {
    const segments = [facts('a', 7_560_000, 119_000)];
    // 10001 ms at one point: over the live bound, over 120000 ms and over 7680000 ms.
    expect(decision(only(planLiveHolds(segments, voicesOf({ a: 129_001 }))))).toBe('live_bound');
    // 5000 ms: over 120000 ms and over 7680000 ms.
    expect(decision(only(planLiveHolds(segments, voicesOf({ a: 124_000 }))))).toBe('segment_limit');
  });

  it('voice first off: live holds only above the freeze bound (FR-047)', () => {
    const off = { voiceFirst: false };
    const segments = [facts('a', 0, 5000)];
    for (const voiceMs of [5000, 8000]) {
      const planned = only(planLiveHolds(segments, voicesOf({ a: voiceMs }), off));
      expect(decision(planned)).toBe('voice_first_off');
      expect(planned.timing).toMatchObject({ source: 'file', voiceSha256: SHA, voiceDurationMs: voiceMs, holds: [] });
      expect(planned).not.toHaveProperty('misfit');
    }
    const above = only(planLiveHolds(segments, voicesOf({ a: 8001 }), off));
    expect(decision(above)).toBe('voice');
    expect(holdsOf(above)).toEqual([3001]);

    expect(decision(only(planLiveHolds(segments, voicesOf({ a: 'missing' }), off)))).toBe('no_current_voice');
    expect(decision(only(planLiveHolds(segments, voicesOf({ a: 15_001 }), off)))).toBe('live_bound');
  });

  it('voice first off: the freeze bound counts markers and the end, never waits', () => {
    const off = { voiceFirst: false };
    const segments = [facts('a', 0, 5000, [waitPoint(0), markerPoint(1, 'mid'), waitPoint(3), END])];
    expect(decision(only(planLiveHolds(segments, voicesOf({ a: 11_000 }), off)))).toBe('voice_first_off');
    const above = only(planLiveHolds(segments, voicesOf({ a: 11_001 }), off));
    expect(decision(above)).toBe('voice');
    expect(holdsOf(above)).toEqual([1500, 1500, 1500, 1501]);
  });

  it('no segments: an empty plan; a segment without a voice timing is an error that names it', () => {
    expect(planLiveHolds([], new Map())).toEqual([]);
    expect(() => planLiveHolds([facts('a', 0, 5000)], new Map())).toThrow(/segment a$/);
  });
});

describe('freezePoints (DS6)', () => {
  it('the markers, then the end; waits never', () => {
    expect(freezePoints([waitPoint(0), markerPoint(1, 'one'), waitPoint(4), markerPoint(5, 'two'), END]))
      .toEqual([{ marker: 'one' }, { marker: 'two' }, { marker: null }]);
    expect(freezePoints([waitPoint(0), END])).toEqual([{ marker: null }]);
  });
});

describe('assumedHoldPoints (FR-032, PD15)', () => {
  const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
  const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
  const note = (durationMs: number): unknown =>
    ({ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs });

  function segmentOf(actions: readonly unknown[]): DemoFileSegment {
    const segment = (oneSegmentFile(actions) as unknown as DemoFile).segments[0];
    if (segment === undefined) throw new Error('oneSegmentFile gave no segment');
    return segment;
  }

  it("every wait's end, every marker and the end, in time order, also while a note sounds", () => {
    const actions = [note(5000), wait(1000), note(100), marker('early'), wait(500), wait(500), marker('mid'), note(100),
      wait(2000), note(10), wait(4000)];
    // Each marker stands at the end of the wait before it, so it counts for both; the last wait ends the segment.
    expect(assumedHoldPoints(segmentOf(actions)))
      .toEqual([markerPoint(3, 'early'), waitPoint(4), markerPoint(6, 'mid'), waitPoint(8), END]);
  });

  it('one per moment: the end, else the first marker, else the wait', () => {
    const actions = [marker('start'), marker('again'), wait(1000), marker('one'), marker('two'), wait(500), marker('last')];
    expect(assumedHoldPoints(segmentOf(actions))).toEqual([markerPoint(0, 'start'), markerPoint(3, 'one'), END]);
    expect(assumedHoldPoints(segmentOf([wait(1000)]))).toEqual([END]);
  });

  it('the first narration wait keeps its point against a marker and beside the end (specs/krate-demo-phase22 PD5)', () => {
    const until = (durationMs: number): unknown => ({ type: 'wait', durationMs, untilNarrationEnds: true });
    const atWait = segmentOf([wait(500), until(1000), marker('ready'), wait(500), until(500), marker('later'), wait(500)]);
    expect(assumedHoldPoints(atWait)).toEqual([waitPoint(0), waitPoint(1), waitPoint(3), markerPoint(5, 'later'), END]);
    expect(fileNarrationWait(atWait)).toEqual({ actionIndex: 1, endMs: 1500, isLastAction: false });

    const lastMoment = segmentOf([until(1000), marker('done')]);
    expect(assumedHoldPoints(lastMoment)).toEqual([waitPoint(0), END]);
    expect(fileNarrationWait(lastMoment)).toEqual({ actionIndex: 0, endMs: 1000, isLastAction: false });

    const lastAction = segmentOf([wait(500), until(1000)]);
    expect(assumedHoldPoints(lastAction)).toEqual([waitPoint(0), END]);
    expect(fileNarrationWait(lastAction)).toEqual({ actionIndex: 1, endMs: 1500, isLastAction: true });
    expect(fileNarrationWait(segmentOf([wait(1000)]))).toBeUndefined();
  });
});
