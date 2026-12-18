// The parameter family (specs/krate-demo-phase7/tasks.md T051; spec FR-023, DS7, SC-028; plan section 3.10, PD9 and
// section 13 decision 3) through the whole validator: unknown, read-only, ramp and sweep, range and step rules on
// `set_parameter`, `sweep_parameter` and a segment's entry parameters, against the example snapshot.

import { describe, expect, it } from 'vitest';

import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';

const PARAMETER_RULES: ReadonlySet<RuleId> = new Set<RuleId>([
  'unknown_parameter', 'parameter_read_only', 'ramp_not_automatable', 'value_out_of_range', 'not_a_step_value',
  'ramp_on_stepped_parameter',
]);

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const set = (parameterId: string, value: unknown, rampDurationMs?: number): unknown => ({
  type: 'set_parameter', parameterId, value, ...(rampDurationMs === undefined ? {} : { rampDurationMs }),
});
const sweep = (parameterId: string, from: number, to: number): unknown => ({
  type: 'sweep_parameter', parameterId, from, to, durationMs: 1000, halfCycles: 2,
});

/** One segment: `actions`, then a 2000 ms wait so every ramp or sweep ends inside it. */
function validate(actions: readonly unknown[], segment?: Record<string, unknown>): ValidationReport {
  const doc = oneSegmentFile([...actions, wait(2000)], segment === undefined ? undefined : { segment });
  return validateDemo(demoBytes(doc), exampleContext()).report;
}

function parameterFindingsOf(report: ValidationReport): readonly Finding[] {
  return report.findings.filter((f) => PARAMETER_RULES.has(f.ruleId));
}

function placesOf(report: ValidationReport): string[] {
  return parameterFindingsOf(report).map((f) => `${f.ruleId} ${f.path}`);
}

function only(report: ValidationReport, rule: RuleId): Finding {
  const found = report.findings.filter((f) => f.ruleId === rule);
  expect(found, rule).toHaveLength(1);
  const [f] = found;
  if (f === undefined) throw new Error(`no ${rule}`);
  return f;
}

function expectAccepted(report: ValidationReport): void {
  expect(parameterFindingsOf(report)).toEqual([]);
  expect(report.valid).toBe(true);
}

describe('SC-028 stepped values', () => {
  it('a number within 1e-6 of an osc.wave step is accepted', () => {
    expectAccepted(validate([set('osc.wave', 1 / 3 + 9e-7)]));
    expectAccepted(validate([set('osc.wave', 0.6666667)]));
  });

  it('a number 1e-3 off every step lists every step by name and value, no more', () => {
    const f = only(validate([set('osc.wave', 0.001)]), 'not_a_step_value');
    expect(f.path).toBe('/segments/0/actions/0/value');
    expect(f.value).toBe(0.001);
    expect(f.allowed).toStrictEqual({
      steps: [
        { name: 'Sine', value: 0 },
        { name: 'Triangle', value: 0.3333333333333333 },
        { name: 'Saw', value: 0.6666666666666666 },
        { name: 'Square', value: 1 },
      ],
    });
  });

  it("the step's name as a string value is schema_violation", () => {
    const report = validate([set('osc.wave', 'Saw')]);
    expect(report.findings.map((f) => `${f.ruleId} ${f.path}`)).toContain('schema_violation /segments/0/actions/0/value');
    expect(parameterFindingsOf(report)).toEqual([]);
  });
});

describe('PD9 osc.octave steps are cut', () => {
  it('1e-3 off a step lists the 8 nearest unnamed steps, nearest first, and more 293', () => {
    const f = only(validate([set('osc.octave', 0.501)]), 'not_a_step_value');
    expect(f.path).toBe('/segments/0/actions/0/value');
    // Distances from 0.501: 150/300 0.001, 151 0.00233, 149 0.00433, 152 0.00567, 148 0.00767, 153 0.009,
    // 147 0.011, 154 0.01233; no tie.
    expect(f.allowed).toStrictEqual({
      steps: [
        { value: 150 / 300 }, { value: 151 / 300 }, { value: 149 / 300 }, { value: 152 / 300 },
        { value: 148 / 300 }, { value: 153 / 300 }, { value: 147 / 300 }, { value: 154 / 300 },
      ],
      more: 293,
    });
  });

  it('a step of osc.octave is accepted', () => {
    expectAccepted(validate([set('osc.octave', 180 / 300)]));
  });
});

