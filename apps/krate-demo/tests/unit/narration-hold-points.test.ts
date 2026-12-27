// The live hold points of a resolved segment (specs/krate-demo-phase14/tasks.md T015, plan section 3.2; spec DS6 and
// SC-007's directed cases). `null` in `actionIndex` is the segment's end. The narration wait's own point:
// specs/krate-demo-phase22/plan.md section 3.2 and PD5, spec FR-013.

import { describe, expect, it } from 'vitest';

import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import type { PluginFacts } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { liveHoldPoints, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { HoldPoint, ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const catalog = indexCatalog(exampleSnapshot());

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const narrationWait = (durationMs: number): unknown => ({ type: 'wait', durationMs, untilNarrationEnds: true });
const note = (durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs });
const events = (list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
const on = (timeMs: number): unknown => ({ timeMs, type: 'noteOn', channel: 0, note: 60, velocity: 100 });
const off = (timeMs: number): unknown => ({ timeMs, type: 'noteOff', channel: 0, note: 60 });
const ramp = (rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.9, rampDurationMs });
const sweep = (durationMs: number): unknown =>
  ({ type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs, halfCycles: 2 });
const loadPreset = (): unknown => ({ type: 'load_preset', presetId: 'preset.bass.round' });
const highlight = (): unknown => ({ type: 'presentation', action: 'highlight', elementId: 'filter.cutoff' });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
const mod = (value: number, rampDurationMs: number): unknown => ({ type: 'midi', action: 'mod_wheel', value, rampDurationMs });
const pedal = (down: boolean): unknown => ({ type: 'midi', action: 'sustain_pedal', down });
const program = (): unknown => ({ type: 'midi', action: 'program_change', program: 3 });

function resolve(actions: readonly unknown[], facts?: PluginFacts, index = 0): ResolvedSegment {
  const source = (oneSegmentFile(actions) as unknown as DemoFile).segments[0];
  if (source === undefined) throw new Error('oneSegmentFile gave no segment');
  return resolveSegment(source, index, catalog, releaseModel(DEFAULT_RUN_CONFIGURATION, facts));
}

const points = (actions: readonly unknown[], facts?: PluginFacts): readonly HoldPoint[] =>
  liveHoldPoints(resolve(actions, facts));

const waitPoint = (actionIndex: number, atMs: number): HoldPoint => ({ actionIndex, marker: null, atMs });
const markerPoint = (actionIndex: number, name: string, atMs: number): HoldPoint =>
  ({ actionIndex, marker: name, atMs });
const endPoint = (atMs: number): HoldPoint => ({ actionIndex: null, marker: null, atMs });

describe('liveHoldPoints (DS6)', () => {
  it('quiet wait: its end is a point, also when a note starts at that same moment', () => {
    expect(points([wait(1000), highlight(), wait(500)])).toEqual([waitPoint(0, 1000), endPoint(1500)]);
    expect(points([wait(1000), note(500), wait(2500)])).toEqual([waitPoint(0, 1000), endPoint(3500)]);
  });

  it('quiet wait: a ramp or a preset load that starts at its end does not count against it either', () => {
    expect(points([wait(1000), ramp(500), wait(500)])).toEqual([waitPoint(0, 1000), endPoint(1500)]);
    expect(points([wait(1000), loadPreset(), wait(300)])).toEqual([waitPoint(0, 1000), endPoint(1300)]);
  });

  it('busy wait: a note of an earlier action still sounds, its release included', () => {
    const quietAt = 500 + LIMITS.releaseAllowanceMs;
    expect(points([note(500), wait(400), highlight(), wait(3000)])).toEqual([endPoint(3400)]);
    expect(points([note(500), wait(quietAt - 1), highlight(), wait(1000)])).toEqual([endPoint(quietAt + 999)]);
    expect(points([note(500), wait(quietAt), highlight(), wait(1000)]))
      .toEqual([waitPoint(1, quietAt), endPoint(quietAt + 1000)]);
  });

  it('busy wait: a ramp or a sweep still runs', () => {
    for (const transition of [ramp, sweep]) {
      expect(points([transition(1000), wait(999), highlight(), wait(500)])).toEqual([endPoint(1499)]);
      expect(points([transition(1000), wait(1000), highlight(), wait(500)]))
        .toEqual([waitPoint(1, 1000), endPoint(1500)]);
    }
  });

  it('busy wait: a preset load settles', () => {
    const settle = LIMITS.settleMs;
    expect(points([loadPreset(), wait(settle - 1), highlight(), wait(500)])).toEqual([endPoint(settle + 499)]);
    expect(points([loadPreset(), wait(settle), highlight(), wait(500)]))
      .toEqual([waitPoint(1, settle), endPoint(settle + 500)]);
  });

  it('busy wait: a controller ramp still runs; a wheel that rests away from its default is quiet', () => {
    expect(points([mod(90, 1000), wait(999), highlight(), wait(500)])).toEqual([endPoint(1499)]);
    expect(points([mod(90, 1000), wait(1000), highlight(), wait(500)])).toEqual([waitPoint(1, 1000), endPoint(1500)]);
    // A ramp that starts where the wait ends does not count against it.
    expect(points([wait(1000), mod(90, 500), wait(500)])).toEqual([waitPoint(0, 1000), endPoint(1500)]);
  });

  it('busy wait: a program change settles', () => {
    const settle = LIMITS.settleMs;
    expect(points([program(), wait(settle - 1), highlight(), wait(500)])).toEqual([endPoint(settle + 499)]);
    expect(points([program(), wait(settle), highlight(), wait(500)])).toEqual([waitPoint(1, settle), endPoint(settle + 500)]);
    expect(points([wait(1000), program(), wait(settle)])).toEqual([waitPoint(0, 1000), endPoint(1000 + settle)]);
  });

  it('busy wait: a pedal holds the note until the lift plus the release', () => {
    const held = (gapMs: number): readonly unknown[] =>
      [pedal(true), note(500), wait(3000), pedal(false), wait(gapMs), highlight(), wait(1000)];
    expect(points(held(1999))).toEqual([endPoint(5999)]);
    expect(points(held(2000))).toEqual([waitPoint(4, 5000), endPoint(6000)]);
  });

  it('gap inside play_events: a wait that ends in a silent gap is a point, one that ends in a note is none', () => {
    // Sounds from 0 to 2100 and from 5000 to 7100 (release 2000 ms); the action itself runs to 5100.
    const phrase = events([on(0), off(100), on(5000), off(5100)]);
    expect(points([phrase, wait(3000), highlight(), wait(2050), highlight(), wait(3000)]))
      .toEqual([waitPoint(1, 3000), endPoint(8050)]);
  });

  it('a note belongs to the action index in its path, not to the segment or the event index', () => {
    // Segment 5: the note of action 10 starts where wait 9 ends, and counts for wait 11 only.
    const actions = [
      ...Array.from({ length: 9 }, highlight), wait(1000), events([on(0), off(100)]), wait(500), highlight(), wait(2000),
    ];
    expect(liveHoldPoints(resolve(actions, undefined, 5))).toEqual([waitPoint(9, 1000), endPoint(3500)]);
  });

  it('a holdable marker is a point and a marker that is not holdable is none', () => {
    expect(points([marker('start'), wait(1000)])).toEqual([markerPoint(0, 'start', 0), endPoint(1000)]);
    expect(points([marker('start'), note(500), wait(1000)])).toEqual([endPoint(1000)]);
    expect(points([note(500), wait(1000), marker('busy'), wait(1500), marker('quiet'), wait(100)]))
      .toEqual([markerPoint(4, 'quiet', 2500), endPoint(2600)]);
  });

  it('a wait stays a point beside a marker that a note at the same moment makes not holdable', () => {
    expect(points([wait(1000), marker('m'), note(500), wait(2500)])).toEqual([waitPoint(0, 1000), endPoint(3500)]);
  });

  it('the end always counts', () => {
    expect(points([note(500), wait(500)])).toEqual([endPoint(500)]);
    expect(points([highlight()])).toEqual([endPoint(0)]);
  });

  it('one moment counts once: the end, else the first marker, else the wait', () => {
    expect(points([wait(1000), marker('last')])).toEqual([endPoint(1000)]);
    expect(points([wait(500), marker('a'), marker('b'), wait(500)])).toEqual([markerPoint(1, 'a', 500), endPoint(1000)]);
  });

  it('the result is in time order', () => {
    expect(points([
      marker('start'), wait(1000), highlight(), wait(1000), marker('mid'), wait(1000), highlight(), wait(1000),
    ])).toEqual([
      markerPoint(0, 'start', 0), waitPoint(1, 1000), markerPoint(4, 'mid', 2000), waitPoint(5, 3000), endPoint(4000),
    ]);
  });

  it('a larger plugin tail removes the middle marker', () => {
    const facts = (tailSamples: string): PluginFacts => ({
      buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 }, tailSamples,
    });
    const actions = [note(500), wait(1500), marker('middle'), wait(3000)];
    // At 48 kHz a tail of 48000 samples (1000 ms) ends at the marker; one of 48048 (1001 ms) does not.
    expect(points(actions, facts('48000'))).toEqual([markerPoint(2, 'middle', 1500), endPoint(4500)]);
    expect(points(actions, facts('48048'))).toEqual([endPoint(4500)]);
  });
});

