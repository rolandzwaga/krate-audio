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
