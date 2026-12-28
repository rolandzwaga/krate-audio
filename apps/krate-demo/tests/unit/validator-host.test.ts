// The host-support, presentation and audio-condition rules (specs/krate-demo-phase7/plan.md section 3.10, PD19; spec
// FR-028, FR-029, DS13; tasks.md T054 and correction 13). The SC-001 fixtures of these eight rules run in
// validator-rules.test.ts; the cases here are the named ones of T054.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import type { PluginFacts } from '../../src/validator/host-profile.ts';
import { presentationIntake } from '../../src/validator/presentation-intake.ts';
import { demoBytes, exampleContext, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';

const schemaOf = (name: string): unknown => readFixtureJson(`example/${name}`);
const GOOD_SCHEMA = schemaOf('presentation-schema.json');

const NOTE = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 } as const;
/** Lets the note's release (the 2000 ms allowance) end inside the segment. */
const TAIL = { type: 'wait', durationMs: 3000 } as const;
const SETTLE = { type: 'wait', durationMs: 1000 } as const;

const PRESENTATION_RULES: readonly string[] = ['unknown_element', 'unsupported_action', 'invalid_action_arguments'];

function validate(actions: readonly unknown[], overrides?: Partial<ValidationContext>): ValidationResult {
  return validateDemo(demoBytes(oneSegmentFile(actions)), exampleContext(overrides));
}

function errorsOf(result: ValidationResult): readonly string[] {
  return result.report.findings.filter((f) => f.severity === 'error').map((f) => `${f.ruleId} ${f.path}`);
}

function findingAt(result: ValidationResult, rule: string, path: string): ValidationResult['report']['findings'][number] {
  const found = result.report.findings.find((f) => f.ruleId === rule && f.path === path);
  if (found === undefined) throw new Error(`no ${rule} at ${path} in ${JSON.stringify(errorsOf(result))}`);
  return found;
}

const highlight = (elementId: string, args?: Record<string, unknown>): Record<string, unknown> => ({
  type: 'presentation', action: 'highlight', elementId, ...(args === undefined ? {} : { arguments: args }),
});

