// The validation report: building, serializing and the outline (specs/krate-demo-phase7/spec.md DS16, FR-041 to
// FR-046; plan 3.12; tasks.md T021 and correction 6). Every expectation is written by hand.

import { describe, expect, it } from 'vitest';

import { canonicalJson } from '../../src/project/canonical.ts';
import { compareFindings, finding, reviewItem } from '../../src/validator/findings.ts';
import type { Finding, ReviewItem } from '../../src/validator/findings.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { buildReport, outlineOf, serializeReport } from '../../src/validator/report.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import type { ResolvedAction, ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment } from '../../src/validator/types.ts';

const A = { description: 'd' } as const;

/** 300 semantic findings at /segments/0/actions/0..299: warnings, except one error at index 250. */
function threeHundred(): Finding[] {
  const out: Finding[] = [];
  for (let k = 0; k < 300; k++) {
    const path = `/segments/0/actions/${String(k)}`;
    out.push(k === 250
      ? finding('unknown_parameter', path, { value: 'x', allowed: { values: [] }, message: 'm' })
      : finding('run_differs_from_target', path, { allowed: A, message: 'm' }));
  }
  return out.reverse();
}

function review(path: string, narrationId: string): ReviewItem {
  return reviewItem('unreferenced_narration', path, { allowed: A, message: 'm', narrationId });
}

function parts(allFindings: readonly Finding[]): Parameters<typeof buildReport>[0] {
  return {
    demoFile: { sha256: 'a'.repeat(64), bytes: 1234 },
    snapshot: { sha256: 'b'.repeat(64), pluginId: 'profundum', pluginVersion: '1.2.3' },
    pluginBuild: { pluginVersion: '1.2.3', bundleSha256: 'c'.repeat(64) },
    limits: LIMITS,
    runConfiguration: DEFAULT_RUN_CONFIGURATION,
    outline: [],
    reviewItems: [
      review('/narration/10', 'n10'), review('/narration/2/needsReview', 'n2r'), review('/narration/2', 'n2'),
    ],
    conditionsNotChecked: ['release_tail', 'plugin_has_no_event_input', 'plugin_has_no_audio_output'],
    allFindings,
  };
}

describe('buildReport (DS16, FR-045)', () => {
  it('sorts by compareFindings, keeps the first 200 and counts the rest', () => {
    const all = threeHundred();
    const r = buildReport(parts(all));
    expect(r.schemaVersion).toBe(1);
    expect(r.findings).toHaveLength(200);
    expect(r.omittedFindings).toBe(100);
    expect(r.findings).toEqual([...all].sort(compareFindings).slice(0, 200));
    expect(r.findings[0]?.path).toBe('/segments/0/actions/0');
    expect(r.findings[199]?.path).toBe('/segments/0/actions/199');
    expect(r.findings.every((f) => f.severity === 'warning')).toBe(true);
  });

  it('valid is false when the only error is omitted (index 250)', () => {
    expect(buildReport(parts(threeHundred())).valid).toBe(false);
  });

  it('valid is true with warnings and review items only; false with a kept error', () => {
    const warnings = threeHundred().filter((f) => f.severity === 'warning');
    const r = buildReport(parts(warnings));
    expect(r.valid).toBe(true);
    expect(r.omittedFindings).toBe(99);
    expect(buildReport(parts([])).valid).toBe(true);
    expect(buildReport(parts([])).omittedFindings).toBe(0);
    const kept = buildReport(parts([finding('unknown_preset', '/segments/0/entry/presetId', { value: 'p', allowed: { values: [] }, message: 'm' })]));
    expect(kept.valid).toBe(false);
    expect(kept.omittedFindings).toBe(0);
  });

  it('exactly 200 findings: none omitted', () => {
    const r = buildReport(parts(threeHundred().filter((f) => Number(f.path.split('/')[4]) < 200)));
    expect(r.findings).toHaveLength(200);
    expect(r.omittedFindings).toBe(0);
  });

  it('sorts reviewItems by pointer and conditionsNotChecked ordinally; limits deep-equal LIMITS', () => {
    const r = buildReport(parts([]));
    expect(r.reviewItems.map((i) => i.path)).toEqual(['/narration/2', '/narration/2/needsReview', '/narration/10']);
    expect(r.conditionsNotChecked).toEqual(['plugin_has_no_audio_output', 'plugin_has_no_event_input', 'release_tail']);
    expect(r.limits).toEqual(LIMITS);
    expect(r.runConfiguration).toEqual(DEFAULT_RUN_CONFIGURATION);
    expect(r.demoFile).toEqual({ sha256: 'a'.repeat(64), bytes: 1234 });
    expect(r.pluginBuild).toEqual({ pluginVersion: '1.2.3', bundleSha256: 'c'.repeat(64) });
    expect(Object.keys(r).sort()).toEqual([
      'conditionsNotChecked', 'demoFile', 'findings', 'limits', 'omittedFindings', 'outline', 'pluginBuild',
      'reviewItems', 'runConfiguration', 'schemaVersion', 'snapshot', 'valid',
    ]);
  });

  it('FR-029 (krate-demo-phase12): presentationSchema as given, and no such member without one', () => {
    const presentationSchema = { pluginId: 'profundum', schemaRevision: 4, schemaGeneration: 2 };
    const r = buildReport({ ...parts([]), presentationSchema });
    expect(r.presentationSchema).toEqual(presentationSchema);
    expect(JSON.parse(serializeReport(r))).toHaveProperty('presentationSchema', presentationSchema);
    expect(Object.hasOwn(buildReport(parts([])), 'presentationSchema')).toBe(false);
  });

  it('does not reorder the caller\'s arrays', () => {
    const p = parts(threeHundred());
    const before = p.allFindings.map((f) => f.path);
    buildReport(p);
    expect(p.allFindings.map((f) => f.path)).toEqual(before);
    expect(p.reviewItems.map((i) => i.path)).toEqual(['/narration/10', '/narration/2/needsReview', '/narration/2']);
    expect(p.conditionsNotChecked).toEqual(['release_tail', 'plugin_has_no_event_input', 'plugin_has_no_audio_output']);
  });
});

