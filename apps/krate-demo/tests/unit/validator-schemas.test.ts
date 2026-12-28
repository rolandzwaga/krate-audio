// Plan 3.5, PD2, PD3 (the Ajv options) and R1: the validator's schema loader over the demo-file, validation-report and
// get-presentation-schema contracts (specs/krate-demo-phase7/tasks.md T020).
// Expected values never come from the code under test: the inputs are the contract fixtures and the example files, and
// the discriminator tag values are written out here.

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import {
  demoFileErrors,
  discriminatorValues,
  validatePresentationCapabilitiesShape,
  validatePresentationSchemaShape,
  validateReportShape,
} from '../../src/validator/schemas.ts';
import { oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';

const VALID_DIR = new URL('../../contracts/demo-file/fixtures/valid/', import.meta.url);

function contractJson(rel: string): unknown {
  return JSON.parse(fs.readFileSync(new URL(`../../contracts/${rel}`, import.meta.url), 'utf8'));
}

const validFixtures = fs
  .readdirSync(VALID_DIR)
  .filter((name) => name.endsWith('.json'))
  .sort();

describe('demoFileErrors', () => {
  it('has valid fixtures to check', () => {
    expect(validFixtures.length).toBeGreaterThan(0);
  });

  it.each(validFixtures)('valid fixture %s has no error', (name) => {
    expect(demoFileErrors(contractJson(`demo-file/fixtures/valid/${name}`))).toEqual([]);
  });

  it('PD2: a set_parameter with a string value gives exactly one error, keyword type (one branch evaluated)', () => {
    const errors = demoFileErrors(oneSegmentFile([{ type: 'set_parameter', parameterId: 'filter.cutoff', value: 'loud' }]));
    expect(errors).toHaveLength(1);
    expect(errors[0]?.keyword).toBe('type');
    expect(errors[0]?.instancePath).toBe('/segments/0/actions/0/value');
  });

  it('a midi action with events and no action gives one discriminator error with params.error tag', () => {
    const errors = demoFileErrors(oneSegmentFile([{ type: 'midi', events: [] }]));
    expect(errors).toHaveLength(1);
    const [error] = errors;
    expect(error?.keyword).toBe('discriminator');
    expect(error?.instancePath).toBe('/segments/0/actions/0');
    expect((error?.params as { error?: unknown } | undefined)?.error).toBe('tag');
  });

  it('PD3 verbose: each error carries parentSchema and data', () => {
    const errors = demoFileErrors(
      oneSegmentFile([
        { type: 'set_parameter', parameterId: 'filter.cutoff', value: 'loud' },
        { type: 'midi', events: [] },
        { type: 'wait', durationMs: 100, extra: 1 },
      ]),
    );
    expect(errors.length).toBeGreaterThanOrEqual(3);
    for (const error of errors) {
      expect(error.parentSchema, `${error.keyword} ${error.instancePath}`).toBeTypeOf('object');
      expect('data' in error, `${error.keyword} ${error.instancePath}`).toBe(true);
    }
    const typeError = errors.find((e) => e.keyword === 'type');
    expect(typeError?.data).toBe('loud');
  });

  it('a non-object value is refused, not thrown', () => {
    expect(demoFileErrors('not a demo file').length).toBeGreaterThan(0);
    expect(demoFileErrors(null).length).toBeGreaterThan(0);
  });

  it('two calls do not share an error array', () => {
    const first = demoFileErrors(oneSegmentFile([{ type: 'wait', durationMs: 'x' }]));
    const second = demoFileErrors(oneSegmentFile([{ type: 'wait', durationMs: 100 }]));
    expect(second).toEqual([]);
    expect(first).toHaveLength(1);
  });
});

describe('validateReportShape', () => {
  it('the valid report fixture has no issue', () => {
    expect(validateReportShape(contractJson('validation-report/fixtures/valid/report.json'))).toEqual([]);
  });

  it.each(['valid/report', 'valid/presentation-schema', 'invalid/presentation-schema-fourth-member',
    'invalid/review-severity-in-findings'])('the report fixture %s states the longest run and target', (name) => {
    const { limits } = contractJson(`validation-report/fixtures/${name}.json`) as { limits: Record<string, unknown> };
    expect(limits).toMatchObject({ targetDurationMsMax: 7_680_000, runDurationMsMax: 7_680_000 });
  });

  it('{} has issues, each with keyword, instance path and message', () => {
    const issues = validateReportShape({});
    expect(issues.length).toBeGreaterThan(0);
    expect(issues.every((i) => i.keyword === 'required' && i.instancePath === '' && i.message.length > 0)).toBe(true);
  });
});

describe('validatePresentationSchemaShape', () => {
  it('example/presentation-schema.json has no issue', () => {
    expect(validatePresentationSchemaShape(readFixtureJson('example/presentation-schema.json'))).toEqual([]);
  });

  it('example/presentation-schema-malformed.json (no elements) has issues', () => {
    expect(validatePresentationSchemaShape(readFixtureJson('example/presentation-schema-malformed.json')).length).toBeGreaterThan(0);
  });
});

describe('validatePresentationCapabilitiesShape', () => {
  it('example/presentation/capabilities.json has no issue; without maxHighlights it has', () => {
    const capabilities = readFixtureJson('example/presentation/capabilities.json') as Record<string, unknown>;
    expect(validatePresentationCapabilitiesShape(capabilities)).toEqual([]);
    const without = { ...capabilities };
    delete without.maxHighlights;
    expect(validatePresentationCapabilitiesShape(without).length).toBeGreaterThan(0);
  });
});

describe('discriminatorValues', () => {
  it('maps the action discriminator and the two nested ones to their tag values', () => {
    const values = discriminatorValues();
    expect([...values.keys()].sort()).toEqual(
      ['#/$defs/action/discriminator', '#/$defs/midi/discriminator', '#/$defs/presentation/discriminator'].sort(),
    );
    expect(values.get('#/$defs/action/discriminator')).toEqual([
      'set_parameter',
      'sweep_parameter',
      'wait',
      'midi',
      'load_preset',
      'select_page',
      'presentation',
      'capture_marker',
    ]);
    expect(values.get('#/$defs/midi/discriminator')).toEqual([
      'play_note', 'play_chord', 'play_events', 'play_pattern',
      'pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch', 'control_change', 'program_change',
    ]);
    expect(values.get('#/$defs/presentation/discriminator')).toEqual([
      'select',
      'open',
      'close',
      'expand',
      'collapse',
      'highlight',
      'clear_highlight',
      'show_tooltip',
      'hide_tooltip',
      'scroll_to',
      'clear_all_highlights',
      'reset_presentation_state',
    ]);
  });

  it('returns the same map on every call', () => {
    expect(discriminatorValues()).toBe(discriminatorValues());
  });
});
