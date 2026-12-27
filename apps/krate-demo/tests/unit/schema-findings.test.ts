// Ajv errors to findings (specs/krate-demo-phase7/plan.md PD3, PD4, section 3.9; spec DS3, FR-042; tasks.md T030).
// Every expectation is written by hand: the alias table of DS3, the canonical spellings, the property names and the
// bounds are copied from the spec and contracts/demo-file/demo-file.schema.json, never read from the code under test.
// The demo types are the one list in the code (specs/krate-demo-phase22/spec.md FR-002).

import { describe, expect, it } from 'vitest';

import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { schemaFindings } from '../../src/validator/schema-findings.ts';
import { oneSegmentFile } from '../helpers/demo-files.ts';

const WAIT = { type: 'wait', durationMs: 1000 };
const A0 = '/segments/0/actions/0';

const EIGHT_TYPES = [
  'set_parameter', 'sweep_parameter', 'wait', 'midi', 'load_preset', 'select_page', 'presentation', 'capture_marker',
];

function only(findings: readonly Finding[], ruleId: string): Finding[] {
  return findings.filter((f) => f.ruleId === ruleId);
}

/** A segment without `purpose`, carrying the alias `description` instead (DS3's last row). */
function descriptionFile(): Record<string, unknown> {
  const doc = oneSegmentFile([WAIT], { segment: { description: 'Show the filter.' } });
  const segment = (doc.segments as Record<string, unknown>[])[0] ?? {};
  delete segment.purpose;
  return doc;
}

describe('schemaFindings: a valid file', () => {
  it('a valid one-segment file has no finding and no invalid pointer', () => {
    expect(schemaFindings(oneSegmentFile([WAIT]))).toEqual({ findings: [], invalidPointers: [] });
  });
});

