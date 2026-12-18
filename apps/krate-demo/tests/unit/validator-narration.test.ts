// Narration, IDs and review items (specs/krate-demo-phase7/tasks.md T056; spec FR-005, FR-006 (shots), FR-030,
// FR-044, DS12, SC-010, SC-027; plan section 3.10 "Narration"). Every case runs the whole validator on bytes, so a
// finding is asserted as the report carries it.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';

const WAIT = { type: 'wait', durationMs: 2000 };

type Json = Record<string, unknown>;

/** A segment of one 2000 ms wait, placed `index` segments into the run. */
function segment(id: string, index: number, narrationSegmentId: string, extra?: Json): Json {
  return {
    id, title: `Part ${String(index)}`, purpose: 'Show the filter.', documentationReferences: [{ catalog: 'filter.cutoff' }],
    startTimeMs: index * 2000, actions: [WAIT], narrationSegmentId, ...extra,
  };
}

/** A narration entry with one catalog reference. */
function entry(id: string, demoSegmentId: string, extra?: Json): Json {
  return { id, demoSegmentId, text: 'This is the filter.', estimatedDurationMs: 1000, references: [{ catalog: 'filter.cutoff' }], ...extra };
}

function demo(segments: readonly Json[], narration: readonly Json[], top?: Json): Json {
  return {
    schemaVersion: 1, pluginId: 'example_synth', pluginVersion: '1.2.0.0', title: 'Example walkthrough',
    targetDurationMs: Math.max(1000, segments.length * 2000), segments, narration, ...top,
  };
}

/** Segments `ids`, each linked both ways to the narration entry `<id>_voice`. */
function linked(ids: readonly string[]): Json {
  return demo(ids.map((id, i) => segment(id, i, `${id}_voice`)), ids.map((id) => entry(`${id}_voice`, id)));
}

function report(doc: unknown): ValidationReport {
  return validateDemo(demoBytes(doc), exampleContext()).report;
}

/** The `path` of every finding of `ruleId`, in report order. */
function pathsOf(r: ValidationReport, ruleId: string): string[] {
  return r.findings.filter((f) => f.ruleId === ruleId).map((f) => f.path);
}

const NARRATION_RULES = [
  'unknown_narration_segment', 'unknown_demo_segment', 'narration_link_mismatch', 'duplicate_id', 'unsafe_key',
  'provenance_out_of_bounds',
] as const;

describe('narration links (FR-030, DS12)', () => {
  it('a file whose segments and narration name each other has no narration finding and no review item', () => {
    const r = report(linked(['intro', 'filter', 'outro']));
    expect(r.valid).toBe(true);
    for (const rule of NARRATION_RULES) expect(pathsOf(r, rule), rule).toEqual([]);
    expect(r.reviewItems).toEqual([]);
  });

  it('unknown_narration_segment at the segment\'s narrationSegmentId, allowed the narration IDs', () => {
    const doc = linked(['intro', 'outro']);
    (doc.segments as Json[])[1] = segment('outro', 1, 'outro_vioce');
    const r = report(doc);
    expect(r.valid).toBe(false);
    const f = r.findings.find((x) => x.ruleId === 'unknown_narration_segment');
    expect(f?.path).toBe('/segments/1/narrationSegmentId');
    expect(f?.value).toBe('outro_vioce');
    expect(f?.allowed).toEqual({ values: ['outro_voice', 'intro_voice'] });
  });

  it('unknown_demo_segment at a narration entry\'s demoSegmentId and at a shot\'s segmentId', () => {
    const doc = linked(['intro', 'outro']);
    (doc.narration as Json[])[1] = entry('outro_voice', 'outr');
    doc.shots = [{ segmentId: 'intro', description: 'wide shot' }, { segmentId: 'middle', description: 'close-up' }];
    const r = report(doc);
    expect(pathsOf(r, 'unknown_demo_segment')).toEqual(['/narration/1/demoSegmentId', '/shots/1/segmentId']);
    const f = r.findings.find((x) => x.path === '/shots/1/segmentId');
    expect(f?.value).toBe('middle');
    expect(f?.allowed).toEqual({ values: ['intro', 'outro'] });
  });

  it('narration_link_mismatch at the entry\'s demoSegmentId when the entry names another segment', () => {
    // intro names intro_voice, but intro_voice names outro; outro and outro_voice name each other.
    const doc = linked(['intro', 'outro']);
    (doc.narration as Json[])[0] = entry('intro_voice', 'outro');
    const r = report(doc);
    expect(pathsOf(r, 'narration_link_mismatch')).toEqual(['/narration/0/demoSegmentId']);
    expect(r.findings.find((x) => x.ruleId === 'narration_link_mismatch')?.value).toBe('outro');
  });
});

