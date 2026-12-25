// The gate's intake and issuance (specs/krate-demo-phase7/plan.md section 3.14, PD19; spec FR-020, FR-021, FR-029,
// FR-050, FR-055, SC-007; tasks.md T040 and correction 7): the bytes, the encoding, the version check alone, the
// conditions not checked, the issued ValidatedDemo and the presentation schema intake. Every byte sequence is built here.

import { describe, expect, it } from 'vitest';

import { sha256Hex } from '../../src/project/hash.ts';
import { isIssued, validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import type { PluginFacts, RunConfiguration } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { presentationIntake } from '../../src/validator/presentation-intake.ts';
import { demoBytes, exampleContext, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';

/** A file valid under the full validator: a note, its release inside the segment, one narration entry. */
const VALID = oneSegmentFile([
  { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 },
  { type: 'wait', durationMs: 3000 },
]);

const FACTS_BUSES: PluginFacts['buses'] = {
  audioInputs: [],
  audioOutputs: [{ name: 'Main', channels: 2 }],
  eventInputs: 1,
};

function errorsOf(result: ValidationResult): readonly string[] {
  return result.report.findings.filter((f) => f.severity === 'error').map((f) => `${f.ruleId} ${f.path}`);
}

function concat(...parts: readonly Uint8Array[]): Uint8Array {
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) {
    out.set(p, at);
    at += p.length;
  }
  return out;
}

/** The bytes of `doc` (demoBytes' text) padded with spaces before the final newline to exactly `size` bytes. */
function paddedTo(doc: unknown, size: number): Uint8Array {
  const text = JSON.stringify(doc, null, 2);
  const base = new TextEncoder().encode(text).length + 1;
  return new TextEncoder().encode(`${text}${' '.repeat(size - base)}\n`);
}

describe('the bytes and the encoding (FR-021 steps 1 and 2)', () => {
  it('encoding', () => {
    const bom = concat(new Uint8Array([0xef, 0xbb, 0xbf]), demoBytes(VALID));
    const withBom = validateDemo(bom, exampleContext());
    expect(errorsOf(withBom)).toEqual([]);
    expect(withBom.report.valid).toBe(true);
    expect(withBom.report.demoFile).toEqual({ sha256: sha256Hex(bom), bytes: bom.length });

    const text = `${JSON.stringify(VALID, null, 2)}\n`;
    const utf16 = concat(new Uint8Array([0xff, 0xfe]), new Uint8Array(Buffer.from(text, 'utf16le')));
    const refused = validateDemo(utf16, exampleContext());
    expect(refused.report.findings).toHaveLength(1);
    const [f] = refused.report.findings;
    expect(f?.ruleId).toBe('not_json');
    expect(f?.path).toBe('');
    expect(f?.message).toMatch(/the file is not valid UTF-8/i);
    expect(f?.fixHint).toContain('UTF-8');
    expect(f?.fixHint).toContain('UTF-16');
    expect(refused.report.valid).toBe(false);
    expect(refused.report.outline).toEqual([]);
    expect(refused.validated).toBeUndefined();
  });

  it('a JSON syntax error', () => {
    const text = '{ "schemaVersion": 1, "pluginId": ';
    let parserMessage = '';
    try {
      JSON.parse(text);
    } catch (e) {
      parserMessage = (e as Error).message;
    }
    expect(parserMessage).not.toBe('');
    const result = validateDemo(new TextEncoder().encode(text), exampleContext());
    expect(result.report.findings).toHaveLength(1);
    const [f] = result.report.findings;
    expect(f?.ruleId).toBe('not_json');
    expect(f?.path).toBe('');
    expect(f?.message).toContain(parserMessage);
    expect(f?.fixHint).toMatch(/fix the JSON syntax at the position named/i);
    expect(result.validated).toBeUndefined();
  });

  it('file_too_large at exactly 1048577 bytes, none at 1048576', () => {
    const over = paddedTo(VALID, LIMITS.fileBytesMax + 1);
    expect(over.length).toBe(1048577);
    const refused = validateDemo(over, exampleContext());
    expect(refused.report.findings.map((f) => `${f.ruleId} ${f.path}`)).toEqual(['file_too_large ']);
    expect(refused.report.findings[0]?.message).toContain('1048577');
    expect(refused.report.findings[0]?.message).toContain('1048576');
    expect(refused.report.demoFile).toEqual({ sha256: sha256Hex(over), bytes: 1048577 });
    expect(refused.validated).toBeUndefined();

    const at = paddedTo(VALID, LIMITS.fileBytesMax);
    expect(at.length).toBe(1048576);
    const accepted = validateDemo(at, exampleContext());
    expect(accepted.report.findings.filter((f) => f.ruleId === 'file_too_large')).toEqual([]);
    expect(errorsOf(accepted)).toEqual([]);
    expect(accepted.validated).toBeDefined();
  });
});

describe('the version alone (FR-021 step 3)', () => {
  it('SC-007 versions', () => {
    const broken = [
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 'high' }, // a schema error
      { type: 'set_parameter', parameterId: 'no.such_parameter', value: 0.5 }, // an unknown parameter
      { type: 'wait', durationMs: 3000 },
    ];
    const two = validateDemo(demoBytes(oneSegmentFile(broken, { top: { schemaVersion: 2 } })), exampleContext());
    expect(two.report.findings).toHaveLength(1);
    expect(two.report.findings[0]?.ruleId).toBe('schema_version_unsupported');
    expect(two.report.findings[0]?.path).toBe('/schemaVersion');
    expect(two.report.findings[0]?.value).toBe(2);
    expect(two.report.findings[0]?.message).toContain('is 2');
    expect(two.report.findings[0]?.message).toContain('schemaVersion 1');
    expect(two.report.outline).toEqual([]);
    expect(two.report.reviewItems).toEqual([]);
    expect(two.report.valid).toBe(false);
    expect(two.validated).toBeUndefined();

    const text = validateDemo(demoBytes(oneSegmentFile(broken, { top: { schemaVersion: '1' } })), exampleContext());
    expect(text.report.findings).toHaveLength(1);
    expect(text.report.findings[0]?.ruleId).toBe('schema_version_unsupported');
    expect(text.report.findings[0]?.value).toBe('1');
    expect(text.report.findings[0]?.message).toContain('is "1"');
    expect(text.report.findings[0]?.message).toContain('schemaVersion 1');
    expect(text.report.outline).toEqual([]);

    const absentDoc: Record<string, unknown> = { ...VALID };
    delete absentDoc.schemaVersion;
    const absent = validateDemo(demoBytes(absentDoc), exampleContext());
    expect(absent.report.findings.some((f) => f.ruleId === 'schema_violation' && f.path === '/schemaVersion')).toBe(true);
    expect(absent.report.findings.some((f) => f.ruleId === 'schema_version_unsupported')).toBe(false);
    expect(absent.validated).toBeUndefined();
  });
});

