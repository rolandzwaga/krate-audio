// The segments and durations family (specs/krate-demo-phase7/tasks.md T055; spec FR-026 cross-segment rules, FR-027,
// DS11, DS15; plan section 3.10 "Durations" and "Timeline", PD8; tasks.md correction 13 for the paths). Every DS15
// duration at its minimum, one below, its maximum and one above, through the whole validator.

import { describe, expect, it } from 'vitest';

import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationReport } from '../../src/validator/index.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { resolvePointer } from '../../src/validator/pointer.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const ramp = (rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.5, rampDurationMs });
const sweep = (durationMs: number): unknown =>
  ({ type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs, halfCycles: 1 });
const note = (durationMs: number): unknown => ({ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs });
const chord = (durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_chord', notes: [60, 64, 67], velocity: 100, durationMs });

/** specs/krate-demo-phase25/spec.md FR-030: a controller's ramp has the limits of a parameter's. */
const controllerRamp = (action: string, members: Record<string, unknown>) => (rampDurationMs: number): readonly unknown[] =>
  [{ type: 'midi', action, ...members, rampDurationMs }, wait(60_000)];

function reportOf(doc: unknown): ValidationReport {
  const report = validateDemo(demoBytes(doc), exampleContext()).report;
  // FR-042 / SC-006: every finding of this family carries the member at its path as `value`.
  for (const f of report.findings) {
    if (!FAMILY.has(f.ruleId)) continue;
    const at = resolvePointer(doc, f.path);
    expect(at.found, `${f.ruleId} ${f.path}`).toBe(true);
    expect(f.value, `${f.ruleId} ${f.path}`).toEqual(at.value);
  }
  return report;
}

const FAMILY: ReadonlySet<string> = new Set(['segments_out_of_order', 'segments_overlap', 'duration_out_of_limits', 'run_differs_from_target']);

const of = (report: ValidationReport, ruleId: string): readonly Finding[] => report.findings.filter((f) => f.ruleId === ruleId);
const pathsOf = (report: ValidationReport, ruleId: string): string[] => of(report, ruleId).map((f) => f.path);

/** Two segments, each holding one wait, linked to their own narration entries. */
function twoSegments(
  first: { startTimeMs: number; waitMs: number }, second: { startTimeMs: number; waitMs: number }, targetDurationMs?: number,
): unknown {
  const doc = oneSegmentFile([wait(first.waitMs)], { segment: { startTimeMs: first.startTimeMs } });
  const segments = doc.segments as Record<string, unknown>[];
  const narration = doc.narration as Record<string, unknown>[];
  const [segment] = segments;
  const [entry] = narration;
  if (segment === undefined || entry === undefined) throw new Error('oneSegmentFile gave no segment');
  segments.push({ ...segment, id: 'outro', title: 'Outro', startTimeMs: second.startTimeMs, actions: [wait(second.waitMs)], narrationSegmentId: 'outro_voice' });
  narration.push({ ...entry, id: 'outro_voice', demoSegmentId: 'outro' });
  doc.targetDurationMs = targetDurationMs ?? Math.max(first.startTimeMs + first.waitMs, second.startTimeMs + second.waitMs);
  return doc;
}

describe('DS15 action durations (FR-027): min accepted, min - 1 refused, max accepted, max + 1 refused', () => {
  const cases: readonly {
    readonly name: string; readonly min: number; readonly max: number; readonly member: string;
    readonly build: (ms: number) => readonly unknown[];
  }[] = [
    { name: 'wait', min: LIMITS.waitMsMin, max: LIMITS.waitMsMax, member: 'durationMs', build: (ms) => [wait(ms), wait(1000)] },
    { name: 'rampDurationMs', min: LIMITS.rampDurationMsMin, max: LIMITS.rampDurationMsMax, member: 'rampDurationMs', build: (ms) => [ramp(ms), wait(60_000)] },
    { name: 'sweep durationMs', min: LIMITS.sweepDurationMsMin, max: LIMITS.sweepDurationMsMax, member: 'durationMs', build: (ms) => [sweep(ms), wait(60_000)] },
    { name: 'note durationMs', min: LIMITS.noteDurationMsMin, max: LIMITS.noteDurationMsMax, member: 'durationMs', build: (ms) => [note(ms), wait(60_000), wait(2001)] },
    { name: 'chord durationMs', min: LIMITS.noteDurationMsMin, max: LIMITS.noteDurationMsMax, member: 'durationMs', build: (ms) => [chord(ms), wait(60_000), wait(2001)] },
    ...([['pitch_bend', { value: 0 }], ['mod_wheel', { value: 127 }], ['aftertouch', { value: 127 }],
      ['control_change', { controller: 1, value: 127 }]] as const).map(([action, members]) => ({
      name: `${action} rampDurationMs`, min: LIMITS.rampDurationMsMin, max: LIMITS.rampDurationMsMax, member: 'rampDurationMs',
      build: controllerRamp(action, members) })),
  ];

  it('the limits are DS15\'s', () => {
    expect(cases.map((c) => [c.name, c.min, c.max])).toEqual([
      ['wait', 1, 60_000], ['rampDurationMs', 10, 60_000], ['sweep durationMs', 100, 60_000],
      ['note durationMs', 10, 60_000], ['chord durationMs', 10, 60_000],
      ['pitch_bend rampDurationMs', 10, 60_000], ['mod_wheel rampDurationMs', 10, 60_000],
      ['aftertouch rampDurationMs', 10, 60_000], ['control_change rampDurationMs', 10, 60_000],
    ]);
  });

  for (const c of cases) {
    const path = `/segments/0/actions/0/${c.member}`;
    it(`${c.name}: ${String(c.min)} and ${String(c.max)} accepted`, () => {
      expect(pathsOf(reportOf(oneSegmentFile(c.build(c.min))), 'duration_out_of_limits')).toEqual([]);
      expect(pathsOf(reportOf(oneSegmentFile(c.build(c.max))), 'duration_out_of_limits')).toEqual([]);
    });
    it(`${c.name}: ${String(c.min - 1)} and ${String(c.max + 1)} refused at ${path}`, () => {
      for (const ms of [c.min - 1, c.max + 1]) {
        const report = reportOf(oneSegmentFile(c.build(ms)));
        expect(report.valid).toBe(false);
        const found = of(report, 'duration_out_of_limits');
        expect(found.map((f) => f.path)).toEqual([path]);
        expect(found[0]?.value).toBe(ms);
        expect(found[0]?.allowed).toEqual({ min: c.min, max: c.max });
        expect(found[0]?.severity).toBe('error');
        expect(found[0]?.message).toContain(String(ms));
      }
    });
  }

  it('a controller action without a ramp, a pedal and a program change give no duration finding', () => {
    for (const action of [{ action: 'mod_wheel', value: 0 }, { action: 'sustain_pedal', down: false }, { action: 'program_change', program: 0 }]) {
      expect(pathsOf(reportOf(oneSegmentFile([{ type: 'midi', ...action }, wait(3000)])), 'duration_out_of_limits')).toEqual([]);
    }
  });

  it('a play_events action has no durationMs and gives no duration finding', () => {
    const events = { type: 'midi', action: 'play_events', events: [
      { timeMs: 0, type: 'noteOn', note: 60, velocity: 100 }, { timeMs: 5, type: 'noteOff', note: 60, velocity: 0 },
    ] };
    expect(pathsOf(reportOf(oneSegmentFile([events, wait(3000)])), 'duration_out_of_limits')).toEqual([]);
  });
});

describe('DS15 segment duration (FR-027): the cursor\'s final value, at /segments/<i>/id', () => {
  it('1000 and 120000 accepted', () => {
    expect(pathsOf(reportOf(oneSegmentFile([wait(1000)])), 'duration_out_of_limits')).toEqual([]);
    expect(pathsOf(reportOf(oneSegmentFile([wait(60_000), wait(60_000)])), 'duration_out_of_limits')).toEqual([]);
  });
  it('999 refused: the message names the duration and the limit', () => {
    const found = of(reportOf(oneSegmentFile([wait(999)], { targetDurationMs: 1000 })), 'duration_out_of_limits');
    expect(found.map((f) => f.path)).toEqual(['/segments/0/id']);
    expect(found[0]?.value).toBe('intro');
    expect(found[0]?.allowed).toEqual({ min: 1000, max: 120_000 });
    expect(found[0]?.message).toContain('999');
    expect(found[0]?.message).toContain('1000');
  });
  it('120001 refused', () => {
    const found = of(reportOf(oneSegmentFile([wait(60_000), wait(60_000), wait(1)])), 'duration_out_of_limits');
    expect(found.map((f) => f.path)).toEqual(['/segments/0/id']);
    expect(found[0]?.message).toContain('120001');
  });
});

describe('DS15 targetDurationMs and run duration (FR-027)', () => {
  it('targetDurationMs 1000 and 7680000 accepted, 999 and 7680001 refused at /targetDurationMs', () => {
    for (const target of [1000, 7_680_000]) {
      expect(pathsOf(reportOf(oneSegmentFile([wait(1000)], { targetDurationMs: target })), 'duration_out_of_limits')).toEqual([]);
    }
    for (const target of [999, 7_680_001]) {
      const found = of(reportOf(oneSegmentFile([wait(1000)], { targetDurationMs: target })), 'duration_out_of_limits');
      expect(found.map((f) => f.path)).toEqual(['/targetDurationMs']);
      expect(found[0]?.value).toBe(target);
      expect(found[0]?.allowed).toEqual({ min: 1000, max: 7_680_000 });
    }
  });
  it('a run of 7680000 ms accepted; 7680001 refused at the last segment\'s /startTimeMs', () => {
    const accepted = oneSegmentFile([wait(60_000), wait(60_000)], { segment: { startTimeMs: 7_560_000 }, targetDurationMs: 7_680_000 });
    expect(pathsOf(reportOf(accepted), 'duration_out_of_limits')).toEqual([]);

    const refused = reportOf(oneSegmentFile([wait(60_000), wait(60_000)], { segment: { startTimeMs: 7_560_001 }, targetDurationMs: 7_680_000 }));
    const found = of(refused, 'duration_out_of_limits');
    expect(found.map((f) => f.path)).toEqual(['/segments/0/startTimeMs']);
    expect(found[0]?.value).toBe(7_560_001);
    expect(found[0]?.allowed).toEqual({ min: 0, max: 7_680_000 });
    expect(found[0]?.message).toContain('7680001');
  });
  it('the run is the last segment\'s start plus its duration (DS11)', () => {
    const doc = twoSegments({ startTimeMs: 0, waitMs: 60_000 }, { startTimeMs: 7_620_001, waitMs: 60_000 }, 7_680_000);
    expect(pathsOf(reportOf(doc), 'duration_out_of_limits')).toEqual(['/segments/1/startTimeMs']);
  });
});

describe('run_differs_from_target (FR-027, DS11): more than 25 %', () => {
  it('exactly 25 % above or below gives none', () => {
    for (const run of [3000, 5000]) {
      const report = reportOf(oneSegmentFile([wait(run)], { targetDurationMs: 4000 }));
      expect(pathsOf(report, 'run_differs_from_target'), String(run)).toEqual([]);
      expect(report.valid).toBe(true);
    }
  });
  it('above 25 % is a warning at /targetDurationMs and the file stays valid', () => {
    for (const run of [2999, 5001]) {
      const report = reportOf(oneSegmentFile([wait(run)], { targetDurationMs: 4000 }));
      const found = of(report, 'run_differs_from_target');
      expect(found.map((f) => f.path), String(run)).toEqual(['/targetDurationMs']);
      expect(found[0]?.severity).toBe('warning');
      expect(found[0]?.value).toBe(4000);
      expect(found[0]?.message).toContain(String(run));
      expect(found[0]?.message).toContain('4000');
      expect(report.valid).toBe(true);
    }
  });
});

describe('segment order and overlap (FR-026, DS11)', () => {
  it('a gap between segments is accepted', () => {
    const report = reportOf(twoSegments({ startTimeMs: 0, waitMs: 1000 }, { startTimeMs: 5000, waitMs: 1000 }));
    expect(report.findings.filter((f) => FAMILY.has(f.ruleId))).toEqual([]);
    expect(report.valid).toBe(true);
  });
  it('a segment starting exactly at the previous one\'s end is accepted', () => {
    const report = reportOf(twoSegments({ startTimeMs: 0, waitMs: 1000 }, { startTimeMs: 1000, waitMs: 1000 }));
    expect(pathsOf(report, 'segments_overlap')).toEqual([]);
    expect(report.valid).toBe(true);
  });
  it('a segment starting before the previous one ends: segments_overlap at its /startTimeMs', () => {
    const report = reportOf(twoSegments({ startTimeMs: 0, waitMs: 1000 }, { startTimeMs: 999, waitMs: 1000 }));
    expect(pathsOf(report, 'segments_overlap')).toEqual(['/segments/1/startTimeMs']);
    expect(pathsOf(report, 'segments_out_of_order')).toEqual([]);
    expect(of(report, 'segments_overlap')[0]?.message).toContain('1000');
  });
  it('a segment listed after a later-starting one: segments_out_of_order at its /startTimeMs, no overlap', () => {
    const report = reportOf(twoSegments({ startTimeMs: 5000, waitMs: 1000 }, { startTimeMs: 0, waitMs: 1000 }));
    expect(pathsOf(report, 'segments_out_of_order')).toEqual(['/segments/1/startTimeMs']);
    expect(pathsOf(report, 'segments_overlap')).toEqual([]);
  });
});
