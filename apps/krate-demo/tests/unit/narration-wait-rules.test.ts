// The three rules of the narration wait, a `wait` with `untilNarrationEnds` (specs/krate-demo-phase22/plan.md section 3.2,
// PD3, PD4; spec FR-012, FR-019, SC-010, SC-033; tasks.md T031 and correction 9), through the full validator.

import { describe, expect, it } from 'vitest';

import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEMO_TYPES, IN_DEPTH_TYPES } from '../../src/validator/demo-types.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { hasUsedNarrationWait, narrationWaitOf, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';
import { typeDemo } from '../helpers/type-demos.ts';
import type { NarrationWaits } from '../helpers/type-demos.ts';

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const narrationWait = (durationMs: number): unknown => ({ type: 'wait', durationMs, untilNarrationEnds: true });
const note = (durationMs: number): unknown => ({ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs });
const ramp = (rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.9, rampDurationMs });
const sweep = (durationMs: number): unknown =>
  ({ type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs, halfCycles: 2 });
const mod = (rampDurationMs: number): unknown => ({ type: 'midi', action: 'mod_wheel', value: 90, rampDurationMs });
const pedal = (down: boolean): unknown => ({ type: 'midi', action: 'sustain_pedal', down });
const loadPreset: unknown = { type: 'load_preset', presetId: 'preset.bass.round' };
const program: unknown = { type: 'midi', action: 'program_change', program: 3 };
const phrase = (onMs: number, offMs: number): unknown => ({ type: 'midi', action: 'play_events', events: [
  { timeMs: onMs, type: 'noteOn', channel: 0, note: 64, velocity: 100 }, { timeMs: offMs, type: 'noteOff', channel: 0, note: 64 },
] });

const reportOf = (doc: unknown): ValidationReport => validateDemo(demoBytes(doc), exampleContext()).report;
const only = (report: ValidationReport, rule: RuleId): readonly Finding[] => report.findings.filter((f) => f.ruleId === rule);

const RELEASE = LIMITS.releaseAllowanceMs;
const SETTLE = LIMITS.settleMs;

describe('not quiet (SC-010)', () => {
  const found = (actions: readonly unknown[]): readonly Finding[] =>
    only(reportOf(oneSegmentFile(actions)), 'narration_wait_not_quiet');

  // What runs, the actions before the wait, how long they run on after the wait's start, and the path of what runs.
  it.each([
    ['a note and its release', [note(500)], 500 + RELEASE, 0],
    ['a note that a pedal holds', [pedal(true), note(500), wait(3000), pedal(false)], RELEASE, 1],
    ['a ramp', [ramp(1000)], 1000, 0],
    ['a sweep', [sweep(1000)], 1000, 0],
    ['a moving controller', [mod(1000)], 1000, 0],
    ['a must-complete action that settles', [loadPreset], SETTLE, 0],
    ['a program_change that settles', [program], SETTLE, 0],
  ] as const)('%s', (_what, before, runsForMs, running) => {
    const at = (waitMs: number): readonly Finding[] => found([...before, narrationWait(waitMs), wait(5000)]);
    const over = at(runsForMs - 1);
    expect(over.map((f) => `${f.severity} ${f.path}`)).toEqual([`error /segments/0/actions/${String(before.length)}`]);
    expect(over[0]?.message).toMatch(new RegExp(`/segments/0/actions/${String(running)}(?![0-9/])`));
    expect(over[0]?.value).toEqual(narrationWait(runsForMs - 1));

    expect(at(runsForMs), 'it ends exactly at the end of the wait').toEqual([]);
  });

  it('a note of a play_events is named by its event', () => {
    const [f, ...more] = found([phrase(100, 600), narrationWait(2000), wait(3000)]);
    expect(more).toEqual([]);
    expect(f?.message).toContain('/segments/0/actions/0/events/0');
  });

  it('the first in file order is named when several still run', () => {
    const message = (actions: readonly unknown[]): string | undefined => found(actions)[0]?.message;
    const both = [narrationWait(1000), wait(3000)];
    expect(message([ramp(2000), note(500), ...both])).toContain('/segments/0/actions/0');
    expect(message([note(500), ramp(2000), ...both])).toContain('/segments/0/actions/0');
    // By number, not as text: action 9 stands before action 10.
    const sets = Array.from({ length: 9 }, () => ({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.5 }));
    expect(message([...sets, mod(2000), note(500), ...both])).toContain('/segments/0/actions/9');
  });

  it('what starts at the end of the wait does not count', () => {
    expect(found([narrationWait(1000), note(500), ramp(500), wait(3000)])).toEqual([]);
  });

  it('a second narration wait is judged too (R5)', () => {
    const paths = found([narrationWait(1000), note(500), narrationWait(1000), wait(3000)]).map((f) => f.path);
    expect(paths).toEqual(['/segments/0/actions/2']);
    expect(found([note(500), narrationWait(1000), narrationWait(1000), wait(3000)]).map((f) => f.path))
      .toEqual(['/segments/0/actions/1', '/segments/0/actions/2']);
  });

  it('the path holds the segment, and a wait without the flag has no finding', () => {
    const base = typeDemo(undefined, 130_000, 'none');
    const withWait = (first: unknown): unknown => ({
      ...base, segments: base.segments.map((s, i) => (i === 1 ? { ...s, actions: [note(500), first, wait(64_000)] } : s)),
    });
    expect(only(reportOf(withWait(narrationWait(1000))), 'narration_wait_not_quiet').map((f) => f.path))
      .toEqual(['/segments/1/actions/1']);
    expect(only(reportOf(withWait(wait(1000))), 'narration_wait_not_quiet')).toEqual([]);
  });
});