describe('FR-029 the conditions not checked', () => {
  it('conditionsNotChecked', () => {
    const bytes = demoBytes(VALID);
    expect(validateDemo(bytes, exampleContext()).report.conditionsNotChecked).toEqual([
      'plugin_has_no_audio_output', 'plugin_has_no_event_input', 'release_tail',
    ]);
    const withTail = validateDemo(bytes, exampleContext({ pluginFacts: { buses: FACTS_BUSES, tailSamples: '48000' } }));
    expect(withTail.report.conditionsNotChecked).toEqual([]);
    expect(withTail.validated).toBeDefined();
    const noTail = validateDemo(bytes, exampleContext({ pluginFacts: { buses: FACTS_BUSES } }));
    expect(noTail.report.conditionsNotChecked).toEqual(['release_tail']);
  });
});

describe('DS17 issuance (FR-050, FR-055)', () => {
  it('issuance', () => {
    const bytes = demoBytes(VALID);
    const context = exampleContext();
    const result = validateDemo(bytes, context);
    expect(result.report.valid).toBe(true);
    const validated = result.validated;
    if (validated === undefined) throw new Error('a valid file issues a ValidatedDemo');
    expect(isIssued(validated)).toBe(true);
    expect(isIssued({ ...validated })).toBe(false);
    expect(isIssued(undefined)).toBe(false);
    expect(isIssued(null)).toBe(false);
    expect(isIssued('validated')).toBe(false);

    expect(validated.demoSha256).toBe(sha256Hex(bytes));
    expect(validated.snapshotSha256).toBe(context.snapshotSha256);
    expect(validated.document).toEqual(VALID);
    expect(validated.snapshot).toEqual(JSON.parse(JSON.stringify(context.snapshot)));
    expect(validated.runConfiguration).toEqual({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });
    expect(validated.pluginFacts).toBeUndefined();
    expect(validated.presentationSchema).toBeUndefined();

    expect(Object.isFrozen(validated)).toBe(true);
    expect(Object.isFrozen(validated.document)).toBe(true);
    expect(Object.isFrozen(validated.document.segments[0])).toBe(true);
    expect(Object.isFrozen(validated.snapshot)).toBe(true);
    expect(Object.isFrozen(validated.snapshot.authoring.parameters)).toBe(true);
    expect(Object.isFrozen(validated.runConfiguration)).toBe(true);

    const invalid = validateDemo(
      demoBytes(oneSegmentFile([{ type: 'set_parameter', parameterId: 'filter.cutoff', value: 'high' }, { type: 'wait', durationMs: 3000 }])),
      exampleContext(),
    );
    expect(invalid.report.valid).toBe(false);
    expect(invalid.validated).toBeUndefined();
  });

  it('the bound copies do not follow the caller', () => {
    const rc: { sampleRate: number; blockSize: number; channels: RunConfiguration['channels'] } = {
      sampleRate: 48000, blockSize: 256, channels: 'stereo',
    };
    const facts: { buses: PluginFacts['buses']; tailSamples?: string } = {
      buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 },
      tailSamples: '48000',
    };
    const context = exampleContext({ runConfiguration: rc, pluginFacts: facts });
    const snapshot = context.snapshot as { plugin: { id: string } };
    const validated = validateDemo(demoBytes(VALID), context).validated;
    if (validated === undefined) throw new Error('a valid file issues a ValidatedDemo');
    expect(Object.isFrozen(validated.pluginFacts)).toBe(true);
    expect(Object.isFrozen(validated.pluginFacts?.buses.audioOutputs)).toBe(true);

    rc.sampleRate = 50000;
    facts.tailSamples = '480000';
    snapshot.plugin.id = 'changed_synth';
    expect(validated.runConfiguration.sampleRate).toBe(48000);
    expect(validated.pluginFacts?.tailSamples).toBe('48000');
    expect(validated.snapshot.plugin.id).toBe('example_synth');
    expect(isIssued(validated)).toBe(true);
  });
});

