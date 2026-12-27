// The narration part of a run (specs/krate-demo-phase14/plan.md section 3.5; spec FR-020, FR-022, FR-047; tasks.md T036):
// the segments as `compile` resolves them, planned by the real live rule behind a fixture importer. The limits and the
// warning texts are written out here.

import { describe, expect, it } from 'vitest';

import { planNarration } from '../../src/engine/narration-plan.ts';
import type { RunNarration } from '../../src/engine/narration-plan.ts';
import { planLiveHolds } from '../../src/narration/holds.ts';
import type { SegmentFacts, VoiceTiming, VoiceTimings } from '../../src/narration/index.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo } from '../../src/validator/gate.ts';
import type { PluginFacts } from '../../src/validator/host-profile.ts';
import type { HoldPointRef } from '../../src/validator/timeline.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';
import { fixtureImporter } from '../helpers/fixture-importer.ts';

const SHA = 'b'.repeat(64);
const END: HoldPointRef = { actionIndex: null, marker: null };

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
const set = (value: number): unknown => ({ type: 'set_parameter', parameterId: 'filter.cutoff', value });
const note = (durationMs: number): unknown => ({ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs });

interface SegmentInput { readonly id: string; readonly startTimeMs: number; readonly actions: readonly unknown[] }

/** The issued result for a file of these segments. */
function validatedOf(segments: readonly SegmentInput[], pluginFacts?: PluginFacts): ValidatedDemo {
  const files = segments.map(({ id, startTimeMs, actions }) => oneSegmentFile(actions, {
    segment: { id, startTimeMs, narrationSegmentId: `${id}_voice` },
    narration: { id: `${id}_voice`, demoSegmentId: id },
  }));
  const membersOf = (key: 'segments' | 'narration'): unknown[] => files.flatMap((f) => f[key] as unknown[]);
  const doc = { ...files[0], targetDurationMs: 60_000, segments: membersOf('segments'), narration: membersOf('narration') };
  const result = validateDemo(demoBytes(doc), exampleContext(pluginFacts === undefined ? {} : { pluginFacts }));
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('not issued');
  return result.validated;
}

/** Voices by demo segment ID: a `current` one by its length in ms, or a missing one. */
function voicesOf(entries: Readonly<Record<string, number | 'missing'>>): VoiceTimings {
  return new Map(Object.entries(entries).map(([id, v]): [string, VoiceTiming] => {
    const base = { narrationSegmentId: `${id}_voice`, demoSegmentId: id };
    return [id, v === 'missing' ? { ...base, state: v } : { ...base, state: 'current', sha256: SHA, durationMs: v }];
  }));
}

/** `planNarration` with the real live rule; `facts` is what the importer was given. */
function plan(validated: ValidatedDemo, voices: VoiceTimings, voiceFirst = true):
  RunNarration & { readonly facts: readonly SegmentFacts[] } {
  const calls: (readonly SegmentFacts[])[] = [];
  const importer = fixtureImporter({ members: {
    planHolds: (segments, v) => {
      calls.push(segments);
      return planLiveHolds(segments, v, { voiceFirst });
    },
  } });
  const narration = planNarration(importer, validated, validated.document, voices);
  expect(calls).toHaveLength(1);
  return { ...narration, facts: calls[0] ?? [] };
}

const messages = (n: RunNarration): readonly string[] => [...n.warnings.values()].map((w) => w.message);

describe('planNarration (plan section 3.5)', () => {
  const three = (): ValidatedDemo => validatedOf([
    { id: 'one', startTimeMs: 0, actions: [wait(2000), set(0.4), wait(1000), marker('mid'), wait(1000)] },
    { id: 'two', startTimeMs: 5000, actions: [set(0.5), wait(6000)] },
    { id: 'three', startTimeMs: 11_000, actions: [set(0.6), wait(3000)] },
  ]);

  it('voices for two of three segments: voice, voice, and file with no_current_voice', () => {
    // one: 7700 + 300 ms needed, 4000 + 1000 ms room, so 3000 ms over three points. two: 5000 + 300 ms in 6000 ms.
    const n = plan(three(), voicesOf({ one: 7700, two: 5000, three: 'missing' }));
    const holds = [{ actionIndex: 0, holdMs: 1000 }, { actionIndex: 3, holdMs: 1000 }, { actionIndex: null, holdMs: 1000 }];
    expect([...n.timings]).toEqual([
      ['one', {
        narrationSegmentId: 'one_voice', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 7700, source: 'voice',
        holdPoints: [{ actionIndex: 0, marker: null }, { actionIndex: 3, marker: 'mid' }, END], holds,
      }],
      ['two', {
        narrationSegmentId: 'two_voice', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 5000, source: 'voice',
        holdPoints: [END], holds: [],
      }],
      ['three', {
        narrationSegmentId: 'three_voice', voiceState: 'missing', source: 'file', reason: 'no_current_voice',
        holdPoints: [END], holds: [],
      }],
    ]);
    // Only non-empty lists reach `compile`.
    expect([...n.holds]).toEqual([['one', holds]]);
    expect(n.warnings.size).toBe(0);
  });

  it('the hold points of the log have exactly actionIndex and marker', () => {
    const n = plan(three(), voicesOf({ one: 7700, two: 5000, three: 'missing' }));
    const points = [...n.timings.values()].flatMap((t) => t.holdPoints);
    expect(points).toHaveLength(5);
    for (const p of points) expect(Object.keys(p).sort()).toEqual(['actionIndex', 'marker']);
  });

  it("every segment of the file is planned, in file order, with the file's start and content length", () => {
    const n = plan(three(), voicesOf({ one: 'missing', two: 'missing', three: 'missing' }));
    expect(n.facts.map((f) => [f.id, f.startTimeMs, f.contentMs]))
      .toEqual([['one', 0, 4000], ['two', 5000, 6000], ['three', 11_000, 3000]]);
    expect([...n.timings.keys()]).toEqual(['one', 'two', 'three']);
    expect(n.holds.size).toBe(0);
    expect(n.warnings.size).toBe(0);
  });

  it("the loaded plugin's tail decides the points: a long one removes the middle marker and gives live_bound", () => {
    const facts = (tailSamples: string): PluginFacts => ({
      buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 }, tailSamples,
    });
    const segments = [{ id: 'one', startTimeMs: 0, actions: [note(500), wait(1500), marker('mid'), wait(3000)] }];
    const voices = voicesOf({ one: 19_500 }); // 15000 ms over the content

    // At 48 kHz a tail of 48000 samples (1000 ms) ends at the marker.
    const short = plan(validatedOf(segments, facts('48000')), voices);
    expect(short.timings.get('one')).toMatchObject({
      source: 'voice', holdPoints: [{ actionIndex: 2, marker: 'mid' }, END],
      holds: [{ actionIndex: 2, holdMs: 7500 }, { actionIndex: null, holdMs: 7500 }],
    });
    expect(short.warnings.size).toBe(0);

    const long = plan(validatedOf(segments, facts('96000')), voices);
    expect(long.timings.get('one')).toMatchObject({ source: 'file', reason: 'live_bound', holdPoints: [END], holds: [] });
    expect(long.holds.size).toBe(0);
    expect([...long.warnings.keys()]).toEqual(['one']);
  });
});