describe('too short (SC-010)', () => {
  const found = (actions: readonly unknown[], estimatedDurationMs: number): readonly Finding[] =>
    only(reportOf(oneSegmentFile(actions, { narration: { estimatedDurationMs } })), 'narration_wait_too_short');

  it('an estimate at the end of the wait is fine, 1 ms more is not', () => {
    const actions = [wait(1000), narrationWait(3000), note(500), wait(3000)];
    expect(found(actions, 4000)).toEqual([]);
    const over = found(actions, 4001);
    expect(over.map((f) => `${f.severity} ${f.path}`)).toEqual(['warning /narration/0/estimatedDurationMs']);
    expect(over[0]?.value).toBe(4001);
    expect(over[0]?.message).toContain('4000 ms');
    expect(over[0]?.message).toContain('/segments/0/actions/1');
    expect(reportOf(oneSegmentFile(actions, { narration: { estimatedDurationMs: 4001 } })).valid).toBe(true);
  });

  it('a second, later narration wait changes nothing', () => {
    const actions = [narrationWait(3000), note(500), wait(2500), narrationWait(2000), wait(1000)];
    expect(found(actions, 3000)).toEqual([]);
    expect(found(actions, 3001)).toHaveLength(1);
  });

  it('a segment without the flag has no finding', () => {
    expect(found([wait(3000), note(500), wait(3000)], 5000)).toEqual([]);
  });
});

describe('missing in an in-depth file (SC-033)', () => {
  const WAITS: readonly NarrationWaits[] = ['none', 'unused', 'used'];
  const missing = (doc: unknown): readonly Finding[] => only(reportOf(doc), 'narration_wait_missing');

  it.each([...DEMO_TYPES, undefined].flatMap((type) => WAITS.map((waits) => [type, waits] as const)))('%s, %s', (type, waits) => {
    const doc = typeDemo(type, 130_000, waits); // two segments
    const report = reportOf(doc);
    expect(report.valid).toBe(true);
    const warns = type !== undefined && IN_DEPTH_TYPES.has(type) && waits !== 'used';
    const found = only(report, 'narration_wait_missing');
    expect(found.map((f) => `${f.severity} ${f.path}`)).toEqual(warns ? ['warning /demoType'] : []);
    if (warns) expect(found[0]?.value).toBe(type);
  });

  it('one segment with a used narration wait is enough', () => {
    const none = typeDemo('feature_deep_dive', 130_000, 'none');
    const used = typeDemo('feature_deep_dive', 130_000, 'used');
    expect(missing({ ...none, segments: [none.segments[0], used.segments[1]] })).toEqual([]);
  });

  it('is not judged when a segment did not resolve', () => {
    const doc = typeDemo('feature_deep_dive', 130_000, 'none');
    const broken = { ...doc, segments: doc.segments.map((s, i) => (i === 1 ? { ...s, title: 5 } : s)) };
    const report = reportOf(broken);
    expect(report.outline).toHaveLength(1);
    expect(only(report, 'narration_wait_missing')).toEqual([]);
  });
});

describe('narrationWaitOf and hasUsedNarrationWait', () => {
  const catalog = indexCatalog(exampleSnapshot());
  const resolve = (actions: readonly unknown[]): ResolvedSegment => {
    const source = (oneSegmentFile(actions) as unknown as DemoFile).segments[0];
    if (source === undefined) throw new Error('oneSegmentFile gave no segment');
    return resolveSegment(source, 0, catalog, releaseModel(DEFAULT_RUN_CONFIGURATION, undefined));
  };

  it('the first narration wait and its planned end', () => {
    expect(narrationWaitOf(resolve([wait(500), narrationWait(1000), note(500), narrationWait(2500)])))
      .toEqual({ actionIndex: 1, endMs: 1500 });
    expect(narrationWaitOf(resolve([wait(500), narrationWait(1000)]))).toEqual({ actionIndex: 1, endMs: 1500 });
    expect(narrationWaitOf(resolve([wait(500)]))).toBeUndefined();
  });

  it('a note of a later action uses any narration wait of the segment', () => {
    expect(hasUsedNarrationWait(resolve([narrationWait(1000), wait(500), note(500), wait(2500)]))).toBe(true);
    expect(hasUsedNarrationWait(resolve([narrationWait(1000), phrase(0, 500), wait(2500)]))).toBe(true);
    expect(hasUsedNarrationWait(resolve([note(500), wait(2500), narrationWait(1000), wait(500)]))).toBe(false);
    expect(hasUsedNarrationWait(resolve([wait(1000), note(500), wait(2500)]))).toBe(false);
  });

  it('only a wait with the flag has the member', () => {
    const { actions } = resolve([wait(500), narrationWait(1000)]);
    expect(actions.map((a) => Object.hasOwn(a, 'untilNarrationEnds'))).toEqual([false, true]);
  });
});