describe('PD19 the presentation schema intake', () => {
  const schemaOf = (name: string): unknown => readFixtureJson(`example/${name}`);

  it('PD19 intake', () => {
    const good = schemaOf('presentation-schema.json');
    expect(presentationIntake(good, 'example_synth')).toEqual({
      status: 'accepted',
      identity: { pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 },
      schema: good,
      maxHighlights: null,
      capabilities: (good as { capabilities: unknown }).capabilities,
    });

    const major2 = presentationIntake(schemaOf('presentation-schema-major2.json'), 'example_synth');
    expect(major2.status).toBe('refused');
    expect(major2.status === 'refused' ? major2.reason : '').toMatch(/\b2\b/);

    const malformed = presentationIntake(schemaOf('presentation-schema-malformed.json'), 'example_synth');
    expect(malformed.status).toBe('refused');
    expect(malformed.status === 'refused' ? malformed.reason : '').toContain('elements');

    const other = presentationIntake(schemaOf('presentation-schema-other-plugin.json'), 'example_synth');
    expect(other.status).toBe('refused');
    const reason = other.status === 'refused' ? other.reason : '';
    expect(reason).toContain('other_synth');
    expect(reason).toContain('example_synth');

    expect(presentationIntake(undefined, 'example_synth')).toEqual({ status: 'absent' });

    // A shape-valid error response (common.schema.json errorResponseV1) is refused naming its code.
    const errorResponse = { apiVersion: { major: 1, minor: 0 }, error: { code: 'editor_unavailable', message: 'editor closed' } };
    const refusedError = presentationIntake(errorResponse, 'example_synth');
    expect(refusedError.status).toBe('refused');
    expect(refusedError.status === 'refused' ? refusedError.reason : '').toContain('editor_unavailable');

    const validated = validateDemo(demoBytes(VALID), exampleContext({ presentationSchema: good })).validated;
    expect(validated?.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
    expect(Object.isFrozen(validated?.presentationSchema)).toBe(true);
  });

  it('krate-demo-phase12: the capabilities document gives the limit and the capabilities, or refuses', () => {
    const schema = schemaOf('presentation/schema.json');
    const capabilities = schemaOf('presentation/capabilities.json') as Record<string, unknown>;
    const intake = (value: unknown): ReturnType<typeof presentationIntake> =>
      presentationIntake(schema, 'example_synth', value);
    const reasonOf = (value: unknown): string => {
      const result = intake(value);
      return result.status === 'refused' ? result.reason : `not refused: ${result.status}`;
    };

    expect(intake(capabilities)).toEqual({
      status: 'accepted',
      identity: { pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 },
      schema,
      maxHighlights: 2,
      capabilities: capabilities.capabilities,
    });
    expect(presentationIntake(undefined, 'example_synth', capabilities)).toEqual({ status: 'absent' });

    const other = reasonOf({ ...capabilities, pluginId: 'other_synth' });
    expect(other).toContain('capabilities');
    expect(other).toContain('other_synth');
    expect(other).toContain('example_synth');
    expect(reasonOf({ ...capabilities, apiVersion: { major: 2, minor: 0 } })).toMatch(/capabilities.*\b2\b/);
    expect(reasonOf({ ...capabilities, maxHighlights: 0 })).toMatch(/capabilities.*maxHighlights/);
    expect(reasonOf({ apiVersion: { major: 1, minor: 0 }, error: { code: 'editor_unavailable', message: 'editor closed' } }))
      .toMatch(/capabilities.*editor_unavailable/);
  });
});