describe('serializeReport (FR-045)', () => {
  it('is canonicalJson plus a final newline; two calls give identical strings', () => {
    const r = buildReport(parts(threeHundred()));
    const s = serializeReport(r);
    expect(s).toBe(canonicalJson(r) + '\n');
    expect(serializeReport(r)).toBe(s);
    // The same inputs in another order give the same bytes.
    const shuffled = parts([...threeHundred()].reverse());
    expect(serializeReport(buildReport({ ...shuffled, reviewItems: [...shuffled.reviewItems].reverse() }))).toBe(s);
  });

  it('carries no timestamp and no absolute path', () => {
    const s = serializeReport(buildReport(parts(threeHundred())));
    expect(s).not.toMatch(/\d{4}-\d{2}-\d{2}T\d{2}:\d{2}/);
    expect(s).not.toMatch(/[A-Za-z]:[\\/]/);
    expect(s).not.toContain('\\\\');
    expect(s).not.toContain(process.cwd().replaceAll('\\', '/'));
    expect(s).not.toContain(JSON.stringify(process.cwd()).slice(1, -1));
  });

  it('round-trips through JSON.parse to the report', () => {
    const r: ValidationReport = buildReport(parts(threeHundred()));
    expect(JSON.parse(serializeReport(r))).toEqual(JSON.parse(JSON.stringify(r)));
  });
});

