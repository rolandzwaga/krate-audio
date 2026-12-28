// SC-008's printed shapes, DS3's aliases and R9's maximal file through the whole validator (specs/krate-demo-phase7/
// tasks.md T063; spec SC-008, DS2, DS3; plan PD3, section 7.2, R9). Every expectation is written by hand from the spec's
// SC-008 table and DS3's alias table (plan PD3), never read from the code under test.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { demoBytes, exampleContext, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';

const A0 = '/segments/0/actions/0';
const wait = (durationMs: number): Record<string, unknown> => ({ type: 'wait', durationMs });

/** SC-008's "fixture presentation schema" (plan 3.19): `main.filter_tab` and `filter.cutoff_control`. */
const FIXTURE_PRESENTATION = (): Partial<ValidationContext> => ({
  presentationSchema: readFixtureJson('example/presentation-schema.json'),
});

function validate(doc: unknown, overrides?: Partial<ValidationContext>): ValidationResult {
  return validateDemo(demoBytes(doc), exampleContext(overrides));
}

/** The distinct rule IDs of the errors and warnings, in ordinal order. */
function ruleSet(result: ValidationResult): string[] {
  return [...new Set(result.report.findings.map((f) => f.ruleId))].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
}

const SELECT = { type: 'presentation', action: 'select', elementId: 'main.filter_tab' };
const HIGHLIGHT = {
  type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' },
};
const CLEAR_HIGHLIGHT = { type: 'presentation', action: 'clear_highlight', elementId: 'filter.cutoff_control' };

interface ShapeRow {
  readonly source: string;
  readonly shape: string;
  /** The printed shape with its values filled in; the presentation-default row holds the three actions above. */
  readonly actions: readonly Record<string, unknown>[];
  /** The trailing `wait`: long enough for every effect, and at least DS15's segment minimum. */
  readonly trailingWaitMs: number;
  readonly context?: () => Partial<ValidationContext>;
  readonly verdict: 'accepted' | 'refused';
  /** The full expected rule set, errors and warnings, in ordinal order. */
  readonly rules: readonly string[];
  /** Refused rows: per refusing rule, a text its fix hint must contain (the canonical form). */
  readonly hints?: readonly { readonly ruleId: string; readonly path: string; readonly contains: string }[];
}