describe('schemaFindings: DS3 aliases (PD3 rules 1 and 2)', () => {
  // [row, the file, the alias's pointer, the value at it (undefined: a missing member), the canonical form(s) the fix
  // hint names]
  const rows: [string, Record<string, unknown>, string, unknown, string[]][] = [
    ['type parameter', oneSegmentFile([{ type: 'parameter', parameterId: 'filter.cutoff', value: 0.5 }, WAIT]),
      `${A0}/type`, 'parameter', ['"type": "set_parameter"']],
    ['type note', oneSegmentFile([{ type: 'note', note: 36, velocity: 100, durationMs: 500 }, WAIT]),
      `${A0}/type`, 'note', ['"type": "midi"', '"action": "play_note"']],
    ['type chord', oneSegmentFile([{ type: 'chord', notes: [36, 40], velocity: 100, durationMs: 500 }, WAIT]),
      `${A0}/type`, 'chord', ['"type": "midi"', '"action": "play_chord"']],
    ['type pattern', oneSegmentFile([{ type: 'pattern', patternId: 'bass.line' }, WAIT]),
      `${A0}/type`, 'pattern', ['"type": "midi"', '"action": "play_pattern"']],
    ['type sequence', oneSegmentFile([{ type: 'sequence', events: [{ timeMs: 0, type: 'noteOn', note: 36 }] }, WAIT]),
      `${A0}/type`, 'sequence', ['"type": "midi"', '"action": "play_events"']],
    ['type hold', oneSegmentFile([{ type: 'hold', durationMs: 1000 }]),
      `${A0}/type`, 'hold', ['"type": "wait"']],
    ['type sweep', oneSegmentFile([{ type: 'sweep', parameterId: 'filter.cutoff', from: 0, to: 1, durationMs: 500, halfCycles: 2 }, WAIT]),
      `${A0}/type`, 'sweep', ['"type": "sweep_parameter"']],
    ['member args', oneSegmentFile([{ type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control', args: { style: 'demo_focus' } }, WAIT]),
      `${A0}/args`, { style: 'demo_focus' }, ['"arguments"']],
    ['segment description', descriptionFile(),
      '/segments/0/description', 'Show the filter.', ['"purpose"']],
    ['midi with events and no action', oneSegmentFile([{ type: 'midi', events: [{ timeMs: 0, type: 'noteOn', note: 36 }] }, WAIT]),
      `${A0}/action`, undefined, ['"action": "play_events"']],
  ];

  it('has the ten rows of DS3', () => {
    expect(rows).toHaveLength(10);
  });

  it.each(rows)('%s: exactly one noncanonical_name, at the alias, naming the canonical form', (_row, doc, path, value, canonical) => {
    const { findings } = schemaFindings(doc);
    const named = only(findings, 'noncanonical_name');
    expect(named).toHaveLength(1);
    const [f] = named;
    expect(f?.path).toBe(path);
    expect(f?.severity).toBe('error');
    if (value === undefined) expect(f !== undefined && 'value' in f).toBe(false);
    else expect(f?.value).toEqual(value);
    for (const text of canonical) expect(f?.fixHint).toContain(text);
    expect(f?.message.length).toBeGreaterThan(0);
    // The alias is the whole mistake: nothing else is reported for it.
    expect(findings).toHaveLength(1);
  });

  it('PD3 rule 3: a segment with description and no purpose gives no required finding', () => {
    const { findings } = schemaFindings(descriptionFile());
    expect(findings.map((f) => `${f.ruleId} ${f.path}`)).toEqual(['noncanonical_name /segments/0/description']);
    expect(findings.some((f) => f.path === '/segments/0/purpose')).toBe(false);
  });

  it('SC-008: a presentation action with args and no elementId gives noncanonical_name and schema_violation at elementId', () => {
    const { findings } = schemaFindings(
      oneSegmentFile([{ type: 'presentation', action: 'highlight', args: { style: 'demo_focus' } }, WAIT]),
    );
    expect(findings.map((f) => `${f.ruleId} ${f.path}`).sort()).toEqual(
      [`noncanonical_name ${A0}/args`, `schema_violation ${A0}/elementId`].sort(),
    );
    const missing = only(findings, 'schema_violation')[0];
    expect(missing !== undefined && 'value' in missing).toBe(false);
    expect(missing?.fixHint).toContain('elementId');
    expect(only(findings, 'noncanonical_name')[0]?.fixHint).toContain('"arguments"');
  });

  it('an unknown action type that is not an alias is schema_violation listing the eight types', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ type: 'bogus' }, WAIT]));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/type`, value: 'bogus' });
    expect(findings[0]?.allowed).toEqual({ values: EIGHT_TYPES });
  });

  it('an action with no type is schema_violation at the missing type, no value, listing the eight types', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ parameterId: 'filter.cutoff', value: 0.5 }, WAIT]));
    expect(findings).toHaveLength(1);
    const [f] = findings;
    expect(f).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/type` });
    expect(f !== undefined && 'value' in f).toBe(false);
    expect(f?.allowed).toEqual({ values: EIGHT_TYPES });
  });

  it('a midi action with an unknown action is schema_violation listing the ten midi actions', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ type: 'midi', action: 'play_x' }, WAIT]));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/action`, value: 'play_x' });
    expect(findings[0]?.allowed).toEqual({
      values: [
        'play_note', 'play_chord', 'play_events', 'play_pattern', 'pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch',
        'control_change', 'program_change',
      ],
    });
  });

  it('a presentation action with a non-string action is schema_violation listing the twelve actions', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ type: 'presentation', action: 3 }, WAIT]));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/action`, value: 3 });
    expect(findings[0]?.allowed).toEqual({
      values: [
        'select', 'open', 'close', 'expand', 'collapse', 'highlight', 'clear_highlight', 'show_tooltip', 'hide_tooltip',
        'scroll_to', 'clear_all_highlights', 'reset_presentation_state',
      ],
    });
  });
});