describe('IDs (DS12: duplicate_id, unsafe_key)', () => {
  it('duplicate_id at the later id, among segments and among narration entries', () => {
    const doc = demo(
      [segment('intro', 0, 'intro_voice'), segment('intro', 1, 'outro_voice')],
      [entry('intro_voice', 'intro'), entry('intro_voice', 'intro'), entry('outro_voice', 'intro')],
    );
    const r = report(doc);
    expect(pathsOf(r, 'duplicate_id')).toEqual(['/narration/1/id', '/segments/1/id']);
  });

  it('a segment and a narration entry may share an ID', () => {
    const doc = demo([segment('intro', 0, 'intro')], [entry('intro', 'intro')]);
    const r = report(doc);
    expect(r.valid).toBe(true);
    expect(pathsOf(r, 'duplicate_id')).toEqual([]);
  });

  it('IDs differing only in case are duplicate_id', () => {
    const doc = linked(['intro', 'outro']);
    (doc.narration as Json[])[1] = entry('Intro_voice', 'outro');
    (doc.segments as Json[])[1] = segment('outro', 1, 'Intro_voice');
    const r = report(doc);
    expect(r.valid).toBe(false);
    expect(pathsOf(r, 'duplicate_id')).toEqual(['/narration/1/id']);
  });

  it('unsafe_key on a reserved device name as a segment, narration or marker ID; a longer name is safe', () => {
    const doc = demo(
      [segment('con', 0, 'nul', { actions: [{ type: 'capture_marker', marker: 'aux' }, WAIT] }), segment('console', 1, 'console_voice')],
      [entry('nul', 'con'), entry('console_voice', 'console')],
    );
    const r = report(doc);
    expect(pathsOf(r, 'unsafe_key')).toEqual(['/narration/0/id', '/segments/0/actions/0/marker', '/segments/0/id']);
    expect(r.findings.find((x) => x.ruleId === 'unsafe_key' && x.path === '/segments/0/id')?.value).toBe('con');
  });
});

describe('provenance_out_of_bounds (FR-030, Phase 4 FR-040 bounds)', () => {
  // `{"request":"<s>"}` is 14 bytes plus the string as canonical JSON.
  const withRequest = (length: number): Json => oneSegmentFile([WAIT], { top: { provenance: { request: 'r'.repeat(length) } } });

  it('16384 canonical bytes are accepted', () => {
    const r = report(withRequest(16384 - 14));
    expect(pathsOf(r, 'provenance_out_of_bounds')).toEqual([]);
    expect(r.valid).toBe(true);
  });

  it('16385 canonical bytes are refused at /provenance, the message naming the size and the bound', () => {
    const doc = withRequest(16385 - 14);
    const r = report(doc);
    const f = r.findings.find((x) => x.ruleId === 'provenance_out_of_bounds');
    expect(f?.path).toBe('/provenance');
    expect(f?.value).toEqual({ request: 'r'.repeat(16385 - 14) });
    expect(f?.message).toContain('16385');
    expect(f?.message).toContain('16384');
  });
});

describe('review items (FR-044)', () => {
  it('unreferenced_narration for an entry without references (no value) and with an empty list', () => {
    const doc = linked(['intro', 'outro']);
    const narration = doc.narration as Json[];
    delete narration[0]?.references;
    narration[1] = entry('outro_voice', 'outro', { references: [] });
    const r = report(doc);
    expect(r.valid).toBe(true);
    const items = r.reviewItems.filter((x) => x.ruleId === 'unreferenced_narration');
    expect(items.map((x) => [x.path, x.narrationId])).toEqual([
      ['/narration/0/references', 'intro_voice'],
      ['/narration/1/references', 'outro_voice'],
    ]);
    expect(Object.hasOwn(items[0] ?? {}, 'value')).toBe(false);
    expect(items[1]?.value).toEqual([]);
  });
});