// SC-008's 13 rows, in the spec's table order.
const SHAPES: readonly ShapeRow[] = [
  {
    source: 'plan :614-619', shape: 'set_parameter with rampDurationMs',
    actions: [{ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.75, rampDurationMs: 500 }],
    trailingWaitMs: 1000, verdict: 'accepted', rules: ['change_not_heard'],
  },
  {
    source: 'plan :620-623', shape: 'wait',
    actions: [wait(1000)], trailingWaitMs: 1000, verdict: 'accepted', rules: [],
  },
  {
    source: 'plan :624-627', shape: 'midi with events, no action',
    actions: [{
      type: 'midi',
      events: [{ timeMs: 0, type: 'noteOn', note: 60, velocity: 100 }, { timeMs: 500, type: 'noteOff', note: 60 }],
    }],
    trailingWaitMs: 3000, verdict: 'refused', rules: ['noncanonical_name'],
    hints: [{ ruleId: 'noncanonical_name', path: `${A0}/action`, contains: '"action": "play_events"' }],
  },
  {
    source: 'plan :628-631', shape: 'load_preset',
    actions: [{ type: 'load_preset', presetId: 'preset.bass.round' }],
    trailingWaitMs: 1000, verdict: 'accepted', rules: [],
  },
  {
    source: 'plan :632-635', shape: 'select_page',
    actions: [{ type: 'select_page', pageId: 'page.filter' }],
    trailingWaitMs: 1000, verdict: 'accepted', rules: ['presentation_unavailable'],
  },
  {
    source: 'plan :636-640', shape: 'presentation with action and args, no elementId',
    actions: [{ type: 'presentation', action: 'highlight', args: { style: 'demo_focus' } }],
    trailingWaitMs: 1000, verdict: 'refused', rules: ['noncanonical_name', 'schema_violation'],
    hints: [
      { ruleId: 'noncanonical_name', path: `${A0}/args`, contains: '"arguments"' },
      { ruleId: 'schema_violation', path: `${A0}/elementId`, contains: 'elementId' },
    ],
  },
  {
    source: 'plan :641-644', shape: 'capture_marker',
    actions: [{ type: 'capture_marker', marker: 'filter_open' }],
    trailingWaitMs: 1000, verdict: 'accepted', rules: [],
  },
  {
    source: 'add. :1741-1745', shape: 'presentation select main.filter_tab',
    actions: [SELECT], trailingWaitMs: 1000, context: FIXTURE_PRESENTATION, verdict: 'accepted', rules: [],
  },
  {
    source: 'add. :1746-1753', shape: 'presentation highlight filter.cutoff_control, style demo_focus',
    actions: [HIGHLIGHT], trailingWaitMs: 1000, context: FIXTURE_PRESENTATION, verdict: 'accepted', rules: [],
  },
  {
    source: 'add. :1754-1758', shape: '"type": "parameter"',
    actions: [{ type: 'parameter', parameterId: 'filter.cutoff', value: 0.75 }],
    trailingWaitMs: 1000, verdict: 'refused', rules: ['noncanonical_name'],
    hints: [{ ruleId: 'noncanonical_name', path: `${A0}/type`, contains: '"type": "set_parameter"' }],
  },
  {
    source: 'add. :1759-1765', shape: 'midi play_note 36, 100, 3000 ms',
    actions: [{ type: 'midi', action: 'play_note', note: 36, velocity: 100, durationMs: 3000 }],
    // The note-off at 3000 ms plus DS15's release allowance.
    trailingWaitMs: 3000 + LIMITS.releaseAllowanceMs, verdict: 'accepted', rules: [],
  },
  {
    source: 'add. :1766-1770', shape: 'presentation clear_highlight filter.cutoff_control',
    actions: [CLEAR_HIGHLIGHT], trailingWaitMs: 1000, context: FIXTURE_PRESENTATION, verdict: 'accepted', rules: [],
  },
  {
    source: 'add. :1741-1753, :1766-1770', shape: 'the three presentation actions, no presentation schema',
    actions: [SELECT, HIGHLIGHT, CLEAR_HIGHLIGHT], trailingWaitMs: 1000, verdict: 'accepted',
    rules: ['presentation_unavailable'],
  },
];

describe('SC-008 every printed shape', () => {
  it('lists the 13 rows of SC-008', () => {
    expect(SHAPES).toHaveLength(13);
  });

  it.each(SHAPES)('$source $shape: $verdict', (row) => {
    const doc = oneSegmentFile([...row.actions, wait(row.trailingWaitMs)]);
    // targetDurationMs equals the run: the one segment starts at 0 and ends at its final cursor (the waits' sum).
    const run = [...row.actions, wait(row.trailingWaitMs)]
      .reduce((sum, a) => sum + (a.type === 'wait' ? Number(a.durationMs) : 0), 0);
    expect(doc.targetDurationMs).toBe(run);
    const result = validate(doc, row.context?.());
    expect(ruleSet(result)).toEqual(row.rules);

    const refusing = result.report.findings.filter((f) => f.ruleId === 'noncanonical_name' || f.ruleId === 'schema_violation');
    if (row.verdict === 'accepted') {
      expect(refusing).toEqual([]);
    } else {
      expect(result.report.valid).toBe(false);
      expect(result.validated).toBeUndefined();
      expect(refusing.map((f) => [f.ruleId, f.path])).toEqual((row.hints ?? []).map((h) => [h.ruleId, h.path]));
      for (const hint of row.hints ?? []) {
        const f = refusing.find((r) => r.ruleId === hint.ruleId && r.path === hint.path);
        expect(f?.fixHint).toContain(hint.contains);
      }
    }
    // A row whose full rule set holds no error is valid and issued.
    const hasError = result.report.findings.some((f) => f.severity === 'error');
    expect(result.report.valid).toBe(!hasError);
    if (row.rules.length === 0) {
      expect(result.report.valid).toBe(true);
      expect(result.validated).toBeDefined();
    }
  });
});

/** A one-segment file whose segment carries `description` in place of `purpose` (DS3's segment row). */
function descriptionFile(): Record<string, unknown> {
  const doc = oneSegmentFile([wait(1000)], { segment: { description: 'Show the filter.' } });
  const segment = (doc.segments as Record<string, unknown>[])[0] ?? {};
  delete segment.purpose;
  return doc;
}

