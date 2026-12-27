// The quality warnings through the full validator (specs/krate-demo-phase7/tasks.md T058 and correction 7; plan section
// 7.2 row `validator-rules.test.ts` `SC-025 simultaneous changes`; spec FR-031, FR-032, FR-033, SC-025). The rule
// fixtures of the four quality rules are checked by `validator-rules.test.ts` (SC-001); this file holds SC-025, and the
// controller cases of specs/krate-demo-phase25 (plan section 3.12; spec FR-036, SC-009).

import { describe, expect, it } from 'vitest';

import { isIssued, validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import { ruleOf } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
/** A note sounding from 0 to 3000 ms; with the 2000 ms release allowance it ends by 5000 ms (no segment_not_ended). */
const NOTE = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 3000 };

/** Five continuous or on-step changes of distinct automatable parameters (osc.wave 1 is its Square step). */
const FIVE = [
  set('filter.cutoff', 0.7), set('filter.resonance', 0.4), set('amp.level', 0.6), set('env.attack', 0.3), set('osc.wave', 1),
];

function validate(
  actions: readonly unknown[], segment: Record<string, unknown> = {}, context: ValidationContext = exampleContext(),
): ValidationResult {
  return validateDemo(demoBytes(oneSegmentFile(actions, { segment })), context);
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

const midi = (action: string, members: Record<string, unknown>): unknown => ({ type: 'midi', action, ...members });
const bend = (value: number, channel = 0): unknown => midi('pitch_bend', { value, channel });
const wheel = (value: number, rampDurationMs?: number): unknown =>
  midi('mod_wheel', { value, ...(rampDurationMs === undefined ? {} : { rampDurationMs }) });
const FOUR = FIVE.slice(0, 4);
const THREE = FIVE.slice(0, 3);
/** The example snapshot's targets: the bend is 1, the modulation wheel 2. */
const BEND_KEY = 'controller target 1';
const WHEEL_KEY = 'controller target 2';

const findingsOf = (result: ValidationResult): string[] => result.report.findings.map((f) => `${f.ruleId} ${f.path}`);
const tooManyAt = (path: string): string[] => [`too_many_simultaneous_changes ${path}`];

describe('too_many_simultaneous_changes counts controllers (krate-demo-phase25 FR-036, SC-009)', () => {
  it('four parameters and one bend warn, three and one do not', () => {
    const over = validate([NOTE, ...FOUR, bend(12000), wait(1000), bend(8192), wait(4000)]);
    expect(findingsOf(over)).toEqual(tooManyAt('/segments/0/actions/5'));
    expect(over.report.valid).toBe(true);
    const found = over.report.findings[0];
    expect(found?.message).toBe(
      `filter.cutoff, filter.resonance, amp.level, env.attack, ${BEND_KEY} all change within 500 ms from 0 ms`);
    expect(found?.allowed).toEqual({
      description: 'at most 4 distinct parameters and controllers changing within any 500 ms window',
    });
    expect(found?.fixHint).toContain('`timeMs`');

    const atLimit = validate([NOTE, ...THREE, bend(12000), wait(1000), bend(8192), wait(4000)]);
    expect(findingsOf(atLimit)).toEqual([]);
  });

  it('counts in file order: after a bend the fourth parameter is the finding', () => {
    const result = validate([NOTE, bend(12000), ...FOUR, wait(1000), bend(8192), wait(4000)]);
    expect(findingsOf(result)).toEqual(tooManyAt('/segments/0/actions/5'));
    expect(result.report.findings[0]?.message).toBe(
      `${BEND_KEY}, filter.cutoff, filter.resonance, amp.level, env.attack all change within 500 ms from 0 ms`);
  });

  it('two controllers with two targets count as two', () => {
    const result = validate([NOTE, ...THREE, bend(12000), wheel(100), wait(1000), bend(8192), wheel(0), wait(4000)]);
    expect(findingsOf(result)).toEqual(tooManyAt('/segments/0/actions/5'));
    expect(result.report.findings[0]?.message).toContain(`${BEND_KEY}, ${WHEEL_KEY} all change`);
  });

  it('one target counts once: on two channels, and through two controllers', () => {
    const channels = validate([NOTE, ...THREE, bend(12000, 0), bend(10000, 1), wait(1000), bend(8192), wait(4000)]);
    expect(findingsOf(channels)).toEqual([]);

    const snapshot = exampleSnapshot();
    if (snapshot.midi === undefined) throw new Error('the example snapshot has no midi member');
    const controllers = snapshot.midi.controllers.map((c) => (c.controller === 1 ? { ...c, target: 1, default: 64 } : c));
    const shared = exampleContext({ snapshot: { ...snapshot, midi: { ...snapshot.midi, controllers } } });
    const actions = [NOTE, ...THREE, bend(12000), wheel(100), wait(1000), bend(8192), wait(4000)];
    expect(findingsOf(validate(actions, {}, shared))).toEqual([]);
  });

  it('an event of play_events counts at its own time and is the path', () => {
    const bendAt = (timeMs: number): unknown => midi('play_events', {
      events: [
        { timeMs: 0, type: 'noteOn', note: 60, velocity: 100 },
        { timeMs, type: 'pitchBend', value: 12000 },
        { timeMs: 2000, type: 'pitchBend', value: 8192 },
        { timeMs: 3000, type: 'noteOff', note: 60, velocity: 0 },
      ],
    });
    expect(findingsOf(validate([...FOUR, bendAt(499), wait(5000)]))).toEqual(tooManyAt('/segments/0/actions/4/events/1'));
    expect(findingsOf(validate([...FOUR, bendAt(500), wait(5000)]))).toEqual([]);
  });

  it('a controller ramp counts until its end', () => {
    // The parameters change at 1000 ms: a ramp that ends at 501 ms shares a window with them, one that ends at 500 does not.
    const ramped = (rampDurationMs: number): unknown[] =>
      [NOTE, wheel(100, rampDurationMs), wait(1000), ...FOUR, wait(1000), wheel(0), wait(3000)];
    expect(findingsOf(validate(ramped(501)))).toEqual(tooManyAt('/segments/0/actions/6'));
    expect(findingsOf(validate(ramped(500)))).toEqual([]);
  });

  it('without a movement in the window the texts are those of a file without controllers', () => {
    const result = validate([NOTE, ...FIVE, wait(1000), wheel(100), wait(1000), wheel(0), wait(3000)]);
    expect(findingsOf(result)).toEqual(tooManyAt('/segments/0/actions/5'));
    const found = result.report.findings[0];
    expect(found?.message).toBe(
      'filter.cutoff, filter.resonance, amp.level, env.attack, osc.wave all change within 500 ms from 0 ms');
    expect(found?.allowed).toEqual({ description: 'at most 4 distinct parameters changing within any 500 ms window' });
    expect(found?.fixHint).toBe(ruleOf('too_many_simultaneous_changes').fixHint);
  });
});

describe('the other change rules do not look at controllers (krate-demo-phase25 FR-036)', () => {
  it('change_not_heard: a movement without a sounding note gives nothing', () => {
    expect(findingsOf(validate([wheel(100), wait(1000), wheel(0), wait(1000)]))).toEqual([]);
  });

  it('feature_not_demonstrated: a movement under a note demonstrates no feature', () => {
    const result = validate([NOTE, wheel(100), wait(1000), wheel(0), wait(4000)], { featureIds: ['feature.filter'] });
    expect(findingsOf(result)).toEqual(['feature_not_demonstrated /segments/0/featureIds/0']);
  });
});