describe('outlineOf (DS16, FR-046, correction 6)', () => {
  const seg0Actions: DemoFileAction[] = [
    { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.2 },                     // 0 instant
    { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.8, rampDurationMs: 2000 }, // 1 ramp
    { type: 'wait', durationMs: 500 },                                                         // 2
    { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 400 },          // 3
    { type: 'presentation', action: 'highlight', elementId: 'filter.cutoff' },                // 4
    { type: 'capture_marker', marker: 'm1' },                                                  // 5
    { type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0, to: 1, durationMs: 1000, halfCycles: 2 }, // 6
    { type: 'midi', action: 'play_chord', notes: [60, 64], velocity: 90, durationMs: 300 },  // 7
    { type: 'midi', action: 'play_events', events: [] },                                       // 8
    { type: 'midi', action: 'play_pattern', patternId: 'p1' },                                 // 9
    { type: 'load_preset', presetId: 'init' },                                                 // 10
    { type: 'select_page', pageId: 'main' },                                                   // 11
    { type: 'presentation', action: 'clear_all_highlights' },                                  // 12
  ];
  const segment = (id: string, title: string, purpose: string, startTimeMs: number, actions: DemoFileAction[]): DemoFileSegment => ({
    id, title, purpose, documentationReferences: [], startTimeMs, actions, narrationSegmentId: `n-${id}`,
  });
  const doc: DemoFile = {
    schemaVersion: 1, pluginId: 'profundum', pluginVersion: '1.2.3', title: 't', targetDurationMs: 20000,
    segments: [
      segment('intro', 'Intro', 'Show the filter', 0, seg0Actions),
      segment('outro', 'Outro', 'Play out', 10000, [{ type: 'midi', action: 'play_note', note: 48, velocity: 80, durationMs: 1000 }]),
    ],
    narration: [],
    shots: [
      { segmentId: 'intro', description: 'wide shot' },
      { segmentId: 'outro', description: 'outro shot' },
      { segmentId: 'intro', description: 'close-up' },
      { segmentId: 'intro', description: 'refused shot' },
      { segmentId: 'nowhere', description: 'unknown segment' },
    ],
  };

  const ra = (seg: number, index: number, type: ResolvedAction['type'], atMs: number, more: { action?: string; endMs?: number } = {}): ResolvedAction => ({
    path: `/segments/${String(seg)}/actions/${String(index)}`, index, type, atMs, timingClass: null, ...more,
  });
  const resolved = (index: number, id: string, startTimeMs: number, durationMs: number, actions: ResolvedAction[],
    markers: ResolvedSegment['markers'] = []): ResolvedSegment => ({
    index, id, startTimeMs, durationMs, actions, transitions: [], notes: [], controllers: [], markers, clears: [],
    entry: { parameters: [] },
  });
  const segments: ResolvedSegment[] = [
    resolved(0, 'intro', 0, 8000, [
      ra(0, 0, 'set_parameter', 0, { endMs: 0 }),           // instant: an endMs the resolver gives is not shown
      ra(0, 1, 'set_parameter', 0, { endMs: 2000 }),        // ramp
      ra(0, 2, 'wait', 0, { endMs: 500 }),
      ra(0, 3, 'midi', 500, { action: 'play_note', endMs: 900 }),
      ra(0, 4, 'presentation', 500, { action: 'highlight', endMs: 600 }),
      ra(0, 5, 'capture_marker', 500, { endMs: 500 }),
      ra(0, 6, 'sweep_parameter', 500, { endMs: 1500 }),
      ra(0, 7, 'midi', 500, { action: 'play_chord', endMs: 800 }),
      ra(0, 8, 'midi', 500, { action: 'play_events', endMs: 500 }),
      ra(0, 9, 'midi', 500, { action: 'play_pattern', endMs: 2500 }),
      ra(0, 10, 'load_preset', 500, { action: 'x', endMs: 700 }), // `action` only for midi and presentation
      ra(0, 11, 'select_page', 500),
      ra(0, 12, 'presentation', 500, { action: 'clear_all_highlights' }),
    ], [{ path: '/segments/0/actions/5/marker', marker: 'm1', atMs: 500, holdable: false }]),
    resolved(1, 'outro', 10000, 3000, [ra(1, 0, 'midi', 0, { action: 'play_note', endMs: 1000 })]),
  ];
  const valid = (ptr: string): boolean => ptr !== '/shots/3';

  it('lists per segment id, title, purpose, times, actions, markers and shots', () => {
    expect(outlineOf(doc, segments, valid)).toEqual([
      {
        id: 'intro', title: 'Intro', purpose: 'Show the filter', startTimeMs: 0, durationMs: 8000,
        actions: [
          { path: '/segments/0/actions/0', type: 'set_parameter', atMs: 0 },
          { path: '/segments/0/actions/1', type: 'set_parameter', atMs: 0, endMs: 2000 },
          { path: '/segments/0/actions/2', type: 'wait', atMs: 0 },
          { path: '/segments/0/actions/3', type: 'midi', action: 'play_note', atMs: 500, endMs: 900 },
          { path: '/segments/0/actions/4', type: 'presentation', action: 'highlight', atMs: 500 },
          { path: '/segments/0/actions/5', type: 'capture_marker', atMs: 500 },
          { path: '/segments/0/actions/6', type: 'sweep_parameter', atMs: 500, endMs: 1500 },
          { path: '/segments/0/actions/7', type: 'midi', action: 'play_chord', atMs: 500, endMs: 800 },
          { path: '/segments/0/actions/8', type: 'midi', action: 'play_events', atMs: 500, endMs: 500 },
          { path: '/segments/0/actions/9', type: 'midi', action: 'play_pattern', atMs: 500, endMs: 2500 },
          { path: '/segments/0/actions/10', type: 'load_preset', atMs: 500 },
          { path: '/segments/0/actions/11', type: 'select_page', atMs: 500 },
          { path: '/segments/0/actions/12', type: 'presentation', action: 'clear_all_highlights', atMs: 500 },
        ],
        markers: [{ marker: 'm1', path: '/segments/0/actions/5/marker', atMs: 500, holdable: false }],
        shots: ['wide shot', 'close-up'],
      },
      {
        id: 'outro', title: 'Outro', purpose: 'Play out', startTimeMs: 10000, durationMs: 3000,
        actions: [{ path: '/segments/1/actions/0', type: 'midi', action: 'play_note', atMs: 0, endMs: 1000 }],
        markers: [],
        shots: ['outro shot'],
      },
    ]);
  });

  it('absent members are absent, not undefined, so the outline serializes', () => {
    const outline = outlineOf(doc, segments, valid);
    const first = outline[0]?.actions[0];
    expect(first !== undefined && 'endMs' in first).toBe(false);
    expect(first !== undefined && 'action' in first).toBe(false);
    expect(() => canonicalJson(outline)).not.toThrow();
  });

  it('a file without shots gives every segment an empty shots list', () => {
    const noShots: DemoFile = {
      schemaVersion: 1, pluginId: doc.pluginId, pluginVersion: doc.pluginVersion, title: doc.title,
      targetDurationMs: doc.targetDurationMs, segments: doc.segments, narration: doc.narration,
    };
    expect(outlineOf(noShots, segments, () => true).map((s) => s.shots)).toEqual([[], []]);
  });
});