const EVENTS = [{ timeMs: 0, type: 'noteOn', note: 60, velocity: 100 }, { timeMs: 500, type: 'noteOff', note: 60 }];

// PD3's ten alias rows (spec DS3): [row, the file, the alias's pointer, the canonical form the fix hint names].
const ALIASES: readonly (readonly [string, Record<string, unknown>, string, string])[] = [
  ['type parameter', oneSegmentFile([{ type: 'parameter', parameterId: 'filter.cutoff', value: 0.5 }, wait(1000)]),
    `${A0}/type`, '"type": "set_parameter"'],
  ['type note', oneSegmentFile([{ type: 'note', note: 60, velocity: 100, durationMs: 500 }, wait(3000)]),
    `${A0}/type`, '"type": "midi" with "action": "play_note"'],
  ['type chord', oneSegmentFile([{ type: 'chord', notes: [60, 64, 67], velocity: 100, durationMs: 500 }, wait(3000)]),
    `${A0}/type`, '"type": "midi" with "action": "play_chord"'],
  ['type pattern', oneSegmentFile([{ type: 'pattern', patternId: 'pattern.chord_stab' }, wait(3000)]),
    `${A0}/type`, '"type": "midi" with "action": "play_pattern"'],
  ['type sequence', oneSegmentFile([{ type: 'sequence', events: EVENTS }, wait(3000)]),
    `${A0}/type`, '"type": "midi" with "action": "play_events"'],
  ['type hold', oneSegmentFile([{ type: 'hold', durationMs: 1000 }, wait(1000)]), `${A0}/type`, '"type": "wait"'],
  ['type sweep', oneSegmentFile([{
    type: 'sweep', parameterId: 'filter.cutoff', from: 0.2, to: 0.8, durationMs: 1000, halfCycles: 2,
  }, wait(1000)]), `${A0}/type`, '"type": "sweep_parameter"'],
  ['member args', oneSegmentFile([{
    type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control', args: { style: 'demo_focus' },
  }, wait(1000)]), `${A0}/args`, '"arguments"'],
  ['segment description', descriptionFile(), '/segments/0/description', '"purpose"'],
  ['midi with events, no action', oneSegmentFile([{ type: 'midi', events: EVENTS }, wait(3000)]),
    `${A0}/action`, '"action": "play_events"'],
];

describe('DS3 every alias', () => {
  it('lists PD3\'s ten rows', () => {
    expect(ALIASES).toHaveLength(10);
  });

  it.each(ALIASES)('%s: exactly one noncanonical_name at the alias, naming the canonical form', (_row, doc, path, canonical) => {
    const result = validate(doc);
    const structural = result.report.findings.filter((f) => f.ruleId === 'noncanonical_name' || f.ruleId === 'schema_violation');
    expect(structural.map((f) => [f.ruleId, f.path])).toEqual([['noncanonical_name', path]]);
    expect(structural[0]?.fixHint).toContain(canonical);
    expect(result.report.valid).toBe(false);
    expect(result.validated).toBeUndefined();
  });

  it('segment description: no required finding for the missing purpose (PD3 rule 3)', () => {
    const result = validate(descriptionFile());
    expect(result.report.findings.filter((f) => f.path === '/segments/0/purpose')).toEqual([]);
  });
});

// R9: DS15's largest file. 64 segments, each as long as the run allows (7680000 ms / 64); each holds as many actions as
// the 512-per-segment bound and the 1 MiB file bound allow together; segment 0 holds one play_events of 4096 events.
const SEGMENTS = LIMITS.segmentsMax;
const SEGMENT_MS = Math.floor(LIMITS.runDurationMsMax / SEGMENTS);
/** The wait before the note: a segment is longer than one wait or one note may be. */
const LEAD_MS = SEGMENT_MS - LIMITS.waitMsMax;
const HEARD_NOTE_MS = SEGMENT_MS - LEAD_MS - LIMITS.releaseAllowanceMs;
const CHANGES = 32;

/** 4096 events: 2048 one-millisecond notes of one key, back to back (a note-off and the next note-on share a time). */
function maximalEvents(): Record<string, unknown>[] {
  const events: Record<string, unknown>[] = [];
  for (let k = 0; k < LIMITS.playEventsMax / 2; k++) {
    events.push({ timeMs: k, type: 'noteOn', note: 60, velocity: 100 });
    events.push({ timeMs: k + 1, type: 'noteOff', note: 60 });
  }
  return events;
}

