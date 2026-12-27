// SC-024 through the whole validator (specs/krate-demo-phase7/tasks.md T057; spec FR-026, DS4 "Duration", Q4): the
// segment ends at its final cursor, and a note's release (its note-off plus the plugin's tail, or
// LIMITS.releaseAllowanceMs when no tail is known) must fit inside it. A gap before the next segment's `startTimeMs`
// does not extend the segment. The timeline rules' SC-001 fixtures are under tests/fixtures/demo-files/rules/.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import type { PluginFacts, RunConfiguration } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';

const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });

const AT_48K: RunConfiguration = { sampleRate: 48000, blockSize: 256, channels: 'stereo' };
const ONE_SECOND_TAIL: PluginFacts = {
  buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 },
  tailSamples: '48000',
};

function validate(doc: unknown, overrides?: Partial<ValidationContext>): ValidationResult {
  return validateDemo(demoBytes(doc), exampleContext(overrides));
}

const pathsOf = (result: ValidationResult, ruleId: string): string[] =>
  result.report.findings.filter((f) => f.ruleId === ruleId).map((f) => f.path);

/** A one-second note, then a wait that leaves `afterOffMs` from its note-off to the segment's final cursor. */
const noteThenWait = (afterOffMs: number): Record<string, unknown> => oneSegmentFile([note(60, 1000), wait(1000 + afterOffMs)]);

describe('SC-024 segment_not_ended thresholds', () => {
  it('no facts: the allowance is releaseAllowanceMs; 1999 ms after the note-off is refused, exactly 2000 accepted', () => {
    expect(LIMITS.releaseAllowanceMs).toBe(2000);
    const refused = validate(noteThenWait(1999));
    expect(refused.report.valid).toBe(false);
    expect(pathsOf(refused, 'segment_not_ended')).toEqual(['/segments/0/actions/0']);
    expect(refused.validated).toBeUndefined();

    const accepted = validate(noteThenWait(2000));
    expect(pathsOf(accepted, 'segment_not_ended')).toEqual([]);
    expect(accepted.report.valid).toBe(true);
    expect(accepted.validated).toBeDefined();
  });

  it('tailSamples 48000 at 48 kHz is a 1000 ms release: 999 ms refused, 1000 ms accepted', () => {
    const context = { runConfiguration: AT_48K, pluginFacts: ONE_SECOND_TAIL };
    const refused = validate(noteThenWait(999), context);
    expect(pathsOf(refused, 'segment_not_ended')).toEqual(['/segments/0/actions/0']);
    expect(refused.report.valid).toBe(false);

    const accepted = validate(noteThenWait(1000), context);
    expect(pathsOf(accepted, 'segment_not_ended')).toEqual([]);
    expect(accepted.report.valid).toBe(true);
    // The same file under the default allowance (no facts) is refused: the tail, not the allowance, decided.
    expect(pathsOf(validate(noteThenWait(1000)), 'segment_not_ended')).toEqual(['/segments/0/actions/0']);
  });

  it('a 5000 ms gap before the next segment does not extend the first: its release still has to fit', () => {
    // Segment `intro` ends at its final cursor, 2500 ms (the note-off at 1000 plus 1500); the release runs to 3000.
    // Segment `outro` starts 5000 ms after `intro` ends.
    const doc = oneSegmentFile([note(60, 1000), wait(1500)], {
      top: { targetDurationMs: 11500 },
    });
    const segments = doc.segments as Record<string, unknown>[];
    const narration = doc.narration as Record<string, unknown>[];
    segments.push({
      id: 'outro',
      title: 'Outro',
      purpose: 'End on the filter.',
      documentationReferences: [{ catalog: 'filter.cutoff' }],
      startTimeMs: 7500,
      actions: [note(60, 1000), wait(3000)],
      narrationSegmentId: 'outro_voice',
    });
    narration.push({
      id: 'outro_voice',
      demoSegmentId: 'outro',
      text: 'That was the filter.',
      estimatedDurationMs: 1000,
      references: [{ catalog: 'filter.cutoff' }],
    });

    const result = validate(doc);
    expect(pathsOf(result, 'segment_not_ended')).toEqual(['/segments/0/actions/0']);
    expect(result.report.valid).toBe(false);
    expect(result.validated).toBeUndefined();

    // Control: with the first segment's release inside it, the same two-segment layout is valid.
    (segments[0] as { actions: unknown[] }).actions = [note(60, 1000), wait(3000)];
    segments[1] = { ...segments[1], startTimeMs: 9000 };
    const control = validate({ ...doc, targetDurationMs: 13000 });
    expect(pathsOf(control, 'segment_not_ended')).toEqual([]);
    expect(control.report.valid).toBe(true);
  });
});