describe('PD19 and the presentation rules (FR-028, DS13)', () => {
  // One highlight of an element the schema lacks, one action its element does not allow.
  const TWO_BAD = [highlight('filter.resonance_control'), highlight('main.filter_tab'), NOTE, TAIL];

  it('the accepted schema feeds unknown_element and unsupported_action', () => {
    const result = validate(TWO_BAD, { presentationSchema: GOOD_SCHEMA });
    expect(errorsOf(result)).toEqual([
      'unknown_element /segments/0/actions/0/elementId',
      'unsupported_action /segments/0/actions/1/action',
    ]);
    expect(findingAt(result, 'unknown_element', '/segments/0/actions/0/elementId').allowed)
      .toEqual({ values: ['filter.cutoff_control', 'main.filter_tab'] });
    expect(findingAt(result, 'unsupported_action', '/segments/0/actions/1/action').allowed).toEqual({ values: ['select'] });
    expect(result.validated).toBeUndefined();
  });

  it('PD19 presentation schema intake', () => {
    const refusals: readonly { readonly file: string; readonly names: readonly (string | RegExp)[] }[] = [
      { file: 'presentation-schema-major2.json', names: [/\b2\b/] },
      { file: 'presentation-schema-malformed.json', names: ['elements'] },
      { file: 'presentation-schema-other-plugin.json', names: ['other_synth', 'example_synth'] },
    ];
    for (const { file, names } of refusals) {
      const schema = schemaOf(file);
      const intake = presentationIntake(schema, 'example_synth');
      if (intake.status !== 'refused') throw new Error(`${file} was not refused`);
      const result = validate(TWO_BAD, { presentationSchema: schema });

      expect(errorsOf(result), file).toEqual([
        'presentation_unavailable /segments/0/actions/0/action',
        'presentation_unavailable /segments/0/actions/1/action',
      ]);
      for (const path of ['/segments/0/actions/0/action', '/segments/0/actions/1/action']) {
        const { message } = findingAt(result, 'presentation_unavailable', path);
        expect(message, file).toContain(intake.reason); // the shape issue, the version, the two IDs
        for (const name of names) {
          if (typeof name === 'string') expect(message, file).toContain(name);
          else expect(message, file).toMatch(name);
        }
      }
      expect(result.report.findings.filter((f) => PRESENTATION_RULES.includes(f.ruleId)), file).toEqual([]);
      expect(result.validated, file).toBeUndefined();
    }
  });

  it('no schema: every presentation action is presentation_unavailable, element-less ones too', () => {
    const result = validate([
      highlight('filter.cutoff_control'), { type: 'presentation', action: 'clear_all_highlights' }, NOTE, TAIL,
    ]);
    expect(errorsOf(result)).toEqual([
      'presentation_unavailable /segments/0/actions/0/action',
      'presentation_unavailable /segments/0/actions/1/action',
    ]);
    expect(result.report.findings.filter((f) => PRESENTATION_RULES.includes(f.ruleId))).toEqual([]);
  });

  it('valid presentation actions under the accepted schema', () => {
    const result = validate([
      { type: 'presentation', action: 'select', elementId: 'main.filter_tab' }, SETTLE,
      highlight('filter.cutoff_control', { style: 'demo_focus', durationMs: 1 }),
      highlight('filter.cutoff_control', { durationMs: 600000 }),
      { type: 'presentation', action: 'clear_highlight', elementId: 'filter.cutoff_control' },
      { type: 'presentation', action: 'clear_all_highlights' },
      NOTE, TAIL,
    ], { presentationSchema: GOOD_SCHEMA });
    expect(errorsOf(result)).toEqual([]);
    expect(result.validated?.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
  });

  it('highlight arguments.style not in highlightStyles → invalid_action_arguments', () => {
    const result = validate([highlight('filter.cutoff_control', { style: 'glow' }), NOTE, TAIL], { presentationSchema: GOOD_SCHEMA });
    expect(errorsOf(result)).toEqual(['invalid_action_arguments /segments/0/actions/0/arguments/style']);
    const f = findingAt(result, 'invalid_action_arguments', '/segments/0/actions/0/arguments/style');
    expect(f.value).toBe('glow');
    expect(f.allowed).toEqual({ values: ['demo_focus'] });
  });

  it('highlight arguments.durationMs 600001 (and 0) → invalid_action_arguments', () => {
    for (const durationMs of [0, 600001]) {
      const result = validate([highlight('filter.cutoff_control', { durationMs }), NOTE, TAIL], { presentationSchema: GOOD_SCHEMA });
      expect(errorsOf(result), String(durationMs)).toEqual(['invalid_action_arguments /segments/0/actions/0/arguments/durationMs']);
      const f = findingAt(result, 'invalid_action_arguments', '/segments/0/actions/0/arguments/durationMs');
      expect(f.value).toBe(durationMs);
      expect(f.allowed).toEqual({ min: 1, max: 600000 });
    }
  });

  it('arguments on select → invalid_action_arguments at /arguments', () => {
    const result = validate([
      { type: 'presentation', action: 'select', elementId: 'main.filter_tab', arguments: { style: 'demo_focus' } }, SETTLE, NOTE, TAIL,
    ], { presentationSchema: GOOD_SCHEMA });
    expect(errorsOf(result)).toEqual(['invalid_action_arguments /segments/0/actions/0/arguments']);
    expect(findingAt(result, 'invalid_action_arguments', '/segments/0/actions/0/arguments').value).toEqual({ style: 'demo_focus' });
  });
});

describe('host support and the run configuration (FR-028, FR-029, DS13)', () => {
  it('select_page of a known page → presentation_unavailable only without a schema, action_not_supported only without a tab', () => {
    const actions = [{ type: 'select_page', pageId: 'page.filter' }, SETTLE, NOTE, TAIL];
    const without = validate(actions);
    expect(errorsOf(without)).toEqual(['presentation_unavailable /segments/0/actions/0/pageId']);
    expect(findingAt(without, 'presentation_unavailable', '/segments/0/actions/0/pageId').value).toBe('page.filter');
    const noTab = validate(actions, { presentationSchema: GOOD_SCHEMA });
    expect(errorsOf(noTab)).toEqual(['action_not_supported /segments/0/actions/0/pageId']);
    expect(findingAt(noTab, 'action_not_supported', '/segments/0/actions/0/pageId').value).toBe('page.filter');
  });

  it('block size 31 and 4097 → run_configuration_unsupported; 32 and 4096 accepted', () => {
    for (const blockSize of [31, 4097]) {
      const result = validate([NOTE, TAIL], { runConfiguration: { sampleRate: 48000, blockSize, channels: 'stereo' } });
      expect(errorsOf(result), String(blockSize)).toEqual(['run_configuration_unsupported /pluginId']);
      const f = findingAt(result, 'run_configuration_unsupported', '/pluginId');
      expect(f.value).toBe('example_synth');
      expect(f.allowed).toEqual({ min: 32, max: 4096 });
      expect(f.message).toContain(String(blockSize));
    }
    for (const blockSize of [32, 4096]) {
      const result = validate([NOTE, TAIL], { runConfiguration: { sampleRate: 48000, blockSize, channels: 'stereo' } });
      expect(errorsOf(result), String(blockSize)).toEqual([]);
    }
  });

  it('50000 Hz → run_configuration_unsupported naming the rates; 88200 Hz accepted', () => {
    const refused = validate([NOTE, TAIL], { runConfiguration: { sampleRate: 50000, blockSize: 256, channels: 'stereo' } });
    expect(errorsOf(refused)).toEqual(['run_configuration_unsupported /pluginId']);
    const f = findingAt(refused, 'run_configuration_unsupported', '/pluginId');
    expect(f.allowed).toEqual({ values: [44100, 48000, 88200, 96000, 176400, 192000] });
    expect(f.message).toContain('50000');
    const accepted = validate([NOTE, TAIL], { runConfiguration: { sampleRate: 88200, blockSize: 256, channels: 'stereo' } });
    expect(errorsOf(accepted)).toEqual([]);
  });

  const facts = (buses: Partial<PluginFacts['buses']>): PluginFacts => ({
    buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1, ...buses },
  });

  it('plugin_has_no_event_input at the first note-producing action, none without a note', () => {
    const noInput = { pluginFacts: facts({ eventInputs: 0 }) };
    const result = validate([
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.3 }, SETTLE, NOTE,
      { type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' }, TAIL,
    ], noInput);
    expect(errorsOf(result)).toEqual(['plugin_has_no_event_input /segments/0/actions/2']);
    expect(findingAt(result, 'plugin_has_no_event_input', '/segments/0/actions/2').value).toEqual(NOTE);

    expect(errorsOf(validate([{ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.3 }, TAIL], noInput))).toEqual([]);
    expect(errorsOf(validate([NOTE, TAIL], { pluginFacts: facts({}) }))).toEqual([]);
  });

  it('plugin_has_no_audio_output at /pluginId; without pluginFacts both plugin rules are not checked', () => {
    const result = validate([NOTE, TAIL], { pluginFacts: facts({ audioOutputs: [] }) });
    expect(errorsOf(result)).toEqual(['plugin_has_no_audio_output /pluginId']);

    const dry = validate([NOTE, TAIL]);
    expect(errorsOf(dry)).toEqual([]);
    expect(dry.report.conditionsNotChecked).toEqual(
      expect.arrayContaining(['plugin_has_no_audio_output', 'plugin_has_no_event_input']));
  });
});