/**
 * Segment `i` with `count` actions: a wait of LEAD_MS, a sounding note (segment 0: the play_events), CHANGES instant
 * sets of `filter.cutoff` one millisecond apart while it sounds, then one-millisecond waits, and a final wait to the
 * segment's end. The note-off plus DS15's release allowance ends exactly at the segment's end.
 */
function maximalActions(i: number, count: number): Record<string, unknown>[] {
  const actions: Record<string, unknown>[] = [
    wait(LEAD_MS),
    i === 0
      ? { type: 'midi', action: 'play_events', events: maximalEvents() }
      : { type: 'midi', action: 'play_note', note: 48 + (i % 24), velocity: 100, durationMs: HEARD_NOTE_MS },
  ];
  let cursor = LEAD_MS;
  for (let k = 0; k < CHANGES && actions.length < count - 1; k++) {
    actions.push({ type: 'set_parameter', parameterId: 'filter.cutoff', value: (k % 8) / 8 });
    if (actions.length < count - 1) {
      actions.push(wait(1));
      cursor += 1;
    }
  }
  while (actions.length < count - 1) {
    actions.push(wait(1));
    cursor += 1;
  }
  actions.push(wait(SEGMENT_MS - cursor));
  return actions;
}

function maximalFile(count: number): Record<string, unknown> {
  const segments: Record<string, unknown>[] = [];
  const narration: Record<string, unknown>[] = [];
  for (let i = 0; i < SEGMENTS; i++) {
    segments.push({
      id: `part_${String(i)}`,
      title: `Part ${String(i)}`,
      purpose: 'Show the filter.',
      documentationReferences: [{ catalog: 'filter.cutoff' }],
      startTimeMs: i * SEGMENT_MS,
      actions: maximalActions(i, count),
      narrationSegmentId: `part_${String(i)}_voice`,
    });
    narration.push({
      id: `part_${String(i)}_voice`,
      demoSegmentId: `part_${String(i)}`,
      text: 'This is the filter.',
      estimatedDurationMs: 1000,
      references: [{ catalog: 'filter.cutoff' }],
    });
  }
  return {
    schemaVersion: 1,
    pluginId: 'example_synth',
    pluginVersion: '1.2.0.0',
    title: 'Example walkthrough',
    targetDurationMs: SEGMENTS * SEGMENT_MS,
    segments,
    narration,
  };
}

/** Compact JSON, so the 1 MiB bound leaves room for the most actions. */
const compactBytes = (doc: unknown): Uint8Array => new TextEncoder().encode(JSON.stringify(doc));

describe('R9 a maximal file validates', () => {
  it('64 segments at the most actions DS15 allows, 4096 events in one play_events: 0 errors (no wall-clock bar)', () => {
    // The largest per-segment action count whose file fits the 1 MiB bound (binary search on 1..512).
    let low = 1;
    let high = LIMITS.actionsPerSegmentMax;
    while (low < high) {
      const mid = Math.ceil((low + high) / 2);
      if (compactBytes(maximalFile(mid)).length <= LIMITS.fileBytesMax) low = mid;
      else high = mid - 1;
    }
    const count = low;
    const doc = maximalFile(count);
    const bytes = compactBytes(doc);
    expect(bytes.length).toBeLessThanOrEqual(LIMITS.fileBytesMax);
    // Maximal: one more action per segment would break a DS15 bound (the file size or the 512 actions).
    if (count < LIMITS.actionsPerSegmentMax) expect(compactBytes(maximalFile(count + 1)).length).toBeGreaterThan(LIMITS.fileBytesMax);
    expect(count).toBeGreaterThan(CHANGES * 2);
    const segments = doc.segments as { actions: Record<string, unknown>[] }[];
    expect(segments).toHaveLength(LIMITS.segmentsMax);
    expect((segments[0]?.actions[1]?.events as unknown[]).length).toBe(LIMITS.playEventsMax);

    const result = validateDemo(bytes, exampleContext());
    expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
    expect(result.report.valid).toBe(true);
    expect(result.validated).toBeDefined();
  });
});