describe('the narration_does_not_fit warning (FR-022)', () => {
  const two = (): ValidatedDemo => validatedOf([
    { id: 'one', startTimeMs: 0, actions: [set(0.4), wait(4000)] },
    { id: 'two', startTimeMs: 5000, actions: [set(0.5), wait(5000)] },
  ]);

  it('live_bound: the example of plan section 3.5', () => {
    const n = plan(two(), voicesOf({ one: 21_000, two: 5000 }));
    expect([...n.warnings]).toEqual([['one', {
      name: 'narration_does_not_fit',
      message: 'the narration needs 21300 ms, the segment has 5000 ms and live holds can add 10000 ms: '
        + "recorded with the file's timing",
      segmentId: 'one',
    }]]);
    expect(n.timings.get('two')?.source).toBe('voice');
  });

  it('a voice length with a part of a millisecond is shown in whole milliseconds, rounded up as the deficit is', () => {
    const n = plan(two(), voicesOf({ one: 'missing', two: 15_000 + 1 / 48 }));
    expect(messages(n)).toEqual([
      "the narration needs 15001 ms, the segment has 5000 ms and live holds can add 10000 ms: recorded with the file's timing",
    ]);
  });

  it('segment_limit names the longest segment', () => {
    const validated = validatedOf([{ id: 'one', startTimeMs: 0, actions: [set(0.4), wait(60_000), wait(55_000)] }]);
    const n = plan(validated, voicesOf({ one: 121_000 }));
    expect(n.timings.get('one')?.reason).toBe('segment_limit');
    expect(messages(n)).toEqual([
      'the narration needs 121000 ms, the segment has 115000 ms and a segment can last at most 120000 ms: '
        + "recorded with the file's timing",
    ]);
  });

  it('timeline_limit names the longest timeline', () => {
    const validated = validatedOf([
      { id: 'one', startTimeMs: 0, actions: [set(0.4), wait(5000)] },
      { id: 'two', startTimeMs: 5000, actions: [set(0.5), wait(5000)] },
      { id: 'three', startTimeMs: 7_670_000, actions: [set(0.6), wait(5000)] },
    ]);
    const n = plan(validated, voicesOf({ one: 10_700, two: 'missing', three: 'missing' }));
    expect(n.timings.get('one')?.reason).toBe('timeline_limit');
    expect(messages(n)).toEqual([
      'the narration needs 11000 ms, the segment has 5000 ms and the whole timeline can last at most 7680000 ms: '
        + "recorded with the file's timing",
    ]);
  });
});

describe('voice first off (FR-047)', () => {
  const one = (): ValidatedDemo => validatedOf([{ id: 'one', startTimeMs: 0, actions: [set(0.4), wait(5000)] }]);

  it("a deficit within the freeze bound: the file's timing with voice_first_off, no hold and no warning", () => {
    const n = plan(one(), voicesOf({ one: 8000 }), false);
    expect(n.timings.get('one')).toMatchObject({ source: 'file', reason: 'voice_first_off', holds: [] });
    expect(n.holds.size).toBe(0);
    expect(n.warnings.size).toBe(0);
  });

  it('a deficit above the freeze bound: live holds', () => {
    const n = plan(one(), voicesOf({ one: 8001 }), false);
    expect(n.timings.get('one')?.source).toBe('voice');
    expect([...n.holds]).toEqual([['one', [{ actionIndex: null, holdMs: 3001 }]]]);
    expect(n.warnings.size).toBe(0);
  });
});