describe('the hold point of a narration wait (krate-demo-phase22 FR-013)', () => {
  it('a marker at its end does not take its place', () => {
    expect(points([narrationWait(500), marker('a'), wait(500)])).toEqual([waitPoint(0, 500), endPoint(1000)]);
    // The same segment without the flag has the marker, as before.
    expect(points([wait(500), marker('a'), wait(500)])).toEqual([markerPoint(1, 'a', 500), endPoint(1000)]);
  });

  it('a marker elsewhere stays a point', () => {
    expect(points([marker('a'), narrationWait(500), wait(500), marker('b'), wait(500)]))
      .toEqual([markerPoint(0, 'a', 0), waitPoint(1, 500), markerPoint(3, 'b', 1000), endPoint(1500)]);
  });

  it('with an action after it at the last moment it stays beside the end', () => {
    for (const last of [highlight(), marker('last')]) {
      expect(points([wait(500), narrationWait(500), last])).toEqual([waitPoint(0, 500), waitPoint(1, 1000), endPoint(1000)]);
      expect(points([wait(500), wait(500), last])).toEqual([waitPoint(0, 500), endPoint(1000)]);
    }
  });

  it('as the last action it gives the end only', () => {
    expect(points([wait(500), narrationWait(500)])).toEqual([waitPoint(0, 500), endPoint(1000)]);
  });

  it('only the first one is protected', () => {
    expect(points([narrationWait(500), highlight(), narrationWait(500), marker('a'), wait(500)]))
      .toEqual([waitPoint(0, 500), markerPoint(3, 'a', 1000), endPoint(1500)]);
    expect(points([narrationWait(500), highlight(), narrationWait(500), highlight()])).toEqual([waitPoint(0, 500), endPoint(1000)]);
  });
});
