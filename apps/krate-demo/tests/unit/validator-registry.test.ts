// The rule registry and the timing classes (specs/krate-demo-phase7/spec.md FR-033, SC-002, DS8; plan 3.3, PD17;
// tasks.md T013). Every expectation is written by hand from the spec and the plan, never from the code under test.

import { readdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { RULES, ruleOf } from '../../src/validator/rules.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { ACTION_KINDS, TIMING_CLASS } from '../../src/validator/types.ts';
import type { TimingClass } from '../../src/validator/types.ts';

// Plan 3.3: the errors, 6 warnings and 2 review rules; then two errors of specs/krate-demo-phase12 (FR-026, FR-068),
// and two errors and a warning of specs/krate-demo-phase25 (FR-033 to FR-035), and an error and two warnings of
// specs/krate-demo-phase22 (FR-012, FR-019).
const ERRORS = [
  'file_too_large', 'not_json', 'schema_version_unsupported', 'schema_violation', 'noncanonical_name',
  'plugin_mismatch', 'plugin_version_incompatible', 'unknown_parameter', 'parameter_read_only', 'ramp_not_automatable',
  'value_out_of_range', 'not_a_step_value', 'ramp_on_stepped_parameter', 'unknown_preset', 'unknown_page',
  'action_not_supported', 'presentation_unavailable', 'unknown_element',
  'unsupported_action', 'invalid_action_arguments', 'midi_value_out_of_range', 'midi_events_out_of_order',
  'unmatched_note_off', 'note_retriggered', 'unknown_pattern', 'missing_note_off', 'note_past_segment_end',
  'segments_out_of_order', 'segments_overlap', 'contradictory_parameter', 'transition_past_segment_end',
  'transition_crosses_state_change', 'settle_too_short', 'duplicate_marker', 'segment_not_ended',
  'duration_out_of_limits', 'run_configuration_unsupported', 'plugin_has_no_event_input',
  'plugin_has_no_audio_output', 'unknown_narration_segment', 'unknown_demo_segment', 'narration_link_mismatch',
  'duplicate_id', 'unsafe_key', 'unknown_reference', 'unknown_feature', 'provenance_out_of_bounds',
  'element_unavailable', 'too_many_highlights',
  'midi_control_unavailable', 'pedal_not_released',
  'narration_wait_not_quiet',
] as const;
const WARNINGS = [
  'plugin_version_differs', 'run_differs_from_target', 'too_many_simultaneous_changes', 'feature_not_demonstrated',
  'change_not_heard', 'narration_overruns_segment',
  'controller_not_returned',
  'narration_wait_too_short', 'narration_wait_missing',
] as const;
const REVIEWS = ['needs_review', 'unreferenced_narration'] as const;
const ALL_IDS: readonly string[] = [...ERRORS, ...WARNINGS, ...REVIEWS];

// FR-033's two tables, spec.md "Plan §11 check | Rules" and "Plan §9.5 constraint | Rules".
const CHECKS: Readonly<Record<number, readonly string[]>> = {
  1: ['file_too_large', 'not_json', 'schema_version_unsupported', 'schema_violation', 'noncanonical_name'],
  2: ['plugin_mismatch', 'plugin_version_incompatible', 'plugin_version_differs'],
  3: ['unknown_parameter'],
  4: ['parameter_read_only', 'ramp_not_automatable'],
  5: ['value_out_of_range'],
  6: ['not_a_step_value', 'ramp_on_stepped_parameter'],
  7: ['unknown_preset'],
  8: ['unknown_page'],
  9: ['action_not_supported', 'midi_control_unavailable', 'presentation_unavailable', 'unknown_element',
    'unsupported_action', 'invalid_action_arguments', 'element_unavailable', 'too_many_highlights'],
  10: ['midi_value_out_of_range', 'midi_events_out_of_order', 'unmatched_note_off', 'note_retriggered',
    'unknown_pattern'],
  11: ['missing_note_off', 'note_past_segment_end'],
  12: ['segments_out_of_order', 'segments_overlap', 'contradictory_parameter', 'transition_past_segment_end',
    'transition_crosses_state_change', 'settle_too_short', 'duplicate_marker', 'segment_not_ended'],
  13: ['duration_out_of_limits', 'run_differs_from_target'],
  14: ['run_configuration_unsupported', 'plugin_has_no_event_input', 'plugin_has_no_audio_output'],
  15: ['unknown_narration_segment', 'unknown_demo_segment', 'narration_link_mismatch', 'duplicate_id', 'unsafe_key'],
  16: ['unknown_reference', 'needs_review', 'unreferenced_narration'],
};
const CONSTRAINTS: Readonly<Record<number, readonly string[]>> = {
  1: ['unknown_parameter', 'action_not_supported'],
  2: ['unknown_feature', 'unknown_element', 'parameter_read_only'],
  3: ['value_out_of_range', 'not_a_step_value'],
  4: ['contradictory_parameter'],
  5: ['duration_out_of_limits'],
  6: ['missing_note_off'],
  7: ['note_past_segment_end', 'pedal_not_released'],
  8: ['too_many_simultaneous_changes'],
};

// FR-070's eight rules whose fixture carries a context.json, and Phase 12's three.
const NEEDS_CONTEXT = [
  'unknown_element', 'unsupported_action', 'invalid_action_arguments', 'plugin_has_no_event_input',
  'plugin_has_no_audio_output', 'run_configuration_unsupported', 'plugin_version_incompatible',
  'plugin_version_differs', 'action_not_supported', 'element_unavailable', 'too_many_highlights',
];

const sorted = (xs: readonly string[]): string[] => [...xs].sort();

/** The plugin names, read like tools/lint-demo-plugin-names.js: directories under plugins/ other than `shared`. */
function pluginNames(): readonly string[] {
  const dir = fileURLToPath(new URL('../../../../plugins/', import.meta.url));
  return readdirSync(dir, { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared')
    .map((d) => d.name.toLowerCase());
}

describe('the rule registry (FR-033, plan 3.3)', () => {
  it('exactly the rule IDs of the three lists, each once', () => {
    expect(new Set(ALL_IDS).size).toBe(ALL_IDS.length);
    const ids = RULES.map((r) => r.id);
    expect(ids).toHaveLength(ALL_IDS.length);
    expect(new Set(ids).size).toBe(ids.length);
    expect(sorted(ids)).toEqual(sorted(ALL_IDS));
  });

  it('severities', () => {
    const by = (s: string): string[] => sorted(RULES.filter((r) => r.severity === s).map((r) => r.id));
    expect(by('error')).toEqual(sorted(ERRORS));
    expect(by('warning')).toEqual(sorted(WARNINGS));
    expect(by('review')).toEqual(sorted(REVIEWS));
  });

  it('phases', () => {
    const expected = new Map<string, string>([
      ['file_too_large', 'bytes'], ['not_json', 'bytes'], ['schema_version_unsupported', 'version'],
      ['schema_violation', 'schema'], ['noncanonical_name', 'schema'],
      ['too_many_simultaneous_changes', 'quality'], ['feature_not_demonstrated', 'quality'],
      ['change_not_heard', 'quality'], ['narration_overruns_segment', 'quality'],
      ['narration_wait_too_short', 'quality'], ['narration_wait_missing', 'quality'],
    ]);
    for (const r of RULES) expect([r.id, r.phase]).toEqual([r.id, expected.get(r.id) ?? 'semantic']);
  });

  it('SC-002 every plan check and constraint maps to a rule', () => {
    for (let n = 1; n <= 16; n++) {
      const named = RULES.filter((r) => r.planCheck === n).map((r) => r.id);
      expect([n, sorted(named)]).toEqual([n, sorted(CHECKS[n] ?? [])]);
      expect(named.length).toBeGreaterThan(0);
    }
    for (let n = 1; n <= 8; n++) {
      const named = RULES.filter((r) => r.constraint === n).map((r) => r.id);
      expect([n, sorted(named)]).toEqual([n, sorted(CONSTRAINTS[n] ?? [])]);
      expect(named.length).toBeGreaterThan(0);
    }
    for (const r of RULES) {
      expect(r.planCheck === null || (Number.isInteger(r.planCheck) && r.planCheck >= 1 && r.planCheck <= 16)).toBe(true);
      expect(r.constraint === null || (Number.isInteger(r.constraint) && r.constraint >= 1 && r.constraint <= 8)).toBe(true);
    }
  });

  it('needsContext is true exactly for FR-070\'s eight rules and Phase 12\'s three', () => {
    expect(sorted(RULES.filter((r) => r.needsContext).map((r) => r.id))).toEqual(sorted(NEEDS_CONTEXT));
  });

  it.each([
    ['narration_wait_not_quiet', 'error', 'semantic'],
    ['narration_wait_too_short', 'warning', 'quality'],
    ['narration_wait_missing', 'warning', 'quality'],
  ] as const)('Phase 22 %s: %s, %s, of no plan check, and its texts name the member and no number', (id, severity, phase) => {
    const row = ruleOf(id);
    expect(row).toMatchObject({ severity, phase, planCheck: null, constraint: null, needsContext: false });
    expect(row.trigger).toContain('`"untilNarrationEnds": true`');
    expect(`${row.trigger} ${row.fixHint}`).not.toMatch(/\d/);
  });

  it('every trigger and fixHint is non-empty, names no plugin and cites no plan section', () => {
    const names = pluginNames();
    expect(names.length).toBeGreaterThan(0);
    for (const r of RULES) {
      for (const text of [r.trigger, r.fixHint]) {
        expect([r.id, text.trim().length > 0]).toEqual([r.id, true]);
        expect([r.id, text.includes('plan §')]).toEqual([r.id, false]);
        const lower = text.toLowerCase();
        for (const name of names) expect([r.id, name, lower.includes(name)]).toEqual([r.id, name, false]);
      }
    }
  });

  it('action_failed and ramp_start_unknown are not registry IDs', () => {
    const ids: readonly string[] = RULES.map((r) => r.id);
    expect(ids).not.toContain('action_failed');
    expect(ids).not.toContain('ramp_start_unknown');
  });

  it('ruleOf returns the row and throws RangeError for an unknown ID', () => {
    for (const r of RULES) expect(ruleOf(r.id)).toBe(r);
    expect(ruleOf('settle_too_short')).toMatchObject({ id: 'settle_too_short', severity: 'error', planCheck: 12 });
    expect(() => ruleOf('action_failed' as RuleId)).toThrow(RangeError);
    expect(() => ruleOf('no_such_rule' as RuleId)).toThrow(RangeError);
  });
});

describe('DS8 TIMING_CLASS', () => {
  const key = (k: { readonly type: string; readonly action?: string }): string =>
    k.action === undefined ? k.type : `${k.type}:${k.action}`;
  // DS8's table, by hand.
  const EXPECTED: Readonly<Record<string, TimingClass | null>> = {
    set_parameter: 'fixed', sweep_parameter: 'fixed', wait: null,
    'midi:play_note': 'fixed', 'midi:play_chord': 'fixed', 'midi:play_events': 'fixed', 'midi:play_pattern': 'fixed',
    'midi:pitch_bend': 'fixed', 'midi:mod_wheel': 'fixed', 'midi:sustain_pedal': 'fixed', 'midi:aftertouch': 'fixed',
    'midi:control_change': 'fixed', 'midi:program_change': 'fixed',
    load_preset: 'must_complete', select_page: 'must_complete',
    'presentation:select': 'must_complete', 'presentation:open': 'must_complete', 'presentation:close': 'must_complete',
    'presentation:expand': 'must_complete', 'presentation:collapse': 'must_complete',
    'presentation:scroll_to': 'must_complete', 'presentation:show_tooltip': 'must_complete',
    'presentation:hide_tooltip': 'must_complete', 'presentation:reset_presentation_state': 'must_complete',
    'presentation:highlight': 'concurrent', 'presentation:clear_highlight': 'concurrent',
    'presentation:clear_all_highlights': 'concurrent',
    capture_marker: 'delayable',
  };

  it('covers the 28 action kinds', () => {
    expect(ACTION_KINDS).toHaveLength(28);
    expect(sorted(ACTION_KINDS.map(key))).toEqual(sorted(Object.keys(EXPECTED)));
  });

  it.each(ACTION_KINDS.map((k) => [key(k), k] as const))('%s', (name, kind) => {
    expect(TIMING_CLASS(kind)).toBe(EXPECTED[name]);
  });
});
