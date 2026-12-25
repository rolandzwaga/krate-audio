// The presentation schema and the capabilities through the gate (specs/krate-demo-phase12/plan.md section 3.8 "Context and
// report"; tasks.md T034; FR-029): what a ValidatedDemo holds, what the report names, and which capabilities refuse the
// intake.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import { validateReportShape } from '../../src/validator/schemas.ts';
import {
  demoBytes, exampleContext, oneSegmentFile, presentationContext, readFixtureJson,
} from '../helpers/demo-files.ts';

const NOTE = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 };
const TAIL = { type: 'wait', durationMs: 3000 };
const PLAIN = oneSegmentFile([NOTE, TAIL]);
const SETTLE = { type: 'wait', durationMs: 300 };
const WITH_SELECT = oneSegmentFile([
  { type: 'presentation', action: 'select', elementId: 'page.filter' }, SETTLE, NOTE, TAIL,
]);

const SCHEMA = readFixtureJson('example/presentation/schema.json') as Record<string, unknown>;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as Record<string, unknown>;

function validate(doc: unknown, context: ValidationContext): ValidationResult {
  return validateDemo(demoBytes(doc), context);
}

describe('ValidatedDemo.presentation', () => {
  it('holds the schema, the highlight limit and the capabilities', () => {
    const { validated } = validate(WITH_SELECT, presentationContext());
    expect(validated?.presentation).toEqual({
      schema: SCHEMA, maxHighlights: 2, capabilities: CAPABILITIES.capabilities,
    });
    expect(validated?.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
  });

  it('takes the capabilities from the capabilities document, not from the schema', () => {
    const { validated } = validate(PLAIN, presentationContext({
      presentationCapabilities: { ...CAPABILITIES, capabilities: ['tab_selection'], maxHighlights: 7 },
    }));
    expect(validated?.presentation?.capabilities).toEqual(['tab_selection']);
    expect(validated?.presentation?.maxHighlights).toBe(7);
  });

  it('has the limit null and the schema\'s own capabilities when no capabilities are given', () => {
    const { validated } = validate(WITH_SELECT, exampleContext({ presentationSchema: SCHEMA }));
    expect(validated?.presentation).toEqual({
      schema: SCHEMA, maxHighlights: null, capabilities: SCHEMA.capabilities,
    });
  });

  it('is undefined without a schema, capabilities or not', () => {
    for (const context of [exampleContext(), exampleContext({ presentationCapabilities: CAPABILITIES })]) {
      const { validated } = validate(PLAIN, context);
      expect(validated).toBeDefined();
      expect(validated?.presentation).toBeUndefined();
      expect(validated?.presentationSchema).toBeUndefined();
    }
  });

  it('is a frozen copy that does not follow the caller', () => {
    const schema = structuredClone(SCHEMA);
    const capabilities = structuredClone(CAPABILITIES);
    const { validated } = validate(PLAIN, exampleContext({
      presentationSchema: schema, presentationCapabilities: capabilities,
    }));
    schema.elements = [];
    (capabilities.capabilities as string[]).length = 0;
    expect(validated?.presentation?.schema).toEqual(SCHEMA);
    expect(validated?.presentation?.capabilities).toEqual(CAPABILITIES.capabilities);
    expect(Object.isFrozen(validated?.presentation)).toBe(true);
    expect(Object.isFrozen(validated?.presentation?.schema.elements[0])).toBe(true);
    expect(Object.isFrozen(validated?.presentation?.capabilities)).toBe(true);
  });
});

describe('capabilities that refuse the intake', () => {
  it('of another plugin: the presentation action is refused with both names, and nothing is bound', () => {
    const context = presentationContext({ presentationCapabilities: { ...CAPABILITIES, pluginId: 'other_synth' } });
    const refused = validate(WITH_SELECT, context);
    expect(refused.validated).toBeUndefined();
    const errors = refused.report.findings.filter((f) => f.severity === 'error');
    expect(errors.map((f) => `${f.ruleId} ${f.path}`)).toEqual(['presentation_unavailable /segments/0/actions/0/action']);
    expect(errors[0]?.message).toContain('other_synth');
    expect(errors[0]?.message).toContain('example_synth');
    expect(Object.hasOwn(refused.report, 'presentationSchema')).toBe(false);

    const plain = validate(PLAIN, context);
    expect(plain.validated).toBeDefined();
    expect(plain.validated?.presentation).toBeUndefined();
    expect(plain.validated?.presentationSchema).toBeUndefined();
  });
});

describe('FR-029 the report names the schema it was checked against', () => {
  it('with an accepted schema: presentationSchema with exactly the three members', () => {
    const { report } = validate(WITH_SELECT, presentationContext({
      presentationSchema: { ...SCHEMA, schemaRevision: 3, schemaGeneration: 2 },
    }));
    expect(report.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 3, schemaGeneration: 2 });
    expect(validateReportShape(report)).toEqual([]);
  });

  it('a file that fails keeps the member: the schema was what it was checked against', () => {
    const { report } = validate(oneSegmentFile([
      { type: 'presentation', action: 'highlight', elementId: 'filter.no_such_control' }, NOTE, TAIL,
    ]), presentationContext());
    expect(report.valid).toBe(false);
    expect(report.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
  });

  it('without a schema, and with a refused one: no such member', () => {
    const refusedSchema = readFixtureJson('example/presentation-schema-other-plugin.json');
    for (const context of [exampleContext(), exampleContext({ presentationSchema: refusedSchema })]) {
      const { report } = validate(PLAIN, context);
      expect(Object.hasOwn(report, 'presentationSchema')).toBe(false);
      expect(validateReportShape(report)).toEqual([]);
    }
  });
});
