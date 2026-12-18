// T015: the report's text rendering (specs/krate-demo-phase7/plan.md section 3.13, PD10; spec DS16; tasks.md T015).
// Every report is built by hand here and every expected text is written by hand from plan 3.13's layout, never
// computed by the code under test. No other validator module is called.

import { describe, expect, it } from 'vitest';

import type { Finding, ReviewItem } from '../../src/validator/findings.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { OutlineSegment, ValidationReport } from '../../src/validator/report.ts';
import { renderReportText } from '../../src/validator/render-text.ts';

const DEMO_SHA = 'a'.repeat(64);
const SNAP_SHA = 'b'.repeat(64);
const BUNDLE_SHA = 'c'.repeat(64);

const HEADER_TAIL = [
  `demo.json sha256 ${DEMO_SHA} (1234 bytes)`,
  `snapshot sha256 ${SNAP_SHA}: plugin profundum 0.9.0; plugin build 0.9.1, bundle sha256 ${BUNDLE_SHA}`,
  'run configuration 48000 Hz, block 256, stereo',
];

function report(parts: Partial<ValidationReport> = {}): ValidationReport {
  return {
    schemaVersion: 1,
    valid: true,
    demoFile: { sha256: DEMO_SHA, bytes: 1234 },
    snapshot: { sha256: SNAP_SHA, pluginId: 'profundum', pluginVersion: '0.9.0' },
    pluginBuild: { pluginVersion: '0.9.1', bundleSha256: BUNDLE_SHA },
    limits: LIMITS,
    runConfiguration: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
    outline: [],
    findings: [],
    omittedFindings: 0,
    reviewItems: [],
    conditionsNotChecked: [],
    ...parts,
  };
}

function lines(text: string): string[] {
  expect(text.endsWith('\n')).toBe(true);
  return text.slice(0, -1).split('\n');
}

const RANGE_FINDING: Finding = {
  ruleId: 'value_out_of_range', severity: 'error', path: '/segments/0/actions/2/value', value: 1.5,
  allowed: { min: 0, max: 1 }, fixHint: 'Use a normalized value from 0 to 1.', message: 'The value 1.5 is outside 0..1.',
};

const ABSENT_FINDING: Finding = {
  ruleId: 'schema_violation', severity: 'error', path: '/segments/0', allowed: { description: 'an object with a member "title"' },
  fixHint: 'Add a title.', message: 'The segment has no title.',
};

const LIST_FINDING: Finding = {
  ruleId: 'unknown_parameter', severity: 'error', path: '/segments/1/actions/0/parameterId', value: 'osc.levl',
  allowed: { values: ['osc.level', 'osc.lfo', 'osc.legato'], more: 5 }, fixHint: 'Use a parameter ID from the catalog.',
  message: 'No parameter "osc.levl".',
};

const NAMED_STEPS_FINDING: Finding = {
  ruleId: 'not_a_step_value', severity: 'error', path: '/segments/1/actions/1/value', value: 0.2,
  allowed: { steps: [{ name: 'saw', value: 0 }, { name: 'square', value: 0.333333333333 }] },
  fixHint: 'Use one of the steps.', message: 'The value 0.2 is not a step.',
};

const UNNAMED_STEPS_FINDING: Finding = {
  ruleId: 'not_a_step_value', severity: 'error', path: '/segments/1/actions/2/value', value: { a: 1, b: [true, null] },
  allowed: { steps: [{ value: 0.5 }], more: 293 }, fixHint: 'Use one of the steps.', message: 'Not a step.',
};

const WARNING_FINDING: Finding = {
  ruleId: 'too_many_simultaneous_changes', severity: 'warning', path: '/segments/2', value: 6,
  allowed: { min: 0, max: 4 }, fixHint: 'Spread the changes out.', message: 'Six parameters change within 500 ms.',
};