// The controller rules (specs/krate-demo-phase25/plan.md section 3.12; SC-009): each condition met, and missed by one step.
describe('SC-009 controllers and programs', () => {
  const at = (rampDurationMs?: number, channel?: number): Record<string, number> =>
    ({ ...(rampDurationMs === undefined ? {} : { rampDurationMs }), ...(channel === undefined ? {} : { channel }) });
  const bend = (value: number, rampMs?: number, channel?: number): unknown =>
    ({ type: 'midi', action: 'pitch_bend', value, ...at(rampMs, channel) });
  const mod = (value: number, rampMs?: number, channel?: number): unknown =>
    ({ type: 'midi', action: 'mod_wheel', value, ...at(rampMs, channel) });
  const control = (controller: number, value: number): unknown => ({ type: 'midi', action: 'control_change', controller, value });
  const pedal = (down: boolean): unknown => ({ type: 'midi', action: 'sustain_pedal', down });
  const program = (n: number): unknown => ({ type: 'midi', action: 'program_change', program: n });
  const events = (...list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
  const cc = (timeMs: number, controller: number, value: number): unknown => ({ timeMs, type: 'controlChange', controller, value });
  const set = (parameterId: string, value: number, rampDurationMs?: number): unknown =>
    ({ type: 'set_parameter', parameterId, value, ...at(rampDurationMs) });
  const loadPreset: unknown = { type: 'load_preset', presetId: 'preset.bass.round' };

  const findingsOf = (actions: readonly unknown[]): ValidationResult['report']['findings'] =>
    validate(oneSegmentFile(actions)).report.findings.filter((f) => f.ruleId !== 'change_not_heard');
  /** `<rule> <path below the segment's actions>` of every finding, but for `change_not_heard`. */
  const found = (actions: readonly unknown[]): string[] =>
    findingsOf(actions).map((f) => `${f.ruleId} ${f.path.replace('/segments/0/actions/', '')}`);
  const messageOf = (actions: readonly unknown[]): string | undefined => findingsOf(actions)[0]?.message;

  it.each([
    ['sustain_pedal', pedal(true), pedal(false), '0'],
    ['control_change 64', control(64, 64), control(64, 0), '0'],
    ['a controlChange event of 64', events(cc(0, 64, 64)), events(cc(0, 64, 0)), '0/events/0'],
  ])('pedal_not_released, FR-017 through %s', (_spelling, press, lift, path) => {
    expect(found([press, wait(1000)])).toEqual([`pedal_not_released ${path}`]);
    expect(found([press, wait(1000), lift, wait(100)])).toEqual([]);
    // The same model behind all three: the pedal holds the note, and a preset load asks for it up.
    expect(found([press, note(60, 100), wait(1000), lift, wait(1999)])).toEqual(['segment_not_ended 1']);
    expect(found([press, wait(1000), loadPreset, wait(300), lift, wait(100)])).toEqual(['transition_crosses_state_change 2']);
  });

  it('pedal_not_released: down from 64, and at the movement that pressed it; 63 is only not returned', () => {
    expect(found([control(64, 63), wait(1000)])).toEqual(['controller_not_returned 0']);
    expect(found([pedal(true), wait(500), control(64, 100), wait(500)])).toEqual(['pedal_not_released 0']);
  });

  it('controller_not_returned: one step beside the default, at the last movement; a warning that allows the default', () => {
    expect(found([mod(1), wait(1000)])).toEqual(['controller_not_returned 0']);
    expect(found([mod(0), wait(1000)])).toEqual([]);
    expect(found([bend(9000), wait(500), bend(8193, 100), wait(500)])).toEqual(['controller_not_returned 2']);
    expect(found([bend(9000), wait(500), bend(8192, 100), wait(500)])).toEqual([]);
    const result = validate(oneSegmentFile([bend(8193), wait(1000)]));
    expect(result.report.valid).toBe(true);
    expect(result.report.findings).toMatchObject([{ severity: 'warning', allowed: { values: [8192] } }]);
  });

  it('a return on another channel of the same target counts (FR-032)', () => {
    expect(found([mod(90, undefined, 0), wait(1000), mod(0, undefined, 1), wait(100)])).toEqual([]);
  });

  it('contradictory_parameter: a value inside a ramp of its target, at the later of the two in the file, in both orders', () => {
    const rampFirst = (ms: number): readonly unknown[] => [mod(0, 1000), wait(ms), mod(0), wait(2000 - ms)];
    expect(found([mod(0, 1000), mod(0), wait(1000)])).toEqual(['contradictory_parameter 1']);
    expect(found(rampFirst(999))).toEqual(['contradictory_parameter 2']);
    expect(found(rampFirst(1000))).toEqual([]);
    expect(found([mod(0), mod(0, 1000), wait(1000)])).toEqual([]);
    // The event is the earlier one in the file and falls into a ramp that a later action starts (C2).
    const eventFirst = (ms: number): readonly unknown[] => [events(cc(ms, 1, 0)), wait(500), mod(0, 500), wait(1000)];
    expect(found(eventFirst(500))).toEqual([]);
    expect(found(eventFirst(501))).toEqual(['contradictory_parameter 2']);
    expect(found(eventFirst(999))).toEqual(['contradictory_parameter 2']);
    expect(found(eventFirst(1000))).toEqual([]);
  });

  it('contradictory_parameter: two ramps of one target, on any channel; two targets may overlap', () => {
    const second = (ms: number, ramp: unknown): readonly unknown[] => [mod(0, 1000), wait(ms), ramp, wait(2000 - ms)];
    expect(found(second(999, mod(0, 500, 5)))).toEqual(['contradictory_parameter 2']);
    expect(found(second(1000, mod(0, 500, 5)))).toEqual([]);
    expect(found(second(500, bend(8192, 500)))).toEqual([]);
  });

  it('transition_past_segment_end: a ramp or an event one millisecond after the end', () => {
    expect(found([mod(0, 1001), wait(1000)])).toEqual(['transition_past_segment_end 0']);
    expect(found([mod(0, 1000), wait(1000)])).toEqual([]);
    expect(found([events(cc(1001, 1, 0)), wait(1000)])).toEqual(['transition_past_segment_end 0/events/0']);
    expect(found([events(cc(1000, 1, 0)), wait(1000)])).toEqual([]);
  });

  it('transition_crosses_state_change: a controller ramp that runs at each clearing action', () => {
    for (const clear of [loadPreset, program(1), set('voice.mode', 1)]) {
      expect(found([mod(0, 1000), wait(999), clear, wait(1000)])).toEqual(['transition_crosses_state_change 2']);
    }
    for (const clear of [loadPreset, set('voice.mode', 1)]) {
      expect(found([mod(0, 1000), wait(1000), clear, wait(1000)])).toEqual([]);
    }
    expect(found([mod(0, 1000), wait(1300), program(1), wait(1000)])).toEqual([]);
  });

  it('transition_crosses_state_change: a parameter ramp that runs at a program_change', () => {
    const actions = [set('filter.cutoff', 0.9, 1000), wait(999), program(1), wait(1000)];
    expect(found(actions)).toEqual(['transition_crosses_state_change 2']);
    expect(findingsOf(actions)[0]).toMatchObject({
      message: 'the program change at 999 ms happens while the ramp of filter.cutoff at /segments/0/actions/0 runs from 0 ms to 1000 ms',
      fixHint: 'Add a `wait` so the transition ends before the program change.',
    });
  });

  describe.each([['a pedal that is down', pedal(true), pedal(false), 'Sustain Pedal', 0],
    ['a wheel away from its default', bend(8193), bend(8192), 'Pitch Bend', 8192],
    ['a control_change of 64 at 30', control(64, 30), control(64, 0), 'Sustain Pedal', 0],
  ] as const)('a controller at rest: %s', (_what, away, back, name, defaultNumber) => {
    it.each([['load_preset', loadPreset], ['program_change', program(1)]])('at a %s', (_clear, clear) => {
      const actions = [away, wait(300), clear, wait(300), back, wait(700)];
      expect(found(actions)).toEqual(['transition_crosses_state_change 2']);
      const f = findingsOf(actions)[0];
      expect(f?.message).toContain(name);
      expect(f?.allowed).toEqual({ description: `${name} at its default, ${String(defaultNumber)}, at 300 ms` });
      expect(f?.fixHint).toContain('back to its default');

      expect(found([away, wait(300), back, wait(300), clear, wait(700)])).toEqual([]);
      // Back at the same time: earlier in the file it counts, later it does not.
      expect(found([away, wait(300), back, clear, wait(700)])).not.toContain('transition_crosses_state_change 3');
      expect(found([away, wait(300), clear, back, wait(700)])).toContain('transition_crosses_state_change 2');
    });

    it('not at an instant set of a non-automatable parameter', () => {
      expect(found([away, wait(300), set('voice.mode', 1), wait(300), back, wait(700)])).toEqual([]);
    });
  });

  it('a return right before a load_preset at the same time gives no finding at all', () => {
    expect(found([mod(90), wait(300), mod(0), loadPreset, wait(700)])).toEqual([]);
  });

  it('settle_too_short after a program_change: the next action, 299 and 300 ms later', () => {
    const next = (ms: number): readonly unknown[] => [program(1), wait(ms), note(60, 100), wait(2100)];
    expect(found(next(299))).toEqual(['settle_too_short 2']);
    expect(found(next(300))).toEqual([]);
    expect(findingsOf(next(299))[0]).toMatchObject({
      allowed: { description: 'at or after 300 ms: the program_change at /segments/0/actions/0 plus settleMs' },
      message: 'the midi play_note at 299 ms comes 299 ms after the program_change at /segments/0/actions/0; it needs 300 ms',
      fixHint: 'Put a `wait` of at least `settleMs` after the `program_change`.',
    });
    expect(found([program(1), wait(299), program(2), wait(1000)])).toEqual(['settle_too_short 2']);
    expect(found([program(1), wait(299), loadPreset, wait(1000)])).toEqual(['settle_too_short 2']);
  });

  it('settle_too_short after a program_change: an event of a play_events that began earlier', () => {
    const event = (ms: number): readonly unknown[] => [events(cc(ms, 1, 0)), wait(500), program(1), wait(1000)];
    expect(found(event(799))).toEqual(['settle_too_short 0/events/0']);
    expect(found(event(800))).toEqual([]);
    // Both sides are judged: the first later action and the first later movement.
    expect(found([events(cc(700, 1, 0)), wait(500), program(1), wait(100), note(60, 100), wait(2100)]))
      .toEqual(['settle_too_short 0/events/0', 'settle_too_short 4']);
  });

  it('settle_too_short before a program_change: a set, the end of a ramp, a sweep and a movement, 299 and 300 ms earlier', () => {
    const sweep = { type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs: 1000, halfCycles: 2 };
    for (const [change, endMs] of [
      [set('filter.cutoff', 0.3), 0], [set('filter.cutoff', 0.3, 1000), 1000], [sweep, 1000], [mod(0), 0], [mod(0, 1000), 1000],
      [events(cc(700, 1, 0)), 700],
    ] as const) {
      expect(found([change, wait(endMs + 299), program(1), wait(1000)])).toEqual(['settle_too_short 2']);
      expect(found([change, wait(endMs + 300), program(1), wait(1000)])).toEqual([]);
    }
  });

  it('settle_too_short: a set at the time of the program_change, before and after it in the file', () => {
    expect(found([set('filter.cutoff', 0.3), program(1), wait(1000)])).toEqual(['settle_too_short 1']);
    expect(found([program(1), set('filter.cutoff', 0.3), wait(1000)])).toEqual(['settle_too_short 1']);
  });

  it('FR-058 and FR-059: ramps, and movements on the millisecond of a note-on and a note-off, give nothing at all', () => {
    const result = validate(oneSegmentFile([
      note(60, 1000), mod(90, 1000), wait(1000), mod(0, 500), bend(9000), wait(500), bend(8192), wait(2000),
    ]));
    expect(result.report.valid).toBe(true);
    expect(result.report.findings).toEqual([]);
    expect(result.report.reviewItems).toEqual([]);
  });

  it('the texts of findings without a controller are the ones of before', () => {
    const ramp = set('filter.cutoff', 0.9, 1000);
    expect(messageOf([ramp, wait(500), set('filter.cutoff', 0.3), wait(500)])).toBe(
      'the immediate of filter.cutoff at 500 ms overlaps the ramp at /segments/0/actions/0, which runs from 0 ms to 1000 ms');
    expect(messageOf([ramp, wait(500), loadPreset, wait(500)])).toBe(
      'the preset load at 500 ms happens while the ramp of filter.cutoff at /segments/0/actions/0 runs from 0 ms to 1000 ms');
    expect(messageOf([ramp, wait(500), set('voice.mode', 1), wait(500)])).toBe('the instant set of a non-automatable parameter '
      + 'at 500 ms happens while the ramp of filter.cutoff at /segments/0/actions/0 runs from 0 ms to 1000 ms');
    expect(messageOf([set('filter.cutoff', 0.9, 1001), wait(1000)])).toBe(
      'the ramp of filter.cutoff ends at 1001 ms, after the segment\'s end at 1000 ms');
    expect(messageOf([loadPreset, wait(100), note(60, 100), wait(2100)])).toBe(
      'the midi at 100 ms comes 100 ms after the must-complete load_preset at /segments/0/actions/0; it needs 300 ms');
    expect(messageOf([note(60, 1000), wait(2999)])).toBe(
      'channel 0 note 60 sounds until 3000 ms (note-off plus release), after the segment\'s end at 2999 ms');
  });
});