describe('FR-023 parameter rules', () => {
  it('unknown_parameter lists every example parameter ID by edit distance', () => {
    const f = only(validate([set('filter.cutof', 0.5)]), 'unknown_parameter');
    expect(f.path).toBe('/segments/0/actions/0/parameterId');
    expect(f.value).toBe('filter.cutof');
    expect(f.allowed).toStrictEqual({
      values: [
        'filter.cutoff', 'filter.resonance', 'meter.level', 'voice.mode', 'amp.level', 'env.attack', 'osc.octave',
        'osc.wave',
      ],
    });
  });

  it('values 0 and 1 are accepted on a continuous parameter; -0.001 and 1.001 are refused', () => {
    expectAccepted(validate([set('filter.cutoff', 0)]));
    expectAccepted(validate([set('filter.cutoff', 1)]));
    for (const value of [-0.001, 1.001]) {
      const f = only(validate([set('filter.cutoff', value)]), 'value_out_of_range');
      expect(f.path).toBe('/segments/0/actions/0/value');
      expect(f.value).toBe(value);
      expect(f.allowed).toStrictEqual({ min: 0, max: 1 });
    }
  });

  it('a sweep checks from and to', () => {
    expect(placesOf(validate([sweep('filter.cutoff', -0.1, 1.2)]))).toEqual([
      'value_out_of_range /segments/0/actions/0/from',
      'value_out_of_range /segments/0/actions/0/to',
    ]);
    expectAccepted(validate([sweep('filter.cutoff', 0.1, 0.9)]));
  });

  it('a set of a read-only parameter is refused at its parameterId', () => {
    expect(placesOf(validate([set('meter.level', 0.5)]))).toEqual(['parameter_read_only /segments/0/actions/0/parameterId']);
  });

  it('Q15: an instant set of voice.mode is accepted', () => {
    expectAccepted(validate([set('voice.mode', 1)]));
  });

  it('Q15: a ramp and a sweep of voice.mode are ramp_not_automatable', () => {
    expect(placesOf(validate([set('voice.mode', 1, 500)]))).toContain(
      'ramp_not_automatable /segments/0/actions/0/rampDurationMs',
    );
    expect(placesOf(validate([sweep('voice.mode', 0, 1)]))).toContain(
      'ramp_not_automatable /segments/0/actions/0/parameterId',
    );
  });

  it('a ramp and a sweep of a stepped parameter are ramp_on_stepped_parameter', () => {
    expect(placesOf(validate([set('osc.octave', 0.6, 500)]))).toEqual([
      'ramp_on_stepped_parameter /segments/0/actions/0/rampDurationMs',
    ]);
    expect(placesOf(validate([sweep('osc.wave', 0, 1)]))).toEqual([
      'ramp_on_stepped_parameter /segments/0/actions/0/parameterId',
    ]);
    expectAccepted(validate([set('filter.cutoff', 0.8, 500)]));
  });

  it("a segment's entry parameters are checked", () => {
    const entry = {
      parameters: [
        { parameterId: 'filter.cutof', value: 0.5 },
        { parameterId: 'meter.level', value: 0 },
        { parameterId: 'filter.cutoff', value: 2 },
        { parameterId: 'osc.wave', value: 0.5 },
        { parameterId: 'osc.wave', value: 1 },
        { parameterId: 'voice.mode', value: 1 },
      ],
    };
    expect(placesOf(validate([], { entry }))).toEqual([
      'unknown_parameter /segments/0/entry/parameters/0/parameterId',
      'parameter_read_only /segments/0/entry/parameters/1/parameterId',
      'value_out_of_range /segments/0/entry/parameters/2/value',
      'not_a_step_value /segments/0/entry/parameters/3/value',
    ]);
  });
});