describe('renderReportText (plan 3.13, DS16)', () => {
  it('renders a valid report with no findings: header, hash and run lines, Not checked none, an empty outline', () => {
    const text = renderReportText(report());
    expect(text).toBe([
      'krate-demo validation report: VALID (0 errors, 0 warnings, 0 review items)',
      ...HEADER_TAIL,
      '',
      'Not checked: none',
      '',
      'Outline',
      '',
    ].join('\n'));
    expect(text.includes('\r')).toBe(false);
  });

  it('renders INVALID with the counts, one block per finding in the order given, every allowed shape', () => {
    const r = report({
      valid: false,
      findings: [RANGE_FINDING, ABSENT_FINDING, LIST_FINDING, NAMED_STEPS_FINDING, UNNAMED_STEPS_FINDING, WARNING_FINDING],
    });
    expect(lines(renderReportText(r))).toEqual([
      'krate-demo validation report: INVALID (5 errors, 1 warnings, 0 review items)',
      ...HEADER_TAIL,
      '',
      'ERROR value_out_of_range at /segments/0/actions/2/value',
      '  value: 1.5',
      '  allowed: 0..1',
      '  fix: Use a normalized value from 0 to 1.',
      '  The value 1.5 is outside 0..1.',
      'ERROR schema_violation at /segments/0',
      '  value: (absent)',
      '  allowed: an object with a member "title"',
      '  fix: Add a title.',
      '  The segment has no title.',
      'ERROR unknown_parameter at /segments/1/actions/0/parameterId',
      '  value: "osc.levl"',
      '  allowed: osc.level, osc.lfo, osc.legato (and 5 more)',
      '  fix: Use a parameter ID from the catalog.',
      '  No parameter "osc.levl".',
      'ERROR not_a_step_value at /segments/1/actions/1/value',
      '  value: 0.2',
      '  allowed: saw (0), square (0.333333333333)',
      '  fix: Use one of the steps.',
      '  The value 0.2 is not a step.',
      'ERROR not_a_step_value at /segments/1/actions/2/value',
      '  value: {"a":1,"b":[true,null]}',
      '  allowed: 0.5 (and 293 more)',
      '  fix: Use one of the steps.',
      '  Not a step.',
      'WARNING too_many_simultaneous_changes at /segments/2',
      '  value: 6',
      '  allowed: 0..4',
      '  fix: Spread the changes out.',
      '  Six parameters change within 500 ms.',
      '',
      'Not checked: none',
      '',
      'Outline',
    ]);
  });

  it('keeps the order given, never re-sorting', () => {
    const text = renderReportText(report({ valid: false, findings: [WARNING_FINDING, RANGE_FINDING] }));
    expect(text.indexOf('WARNING too_many')).toBeLessThan(text.indexOf('ERROR value_out_of_range'));
  });

  it('prints the omitted count exactly when omittedFindings > 0', () => {
    const withMore = lines(renderReportText(report({ valid: false, findings: [RANGE_FINDING], omittedFindings: 37 })));
    expect(withMore.slice(5, 12)).toEqual([
      'ERROR value_out_of_range at /segments/0/actions/2/value',
      '  value: 1.5',
      '  allowed: 0..1',
      '  fix: Use a normalized value from 0 to 1.',
      '  The value 1.5 is outside 0..1.',
      '(37 more findings not listed)',
      '',
    ]);
    const without = renderReportText(report({ valid: false, findings: [RANGE_FINDING], omittedFindings: 0 }));
    expect(without.includes('more findings not listed')).toBe(false);
  });

  it('renders the list and steps shapes without a "more" suffix when more is absent or 0', () => {
    const f: Finding = { ...LIST_FINDING, allowed: { values: ['a', 'b'], more: 0 } };
    const g: Finding = { ...UNNAMED_STEPS_FINDING, allowed: { steps: [{ value: 0 }, { value: 1 }] } };
    const out = renderReportText(report({ valid: false, findings: [f, g] }));
    expect(out.includes('  allowed: a, b\n')).toBe(true);
    expect(out.includes('  allowed: 0, 1\n')).toBe(true);
    expect(out.includes('more)')).toBe(false);
  });

  it('renders review lines with the reason, or the message when there is no reason, and counts them', () => {
    const withReason: ReviewItem = {
      ruleId: 'needs_review', severity: 'review', path: '/narration/1/needsReview', allowed: { description: 'a human check' },
      fixHint: 'Check it.', message: 'Narration n2 asks for review.', narrationId: 'n2', reason: 'Check the cutoff claim.',
    };
    const withoutReason: ReviewItem = {
      ruleId: 'unreferenced_narration', severity: 'review', path: '/narration/2', allowed: { description: 'a reference' },
      fixHint: 'Add a reference.', message: 'Narration n3 cites nothing.', narrationId: 'n3',
    };
    expect(lines(renderReportText(report({ reviewItems: [withReason, withoutReason] })))).toEqual([
      'krate-demo validation report: VALID (0 errors, 0 warnings, 2 review items)',
      ...HEADER_TAIL,
      '',
      'REVIEW needs_review at /narration/1/needsReview (narration n2): Check the cutoff claim.',
      'REVIEW unreferenced_narration at /narration/2 (narration n3): Narration n3 cites nothing.',
      '',
      'Not checked: none',
      '',
      'Outline',
    ]);
  });

  it('lists the conditions not checked, comma-separated, and the mono run configuration', () => {
    const out = lines(renderReportText(report({
      runConfiguration: { sampleRate: 44100, blockSize: 512, channels: 'mono' },
      conditionsNotChecked: ['plugin_has_no_audio_output', 'release_tail'],
    })));
    expect(out[3]).toBe('run configuration 44100 Hz, block 512, mono');
    expect(out).toContain('Not checked: plugin_has_no_audio_output, release_tail');
  });

  it('renders the outline: segment line, purpose, actions with and without an end, markers, shots in order', () => {
    const s1: OutlineSegment = {
      id: 'intro', title: 'Meet the bass', purpose: 'Show the oscillator.', startTimeMs: 0, durationMs: 8000,
      actions: [
        { path: '/segments/0/actions/0', type: 'set_parameter', atMs: 0 },
        { path: '/segments/0/actions/1', type: 'midi', action: 'play_note', atMs: 300, endMs: 1300 },
        { path: '/segments/0/actions/2', type: 'presentation', action: 'highlight', atMs: 1300 },
        { path: '/segments/0/actions/3', type: 'sweep_parameter', atMs: 1300, endMs: 4300 },
      ],
      markers: [
        { marker: 'drop', path: '/segments/0/actions/4', atMs: 4300, holdable: true },
        { marker: 'end', path: '/segments/0/actions/5', atMs: 7000, holdable: false },
      ],
      shots: ['Close-up of the oscillator panel', 'Wide view of the editor'],
    };
    const s2: OutlineSegment = {
      id: 'filter', title: 'The filter', purpose: 'Open the filter.', startTimeMs: 8000, durationMs: 5000,
      actions: [{ path: '/segments/1/actions/0', type: 'wait', atMs: 8000, endMs: 9000 }], markers: [], shots: [],
    };
    expect(lines(renderReportText(report({ outline: [s1, s2] })))).toEqual([
      'krate-demo validation report: VALID (0 errors, 0 warnings, 0 review items)',
      ...HEADER_TAIL,
      '',
      'Not checked: none',
      '',
      'Outline',
      'segment intro "Meet the bass": starts 0 ms, lasts 8000 ms',
      '  purpose: Show the oscillator.',
      '  0 ms  set_parameter  /segments/0/actions/0',
      '  300 ms to 1300 ms  midi play_note  /segments/0/actions/1',
      '  1300 ms  presentation highlight  /segments/0/actions/2',
      '  1300 ms to 4300 ms  sweep_parameter  /segments/0/actions/3',
      '  marker drop at 4300 ms, holdable',
      '  marker end at 7000 ms, not holdable',
      '  shot: Close-up of the oscillator panel',
      '  shot: Wide view of the editor',
      'segment filter "The filter": starts 8000 ms, lasts 5000 ms',
      '  purpose: Open the filter.',
      '  8000 ms to 9000 ms  wait  /segments/1/actions/0',
    ]);
  });

  it('renders the full DS16 order: findings, review items, Not checked, outline; LF only, one final newline', () => {
    const review: ReviewItem = {
      ruleId: 'needs_review', severity: 'review', path: '/narration/0/needsReview', allowed: { description: 'x' },
      fixHint: 'f', message: 'm', narrationId: 'n1', reason: 'r',
    };
    const seg: OutlineSegment = {
      id: 's', title: 'T', purpose: 'P', startTimeMs: 0, durationMs: 1000, actions: [], markers: [], shots: [],
    };
    const text = renderReportText(report({
      valid: false, findings: [RANGE_FINDING, WARNING_FINDING], omittedFindings: 2, reviewItems: [review],
      conditionsNotChecked: ['release_tail'], outline: [seg],
    }));
    expect(text).toBe([
      'krate-demo validation report: INVALID (1 errors, 1 warnings, 1 review items)',
      ...HEADER_TAIL,
      '',
      'ERROR value_out_of_range at /segments/0/actions/2/value',
      '  value: 1.5',
      '  allowed: 0..1',
      '  fix: Use a normalized value from 0 to 1.',
      '  The value 1.5 is outside 0..1.',
      'WARNING too_many_simultaneous_changes at /segments/2',
      '  value: 6',
      '  allowed: 0..4',
      '  fix: Spread the changes out.',
      '  Six parameters change within 500 ms.',
      '(2 more findings not listed)',
      '',
      'REVIEW needs_review at /narration/0/needsReview (narration n1): r',
      '',
      'Not checked: release_tail',
      '',
      'Outline',
      'segment s "T": starts 0 ms, lasts 1000 ms',
      '  purpose: P',
      '',
    ].join('\n'));
    expect(text.includes('\r')).toBe(false);
    expect(text.endsWith('\n\n')).toBe(false);
  });
});
