// The quality warnings through the full validator (specs/krate-demo-phase7/tasks.md T058 and correction 7; plan section
// 7.2 row `validator-rules.test.ts` `SC-025 simultaneous changes`; spec FR-031, FR-032, FR-033, SC-025). The rule
// fixtures of the four quality rules are checked by `validator-rules.test.ts` (SC-001); this file holds SC-025.

import { describe, expect, it } from 'vitest';

import { isIssued, validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import { ruleOf } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';

const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
/** A note sounding from 0 to 3000 ms; with the 2000 ms release allowance it ends by 5000 ms (no segment_not_ended). */
const NOTE = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 3000 };

/** Five continuous or on-step changes of distinct automatable parameters (osc.wave 1 is its Square step). */
const FIVE = [
  set('filter.cutoff', 0.7), set('filter.resonance', 0.4), set('amp.level', 0.6), set('env.attack', 0.3), set('osc.wave', 1),
];

function validate(actions: readonly unknown[]): ValidationResult {
  return validateDemo(demoBytes(oneSegmentFile(actions)), exampleContext());
}

const simultaneous = (result: ValidationResult): string[] =>
  result.report.findings.filter((f) => f.ruleId === 'too_many_simultaneous_changes').map((f) => `${f.severity} ${f.path}`);

describe('too_many_simultaneous_changes through the gate (FR-031, FR-033)', () => {
  it('SC-025 simultaneous changes', () => {
    // Five distinct parameters at one cursor, under a sounding note: one warning at the fifth, the file still valid.
    const five = validate([NOTE, ...FIVE, wait(5000)]);
    expect(simultaneous(five)).toEqual(['warning /segments/0/actions/5']);
    expect(five.report.findings.map((f) => f.ruleId)).toEqual(['too_many_simultaneous_changes']);
    expect(five.report.valid).toBe(true);
    expect(five.validated).toBeDefined();
    expect(isIssued(five.validated)).toBe(true);

    // Four: no finding at all.
    const four = validate([NOTE, ...FIVE.slice(0, 4), wait(5000)]);
    expect(four.report.findings).toEqual([]);
    expect(isIssued(four.validated)).toBe(true);

    // One parameter changed five times at one cursor: one distinct parameter, no finding.
    const same = validate([
      NOTE, set('filter.cutoff', 0.1), set('filter.cutoff', 0.2), set('filter.cutoff', 0.3), set('filter.cutoff', 0.4),
      set('filter.cutoff', 0.5), wait(5000),
    ]);
    expect(same.report.findings).toEqual([]);
    expect(isIssued(same.validated)).toBe(true);

    expect(ruleOf('too_many_simultaneous_changes').severity).toBe('warning');
  });
});
