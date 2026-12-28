// compile with live holds (specs/krate-demo-phase14/tasks.md T030, plan section 3.4; spec FR-021, FR-050, DS7, SC-007).
// Sample arithmetic is recomputed here with Math.round(ms * 48) (48 kHz). The example plugin's release is the 2000 ms
// allowance, so a wait is a hold point only when every note before it ended at least 2000 ms earlier.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo, CompiledSegment } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { splitHold } from '../../src/narration/holds.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo } from '../../src/validator/gate.ts';
import { liveHoldPoints, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { SegmentHold } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { demoBytes, exampleContext, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p14-holds-');

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
const set = (value: number): unknown => ({ type: 'set_parameter', parameterId: 'filter.cutoff', value });
const ramp = (value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value, rampDurationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const events = (list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
const on = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOn', channel: 0, note: n, velocity: 100 });
const off = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOff', channel: 0, note: n });
const pattern = (patternId: string): unknown => ({ type: 'midi', action: 'play_pattern', patternId });
const highlight = (durationMs?: number): unknown => ({
  type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control',
  arguments: { style: 'demo_focus', ...(durationMs === undefined ? {} : { durationMs }) },
});

const at48k = (ms: number): number => Math.round(ms * 48);

type Holds = ReadonlyMap<string, readonly SegmentHold[]>;
const intro = (...holds: readonly SegmentHold[]): Holds => new Map([['intro', holds]]);

interface Demo {
  readonly validated: ValidatedDemo;
  readonly compileWith: (holds?: Holds) => Promise<CompiledDemo>;
}

/** Validates one segment of `actions` (no errors) and writes it to the temp directory. */
function demoOf(actions: readonly unknown[]): Demo {
  const bytes = demoBytes(oneSegmentFile(actions));
  const context = exampleContext({ presentationSchema: readFixtureJson('example/presentation-schema.json') });
  const { report, validated } = validateDemo(bytes, context);
  expect(report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (validated === undefined) throw new Error('not issued');
  const demoFilePath = path.join(tmp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const options = { demoFilePath, sampleRate: 48000, blockSize: 256 };
  return {
    validated,
    compileWith: (holds) => compile(validated, holds === undefined ? options : { ...options, holds }),
  };
}

function only(compiled: CompiledDemo): CompiledSegment {
  const segment = compiled.segments[0];
  if (segment === undefined) throw new Error('no segment');
  return segment;
}

/**
 * The marker (action 4) and the end are the only hold points: action 3's wait ends at the marker's moment, and the
 * second note of action 2 sounds when action 6's wait ends.
 */
const MARKER = 4;
const MARKER_MS = 3000;
const TWO_POINTS: readonly unknown[] = [
  set(0.3), highlight(), events([on(0, 60), off(500, 60), on(3100, 62), off(3200, 62)]), wait(3000), marker('middle'),
  set(0.5), wait(200), ramp(0.9, 1000), highlight(500), pattern('pattern.low_pulse'), wait(3000), marker('last'),
];
const SPLIT: readonly SegmentHold[] = [{ actionIndex: MARKER, holdMs: 1000 }, { actionIndex: null, holdMs: 1001 }];

const indexOf = (item: { readonly path: string }): number => Number(item.path.split('/')[4]);

/** `items` as they must come out: 1000 ms later when their action comes after the marker, else as they were. */
const moved = (items: readonly { readonly path: string }[]): unknown[] => items.map((item) => {
  if (indexOf(item) <= MARKER) return item;
  const { atMs, sample } = item as { readonly atMs?: number; readonly sample?: number };
  if (atMs === undefined) throw new Error(`${item.path} has no time`);
  return { ...item, atMs: atMs + 1000, ...(sample === undefined ? {} : { sample: sample + 48000 }) };
});

/** Wire entries as they must come out: 48000 samples later from the marker's moment on. */
const later = (entries: readonly { readonly sample: number | string }[]): unknown[] =>
  entries.map((e) => (Number(e.sample) < at48k(MARKER_MS) ? e : { ...e, sample: Number(e.sample) + 48000 }));

describe('SC-007 a deficit of 2001 ms over a marker and the end', () => {
  it('2001 ms split 1000 and 1001', async () => {
    const { validated, compileWith } = demoOf(TWO_POINTS);
    const source = (oneSegmentFile(TWO_POINTS) as unknown as DemoFile).segments[0];
    if (source === undefined) throw new Error('no segment');
    const points = liveHoldPoints(resolveSegment(
      source, 0, indexCatalog(validated.snapshot), releaseModel(validated.runConfiguration, validated.pluginFacts)));
    expect(points.map((p) => p.actionIndex)).toEqual([MARKER, null]);
    const split = splitHold(2001, points.length);
    const holds = points.map((p, k) => ({ actionIndex: p.actionIndex, holdMs: split[k] ?? 0 }));
    expect(holds).toEqual(SPLIT);
    expect(only(await compileWith(intro(...holds))).holds).toEqual(SPLIT);
  });

  it('items after the marker are 48000 samples later, and every item before it is unchanged', async () => {
    const { compileWith } = demoOf(TWO_POINTS);
    const plain = only(await compileWith());
    const held = only(await compileWith(intro(...SPLIT)));

    expect(held.transitions).toEqual(moved(plain.transitions));
    expect(held.transitions.map(indexOf)).toEqual([0, 5, 7]);
    expect(held.midi.map(indexOf)).toEqual([2, 9]);
    expect(held.midi.slice(1)).toEqual(moved(plain.midi.slice(1)));
    // Of the action that is under way at the marker, only the events after the marker move.
    expect(held.midi[0]).toEqual({
      ...plain.midi[0],
      steps: [on(0, 60), off(500, 60), on(4100, 62), off(4200, 62)].map((event) => ({ kind: 'event', event })),
    });
    expect(held.liveActions).toEqual(moved(plain.liveActions));
    expect(held.liveActions.map((a) => a.sample)).toEqual([0, at48k(4200)]);
    expect(held.markers).toEqual(moved(plain.markers));
    expect(held.markers.map((m) => m.sample)).toEqual([at48k(MARKER_MS), at48k(7200)]);

    expect(held.dry.params).toEqual(later(plain.dry.params));
    expect(held.dry.params.at(-1)?.sample).toBe(at48k(5200));
    expect(held.dry.notes).toEqual(later(plain.dry.notes));
    expect(held.dry.notes.map((n) => n.sample)).toEqual([0, 500, 4100, 4200, 4200, 4600, 4700, 5100].map(at48k));
  });

  it('the content is 2001 ms longer; the action paths and the demo hash are equal', async () => {
    const { compileWith } = demoOf(TWO_POINTS);
    const plain = await compileWith();
    const held = await compileWith(intro(...SPLIT));
    expect(held.demoSha256).toBe(plain.demoSha256);
    expect(only(plain).durationMs).toBe(6200);
    expect(only(held).durationMs).toBe(8201);
    expect(only(held).durationSamples).toBe(at48k(8201));
    expect(only(held).actionCount).toBe(only(plain).actionCount);
    const paths = (s: CompiledSegment): string[] =>
      [...s.transitions, ...s.midi, ...s.liveActions, ...s.markers].map((x) => x.path);
    expect(paths(only(held))).toEqual(paths(only(plain)));
  });

  it('the result is frozen and the caller\'s own list is not', async () => {
    const hold = { actionIndex: MARKER, holdMs: 1000 };
    const list = [hold];
    const held = only(await demoOf(TWO_POINTS).compileWith(new Map([['intro', list]])));
    expect(held.holds).toEqual(list);
    expect(Object.isFrozen(held.holds)).toBe(true);
    expect(Object.isFrozen(held.holds?.[0])).toBe(true);
    expect(Object.isFrozen(list)).toBe(false);
    expect(Object.isFrozen(hold)).toBe(false);
  });
});

describe('FR-021 no holds', () => {
  it('without holds the result is deep-equal, for an empty map and an empty list too, with no new member', async () => {
    const { compileWith } = demoOf(TWO_POINTS);
    const plain = await compileWith();
    expect('holds' in only(plain)).toBe(false);
    for (const holds of [new Map<string, readonly SegmentHold[]>(), intro()]) {
      const result = await compileWith(holds);
      expect(result).toStrictEqual(plain);
      expect('holds' in only(result)).toBe(false);
    }
  });
});

describe('FR-021 refuses', () => {
  /** compile refuses `holds` with `invalid_request` and a message that contains `says`. */
  async function refused(holds: Holds, says: string): Promise<void> {
    const error: unknown = await demoOf(TWO_POINTS).compileWith(holds).then(() => undefined, (e: unknown) => e);
    if (!(error instanceof EngineError)) throw new Error(`not refused with an EngineError: ${String(error)}`);
    expect(error.name_).toBe('invalid_request');
    expect(error.message).toContain(says);
  }

  it('refuses an unknown segment', async () => {
    await refused(new Map([['outro', [{ actionIndex: null, holdMs: 1000 }]]]), 'outro');
  });

  it('refuses an unknown index', async () => {
    for (const actionIndex of [TWO_POINTS.length, -1, 0.5]) {
      await refused(intro({ actionIndex, holdMs: 1000 }), `no action ${String(actionIndex)}`);
    }
  });

  it('refuses an action that is no hold point', async () => {
    // A set, the wait whose moment the marker stands for, a busy wait, and the marker whose moment the end stands for.
    for (const actionIndex of [0, 3, 6, 11]) {
      await refused(intro({ actionIndex, holdMs: 1000 }), `action ${String(actionIndex)} is no hold point`);
    }
  });

  it('refuses a repeated index', async () => {
    for (const actionIndex of [MARKER, null]) {
      await refused(intro({ actionIndex, holdMs: 1000 }, { actionIndex, holdMs: 1 }), 'more than one hold');
    }
  });

  it('refuses a value that is 0, negative or not whole', async () => {
    for (const holdMs of [0, -1, 0.5, NaN, Infinity]) {
      await refused(intro({ actionIndex: MARKER, holdMs }), `${String(holdMs)} ms`);
    }
  });
});

describe('DS7 a hold inside a sequence', () => {
  it('gap inside play_events: later steps of the same sequence move and earlier ones do not', async () => {
    const { compileWith } = demoOf([
      wait(1000), events([on(0, 40), off(100, 40), on(5000, 43), off(5100, 43)]), wait(3000), wait(5000),
    ]);
    const held = only(await compileWith(intro({ actionIndex: 0, holdMs: 500 }, { actionIndex: 2, holdMs: 1000 })));
    const form = held.midi[0];
    if (form?.kind !== 'sequence') throw new Error('not a sequence');
    // The first hold moves the whole action; the second, at 4000 in the file's times, only what comes after it.
    expect(form.atMs).toBe(1500);
    expect(form.steps).toEqual([on(0, 40), off(100, 40), on(6000, 43), off(6100, 43)]
      .map((event) => ({ kind: 'event', event })));
    expect(held.dry.notes.map((n) => n.sample)).toEqual([1500, 1600, 7500, 7600].map(at48k));
    expect(held.durationMs).toBe(10500);
  });
});

describe('FR-050 highlight', () => {
  // The highlight starts at 3000. The hold points: action 1 at 3000, 3 at 4000, 5 at 5000, the end at 6000.
  const AT_3000 = 1;
  const AT_4000 = 3;
  const AT_5000 = 5;

  /** The compiled highlight of `durationMs` under `holds`: its time and its duration. */
  async function compiled(durationMs: number, ...holds: readonly SegmentHold[]): Promise<readonly unknown[]> {
    const { compileWith } = demoOf([
      note(60, 200), wait(3000), highlight(durationMs), wait(1000), set(0.2), wait(1000), set(0.3), wait(1000),
    ]);
    const action = only(await compileWith(intro(...holds))).liveActions[0];
    expect(action?.presentation).toMatchObject({
      action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' },
    });
    return [action?.atMs, action?.presentation?.arguments?.durationMs];
  }

  it('highlight: a hold inside it lengthens it', async () => {
    expect(await compiled(2000, { actionIndex: AT_4000, holdMs: 700 })).toEqual([3000, 2700]);
  });

  it('highlight: a hold at the moment it ends lengthens it', async () => {
    expect(await compiled(2000, { actionIndex: AT_5000, holdMs: 700 })).toEqual([3000, 2700]);
  });

  it('highlight: a hold at its start moves it and leaves its duration', async () => {
    expect(await compiled(2000, { actionIndex: AT_3000, holdMs: 700 })).toEqual([3700, 2000]);
  });

  it('highlight: a hold after its end changes nothing', async () => {
    expect(await compiled(2000, { actionIndex: null, holdMs: 700 })).toEqual([3000, 2000]);
    expect(await compiled(1999, { actionIndex: AT_5000, holdMs: 700 })).toEqual([3000, 1999]);
  });

  it('highlight: two holds inside add both, judged in the file\'s own times', async () => {
    expect(await compiled(2500, { actionIndex: AT_3000, holdMs: 5000 }, { actionIndex: AT_4000, holdMs: 700 },
      { actionIndex: AT_5000, holdMs: 701 }, { actionIndex: null, holdMs: 9 })).toEqual([8000, 3901]);
  });

  it('highlight: the result is capped at 600000', async () => {
    expect(await compiled(599_500, { actionIndex: AT_4000, holdMs: 499 })).toEqual([3000, 599_999]);
    expect(await compiled(599_500, { actionIndex: AT_4000, holdMs: 501 })).toEqual([3000, 600_000]);
  });
});