describe('SC-027 narration', () => {
  it('text "" is schema_violation at /narration/0/text', () => {
    expect(pathsOf(report(oneSegmentFile([WAIT], { narration: { text: '' } })), 'schema_violation')).toContain('/narration/0/text');
  });

  it('no estimatedDurationMs is schema_violation at /narration/0/estimatedDurationMs', () => {
    const doc = oneSegmentFile([WAIT]);
    delete (doc.narration as Json[])[0]?.estimatedDurationMs;
    expect(pathsOf(report(doc), 'schema_violation')).toContain('/narration/0/estimatedDurationMs');
  });

  it('a segment with no narration entry is unknown_narration_segment', () => {
    const doc = demo([segment('intro', 0, 'intro_voice'), segment('outro', 1, 'outro_voice')], [entry('intro_voice', 'intro')]);
    const r = report(doc);
    expect(r.valid).toBe(false);
    expect(pathsOf(r, 'unknown_narration_segment')).toEqual(['/segments/1/narrationSegmentId']);
  });

  it('two entries naming one segment are narration_link_mismatch or duplicate_id', () => {
    const doc = demo([segment('intro', 0, 'intro_voice')], [entry('intro_voice', 'intro'), entry('intro_extra', 'intro')]);
    const r = report(doc);
    expect(r.valid).toBe(false);
    expect([...pathsOf(r, 'narration_link_mismatch'), ...pathsOf(r, 'duplicate_id')]).toEqual(['/narration/1/demoSegmentId']);
  });
});

describe('SC-010 review flags and shots', () => {
  it('three needsReview flags: valid, every flag listed with its reason, three REVIEW lines', () => {
    const doc = linked(['intro', 'filter', 'outro']);
    const reasons = ['Is the cutoff range right?', 'The manual names no resonance limit.', 'Check the preset name.'];
    (doc.narration as Json[]).forEach((n, j) => {
      n.needsReview = { reason: reasons[j] };
    });
    const r = report(doc);
    expect(r.valid).toBe(true);
    const items = r.reviewItems.filter((x) => x.ruleId === 'needs_review');
    expect(items.map((x) => ({ path: x.path, narrationId: x.narrationId, reason: x.reason, value: x.value }))).toEqual([
      { path: '/narration/0/needsReview/reason', narrationId: 'intro_voice', reason: reasons[0], value: reasons[0] },
      { path: '/narration/1/needsReview/reason', narrationId: 'filter_voice', reason: reasons[1], value: reasons[1] },
      { path: '/narration/2/needsReview/reason', narrationId: 'outro_voice', reason: reasons[2], value: reasons[2] },
    ]);
    const lines = renderReportText(r).split('\n').filter((l) => l.startsWith('REVIEW needs_review'));
    expect(lines).toEqual([
      `REVIEW needs_review at /narration/0/needsReview/reason (narration intro_voice): ${String(reasons[0])}`,
      `REVIEW needs_review at /narration/1/needsReview/reason (narration filter_voice): ${String(reasons[1])}`,
      `REVIEW needs_review at /narration/2/needsReview/reason (narration outro_voice): ${String(reasons[2])}`,
    ]);
  });

  it('two shots for one segment: the outline and the rendering list both under that segment, in file order', () => {
    const doc = linked(['intro', 'outro']);
    doc.shots = [
      { segmentId: 'outro', description: 'close-up on the cutoff knob' },
      { segmentId: 'intro', description: 'wide shot' },
      { segmentId: 'outro', description: 'the whole window' },
    ];
    const r = report(doc);
    expect(r.valid).toBe(true);
    expect(r.outline.map((s) => [s.id, s.shots])).toEqual([
      ['intro', ['wide shot']],
      ['outro', ['close-up on the cutoff knob', 'the whole window']],
    ]);
    const text = renderReportText(r);
    const outro = text.slice(text.indexOf('segment outro '));
    expect(outro).toContain('  shot: close-up on the cutoff knob\n  shot: the whole window\n');
    expect(text.slice(text.indexOf('segment intro '), text.indexOf('segment outro '))).toContain('  shot: wide shot\n');
  });
});
