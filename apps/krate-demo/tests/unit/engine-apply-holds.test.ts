// Plan 3.3, PD1 (specs/krate-demo-phase14/tasks.md T016; spec DS7): live holds applied to a resolved segment.

import { describe, expect, it } from 'vitest';

import { applyHolds, holdMoments, shiftAt } from '../../src/engine/apply-holds.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { resolveSegment } from '../../src/validator/timeline.ts';
import type { ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const catalog = indexCatalog(exampleSnapshot());
const RELEASE_MS = 50;

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
const set = (value: number): unknown => ({ type: 'set_parameter', parameterId: 'filter.cutoff', value });
const ramp = (value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value, rampDurationMs });
const sweep = (durationMs: number): unknown =>
  ({ type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs, halfCycles: 1 });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const events = (list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
const on = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOn', channel: 0, note: n, velocity: 100 });
const off = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOff', channel: 0, note: n });
const loadPreset = (): unknown => ({ type: 'load_preset', presetId: 'preset.bass.round' });

/** Every resolved object is frozen, so a write to the input throws in every case below. */
function deepFreeze<T>(value: T): T {
  if (typeof value === 'object' && value !== null) {
    Object.values(value).forEach(deepFreeze);
    Object.freeze(value);
  }
  return value;
}

function resolve(actions: readonly unknown[]): ResolvedSegment {
  const source = (oneSegmentFile(actions) as unknown as DemoFile).segments[0];
  if (source === undefined) throw new Error('oneSegmentFile gave no segment');
  return deepFreeze(resolveSegment(source, 0, catalog, { releaseMs: RELEASE_MS, fromPluginTail: false }));
}

const actionTimes = (r: ResolvedSegment): number[] => r.actions.map((a) => a.atMs);

describe('holdMoments', () => {
  it('a wait at its end, the last wait at the segment end, a marker at its own time, null at the segment end', () => {
    const resolved = resolve([wait(300), marker('m'), wait(200), set(0.5), wait(100)]);
    expect(holdMoments(resolved, [
      { actionIndex: 0, holdMs: 1 }, { actionIndex: 1, holdMs: 2 }, { actionIndex: 4, holdMs: 3 },
      { actionIndex: null, holdMs: 4 },
    ])).toEqual([
      { actionIndex: 0, atMs: 300, holdMs: 1 }, { actionIndex: 1, atMs: 300, holdMs: 2 },
      { actionIndex: 4, atMs: 600, holdMs: 3 }, { actionIndex: null, atMs: 600, holdMs: 4 },
    ]);
  });
});

describe('shiftAt', () => {
  const moments = [{ actionIndex: 2, atMs: 300, holdMs: 1000 }];

  it('counts a hold at a smaller action index, also at the same moment', () => {
    expect(shiftAt(moments, 3, 300)).toBe(1000);
    expect(shiftAt(moments, 2, 300)).toBe(0);
    expect(shiftAt(moments, 1, 300)).toBe(0);
  });

  it('counts a hold at an earlier moment, also for an action with a smaller index', () => {
    expect(shiftAt(moments, 0, 301)).toBe(1000);
    expect(shiftAt(moments, 0, 299)).toBe(0);
  });
});

describe('applyHolds (DS7)', () => {
  it('a marker that carries a hold keeps its place; at its moment a larger index moves and a smaller one stays', () => {
    const resolved = resolve([wait(300), set(0.1), marker('m'), set(0.2), marker('n'), wait(200)]);
    const held = applyHolds(resolved, [{ actionIndex: 2, holdMs: 1000 }]);
    expect(actionTimes(held)).toEqual([0, 300, 300, 1300, 1300, 1300]);
    expect(held.markers.map((m) => [m.marker, m.atMs])).toEqual([['m', 300], ['n', 1300]]);
    expect(held.transitions.map((t) => [t.startMs, t.endMs])).toEqual([[300, 300], [1300, 1300]]);
    expect(held.durationMs).toBe(1500);
  });

  it('a hold at a wait moves the action right after it and keeps the wait', () => {
    const held = applyHolds(resolve([set(0.1), wait(300), set(0.2), wait(200)]), [{ actionIndex: 1, holdMs: 1000 }]);
    expect(actionTimes(held)).toEqual([0, 0, 1300, 1300]);
    expect(held.durationMs).toBe(1500);
  });

  it('a later note of an earlier play_events moves, the earlier note stays, and no length changes', () => {
    const resolved = resolve([
      events([on(0, 40), off(100, 40), on(500, 43), off(700, 43)]), wait(300), marker('m'), wait(700),
    ]);
    const held = applyHolds(resolved, [{ actionIndex: 2, holdMs: 1000 }]);
    expect(held.notes.map((n) => [n.note, n.onMs, n.offMs, n.soundsUntilMs]))
      .toEqual([[40, 0, 100, 150], [43, 1500, 1700, 1750]]);
    expect(held.actions[0]).toEqual({ ...resolved.actions[0], atMs: 0, endMs: 1700 });
    expect(held.durationMs).toBe(2000);
  });

  it('a note, ramp or sweep that ended before the point, or exactly at it, is unchanged', () => {
    const resolved = resolve([
      note(40, 250), ramp(0.7, 200), wait(200), sweep(100), wait(100), marker('m'), wait(200),
    ]);
    // The note sounds until 300 and the sweep ends at 300: the hold's own moment.
    const held = applyHolds(resolved, [{ actionIndex: 5, holdMs: 1000 }]);
    expect(held.notes).toEqual(resolved.notes);
    expect(held.transitions).toEqual(resolved.transitions);
    expect(held.actions.slice(0, 6)).toEqual(resolved.actions.slice(0, 6));
    expect(held.durationMs).toBe(1500);
  });

  it('a note, ramp and sweep after the point move whole, by the same time as their action', () => {
    const resolved = resolve([wait(300), note(40, 100), ramp(0.7, 80), wait(200), sweep(90), wait(200)]);
    const held = applyHolds(resolved, [{ actionIndex: 0, holdMs: 1000 }]);
    expect(actionTimes(held)).toEqual([0, 1300, 1300, 1300, 1500, 1500]);
    expect(held.actions.map((a) => a.endMs)).toEqual([undefined, 1400, 1380, undefined, 1590, undefined]);
    expect(held.notes.map((n) => [n.onMs, n.offMs, n.soundsUntilMs])).toEqual([[1300, 1400, 1450]]);
    expect(held.transitions.map((t) => [t.startMs, t.endMs])).toEqual([[1300, 1380], [1500, 1590]]);
  });

  it('a clear moves with its action', () => {
    const resolved = resolve([loadPreset(), wait(300), loadPreset(), wait(200)]);
    const held = applyHolds(resolved, [{ actionIndex: 1, holdMs: 1000 }]);
    expect(held.clears.map((c) => c.atMs)).toEqual([0, 1300]);
    expect(actionTimes(held)).toEqual([0, 0, 1300, 1300]);
  });

  it('a hold moves the controllers after it, a ramp whole, and none before it; where they start and go stays', () => {
    const midi = (action: string, members: Record<string, unknown>): unknown => ({ type: 'midi', action, ...members });
    const bend = (timeMs: number, value: number): unknown => ({ timeMs, type: 'pitchBend', channel: 0, value });
    const resolved = resolve([
      events([bend(100, 9000), bend(500, 8192)]), midi('mod_wheel', { value: 100, rampDurationMs: 300 }), wait(300), marker('m'),
      midi('mod_wheel', { value: 0, rampDurationMs: 80 }), midi('sustain_pedal', { down: true }), wait(300),
      midi('sustain_pedal', { down: false }), wait(100),
    ]);
    const held = applyHolds(resolved, [{ actionIndex: 3, holdMs: 1000 }]);
    // The first wheel ramp ends at 300, the hold's own moment.
    expect(held.controllers.map((c) => [c.path, c.startMs, c.endMs])).toEqual([
      ['/segments/0/actions/1', 0, 300],
      ['/segments/0/actions/0/events/0', 100, 100],
      ['/segments/0/actions/4', 1300, 1380],
      ['/segments/0/actions/5', 1300, 1300],
      ['/segments/0/actions/0/events/1', 1500, 1500],
      ['/segments/0/actions/7', 1600, 1600],
    ]);
    expect(held.controllers.map((c) => [c.from, c.to])).toEqual([[0, 100], [8192, 9000], [100, 0], [0, 127], [9000, 8192], [127, 0]]);
  });

  it('an end hold adds to durationMs only', () => {
    const resolved = resolve([note(40, 100), wait(300), set(0.2), marker('m'), wait(200), marker('end')]);
    expect(applyHolds(resolved, [{ actionIndex: null, holdMs: 1000 }])).toEqual({ ...resolved, durationMs: 1500 });
  });

  it('two holds add up for everything after both, in any list order, and durationMs grows by their exact sum', () => {
    const resolved = resolve([wait(300), set(0.1), wait(200), set(0.2), marker('m'), wait(100)]);
    const holds = [{ actionIndex: 0, holdMs: 1000 }, { actionIndex: 2, holdMs: 1001 }];
    const held = applyHolds(resolved, holds);
    expect(actionTimes(held)).toEqual([0, 1300, 1300, 2501, 2501, 2501]);
    expect(held.markers.map((m) => m.atMs)).toEqual([2501]);
    expect(held.durationMs).toBe(resolved.durationMs + 2001);
    expect(applyHolds(resolved, [...holds].reverse())).toEqual(held);
  });

  it('only times change: every other member is as it was, and no member is added', () => {
    const resolved = resolve([wait(300), note(40, 100), ramp(0.7, 80), loadPreset(), marker('m'), wait(200)]);
    const held = applyHolds(resolved, [{ actionIndex: 0, holdMs: 1000 }]);
    const TIMES = new Set(['atMs', 'endMs', 'startMs', 'onMs', 'offMs', 'soundsUntilMs', 'durationMs']);
    const timeless = (r: ResolvedSegment): string =>
      JSON.stringify(r, (key, value: unknown) => (TIMES.has(key) ? 'time' : value));
    expect(timeless(held)).toBe(timeless(resolved));
    expect(held.actions.map((a) => Object.keys(a))).toEqual(resolved.actions.map((a) => Object.keys(a)));
  });

  it('an empty list returns the same object', () => {
    const resolved = resolve([wait(300), set(0.1), wait(200)]);
    expect(applyHolds(resolved, [])).toBe(resolved);
  });

  it('the input object is not modified', () => {
    const resolved = resolve([wait(300), note(40, 100), marker('m'), wait(200)]);
    const before = structuredClone(resolved);
    const held = applyHolds(resolved, [{ actionIndex: 0, holdMs: 1000 }]);
    expect(held).not.toBe(resolved);
    expect(resolved).toEqual(before);
  });
});