describe('schemaFindings: other keywords (PD3 rules 2 to 4, PD4)', () => {
  it('an unknown member is schema_violation at the member, with its value and the object\'s property names', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ type: 'wait', durationMs: 1000, extra: 7 }]));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/extra`, value: 7 });
    expect(findings[0]?.allowed).toEqual({ values: ['type', 'durationMs', 'untilNarrationEnds'] });
  });

  it('a missing member is schema_violation at the member with no value (PD4) and a fix hint naming it', () => {
    const doc = oneSegmentFile([WAIT]);
    delete doc.schemaVersion;
    const { findings } = schemaFindings(doc);
    expect(findings).toHaveLength(1);
    const [f] = findings;
    expect(f).toMatchObject({ ruleId: 'schema_violation', path: '/schemaVersion' });
    expect(f !== undefined && 'value' in f).toBe(false);
    expect(f?.fixHint).toContain('schemaVersion');
  });

  it('enum gives allowed.values', () => {
    const { findings } = schemaFindings(oneSegmentFile([WAIT], { top: { demoType: 'long_tour' } }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '/demoType', value: 'long_tour' });
    expect(findings[0]?.allowed).toEqual({ values: DEMO_TYPES });
  });

  it('const gives allowed.values of the one value', () => {
    const { findings } = schemaFindings(oneSegmentFile([WAIT], { top: { schemaVersion: '1' } }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '/schemaVersion', value: '1' });
    expect(findings[0]?.allowed).toEqual({ values: [1] });
  });

  it('minItems gives the item range', () => {
    const { findings } = schemaFindings(oneSegmentFile([], { targetDurationMs: 1000 }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '/segments/0/actions', value: [] });
    expect(findings[0]?.allowed).toEqual({ min: 1, max: 512 });
  });

  it('maxLength gives the length range', () => {
    const title = 'x'.repeat(129);
    const { findings } = schemaFindings(oneSegmentFile([WAIT], { top: { title } }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '/title', value: title });
    expect(findings[0]?.allowed).toEqual({ min: 1, max: 128 });
  });

  it('pattern gives a description naming the grammar', () => {
    const { findings } = schemaFindings(oneSegmentFile([WAIT], { segment: { id: 'Intro Part' } }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '/segments/0/id', value: 'Intro Part' });
    const allowed = findings[0]?.allowed as { description?: string } | undefined;
    expect(allowed?.description).toContain('demo ID');
    expect(allowed?.description).not.toContain('^[a-z]');
  });

  it('a bare string reference is a type finding whose fix hint names both reference forms', () => {
    const { findings } = schemaFindings(oneSegmentFile([WAIT], { segment: { documentationReferences: ['filter.cutoff'] } }));
    expect(findings).toHaveLength(1);
    const [f] = findings;
    expect(f).toMatchObject({
      ruleId: 'schema_violation', path: '/segments/0/documentationReferences/0', value: 'filter.cutoff',
    });
    expect(f?.allowed).toHaveProperty('description');
    expect(f?.fixHint).toContain('{ "catalog": ');
    expect(f?.fixHint).toContain('{ "manual": ');
  });

  it('a wrong type gives a description of the type', () => {
    const { findings } = schemaFindings(oneSegmentFile([{ type: 'wait', durationMs: 'long' }], { targetDurationMs: 1000 }));
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: `${A0}/durationMs`, value: 'long' });
    expect((findings[0]?.allowed as { description?: string } | undefined)?.description).toContain('integer');
  });

  it('a root that is not an object is one schema_violation at the root pointer', () => {
    const { findings, invalidPointers } = schemaFindings('not a demo file');
    expect(findings).toHaveLength(1);
    expect(findings[0]).toMatchObject({ ruleId: 'schema_violation', path: '', value: 'not a demo file' });
    expect(invalidPointers).toEqual(['']);
  });

  it('FR-042: every finding has ruleId, path, allowed, a non-empty fixHint and a message', () => {
    const doc = oneSegmentFile([{ type: 'wait', durationMs: 'long', extra: 1 }, { type: 'bogus' }], {
      targetDurationMs: 1000, top: { title: '', demoType: 'x' },
    });
    const { findings } = schemaFindings(doc);
    expect(findings.length).toBeGreaterThanOrEqual(4);
    for (const f of findings) {
      expect(f.ruleId).toBe('schema_violation');
      expect(typeof f.path).toBe('string');
      expect(f.allowed).toBeTypeOf('object');
      expect(f.fixHint.length).toBeGreaterThan(0);
      expect(f.message.length).toBeGreaterThan(0);
    }
  });
});

describe('schemaFindings: invalidPointers', () => {
  it('lists every finding\'s path, each once', () => {
    const doc = oneSegmentFile(
      [{ type: 'parameter', parameterId: 'filter.cutoff', value: 0.5 }, { type: 'wait', durationMs: 1000, extra: 1 }],
      { top: { demoType: 'x', title: '' } },
    );
    const { findings, invalidPointers } = schemaFindings(doc);
    expect(findings.length).toBeGreaterThanOrEqual(4);
    expect([...invalidPointers].sort()).toEqual([...new Set(findings.map((f) => f.path))].sort());
    expect(new Set(invalidPointers).size).toBe(invalidPointers.length);
  });

  it('is deterministic: two calls deep-equal', () => {
    const doc = oneSegmentFile([{ type: 'bogus' }, { type: 'wait', durationMs: 1000, extra: 1 }]);
    expect(schemaFindings(doc)).toEqual(schemaFindings(doc));
  });
});
