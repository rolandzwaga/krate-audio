// Plan 3.11 and PD7 (spec FR-031, FR-032, DS19): the four quality warnings over resolved segments
// (specs/krate-demo-phase7/tasks.md T032). Each case asserts the value the other reading of the rule would change.

import { describe, expect, it } from 'vitest';

import { indexCatalog } from '../../src/validator/catalog.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { resolvePointer } from '../../src/validator/pointer.ts';
import { qualityFindings } from '../../src/validator/quality.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { ReleaseModel } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const catalog = indexCatalog(exampleSnapshot());
const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined); // 2000 ms (releaseAllowanceMs)

const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const ramp = (parameterId: string, value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId, value, rampDurationMs });
const sweep = (parameterId: string, from: number, to: number, durationMs: number, halfCycles: number): unknown =>
  ({ type: 'sweep_parameter', parameterId, from, to, durationMs, halfCycles });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });

/** Every finding's `value` is the member at its path (FR-042). */
function checked(doc: DemoFile, found: readonly Finding[]): readonly Finding[] {
  for (const f of found) {
    const at = resolvePointer(doc, f.path);
    expect(at.found, f.path).toBe(true);
    expect(f.value, f.path).toEqual(at.value);
    expect(f.severity, f.path).toBe('warning');
    expect(f.fixHint.length, f.path).toBeGreaterThan(0);
  }
  return found;
}

/** The quality findings of a file whose every segment resolved. */
function qualityOf(doc: DemoFile, model: ReleaseModel = release): readonly Finding[] {
  const segments = doc.segments.map((s, i) => resolveSegment(s, i, catalog, model));
  return checked(doc, qualityFindings(doc, segments, catalog));
}

function oneSegment(actions: readonly unknown[], segment?: Record<string, unknown>, narration?: Record<string, unknown>): DemoFile {
  return oneSegmentFile(actions, {
    ...(segment === undefined ? {} : { segment }), ...(narration === undefined ? {} : { narration }),
  }) as unknown as DemoFile;
}

const at = (found: readonly Finding[], ruleId: string): string[] =>
  found.filter((f) => f.ruleId === ruleId).map((f) => f.path);

describe('too_many_simultaneous_changes (FR-031, PD7)', () => {
  it('five distinct parameters within one 500 ms window: a warning at the action that makes the fifth', () => {
    const found = qualityOf(oneSegment([
      note(60, 3000),
      set('filter.cutoff', 0.5), wait(100),
      set('filter.resonance', 0.5), wait(100),
      set('amp.level', 0.5), wait(100),
      set('env.attack', 0.5), wait(100),
      set('osc.octave', 0.5), wait(2600),
    ]));
    expect(at(found, 'too_many_simultaneous_changes')).toEqual(['/segments/0/actions/9']);
    expect(found.find((f) => f.ruleId === 'too_many_simultaneous_changes')?.severity).toBe('warning');
  });

  it('four distinct parameters: no finding', () => {
    const found = qualityOf(oneSegment([
      note(60, 3000),
      set('filter.cutoff', 0.5), set('filter.resonance', 0.5), set('amp.level', 0.5), set('env.attack', 0.5),
      wait(3000),
    ]));
    expect(found).toEqual([]);
  });

  it('one parameter changed five times: no finding', () => {
    const found = qualityOf(oneSegment([
      note(60, 3000),
      set('filter.cutoff', 0.1), wait(100), set('filter.cutoff', 0.2), wait(100), set('filter.cutoff', 0.3), wait(100),
      set('filter.cutoff', 0.4), wait(100), set('filter.cutoff', 0.5), wait(2600),
    ]));
    expect(found).toEqual([]);
  });

  it('entry sets are not counted: one entry parameter and four action changes is four', () => {
    const found = qualityOf(oneSegment([
      note(60, 3000),
      set('filter.resonance', 0.5), set('amp.level', 0.5), set('env.attack', 0.5), set('osc.octave', 0.5),
      wait(3000),
    ], { entry: { parameters: [{ parameterId: 'filter.cutoff', value: 0.2 }] } }));
    expect(found).toEqual([]);
  });

  it('a ramp still running counts; the window is half-open, so a set 500 ms after an instant set is outside it', () => {
    const running = qualityOf(oneSegment([
      note(60, 3000),
      ramp('filter.cutoff', 0.9, 1000), wait(600),
      set('filter.resonance', 0.5), set('amp.level', 0.5), set('env.attack', 0.5), set('osc.octave', 0.5),
      wait(2400),
    ]));
    expect(at(running, 'too_many_simultaneous_changes')).toEqual(['/segments/0/actions/6']);

    const apart = qualityOf(oneSegment([
      note(60, 3000),
      set('filter.cutoff', 0.9), wait(500),
      set('filter.resonance', 0.5), set('amp.level', 0.5), set('env.attack', 0.5), set('osc.octave', 0.5),
      wait(2500),
    ]));
    expect(apart).toEqual([]);
  });
});

describe('change_not_heard (DS19, PD7)', () => {
  it('a change with no note within 1000 ms: a warning at its action', () => {
    const found = qualityOf(oneSegment([set('filter.cutoff', 0.5), wait(1001), note(60, 500), wait(3000)]));
    expect(at(found, 'change_not_heard')).toEqual(['/segments/0/actions/0']);
  });

  it('a note sounding 900 ms later: heard; exactly 1000 ms later: heard (closed interval)', () => {
    expect(qualityOf(oneSegment([set('filter.cutoff', 0.5), wait(900), note(60, 500), wait(3000)]))).toEqual([]);
    expect(qualityOf(oneSegment([set('filter.cutoff', 0.5), wait(1000), note(60, 500), wait(3000)]))).toEqual([]);
  });

  it('a note-off 1500 ms before the change, its 2000 ms release still sounding: heard; with no release: not heard', () => {
    const actions = [note(60, 500), wait(2000), set('filter.cutoff', 0.5), wait(2000)];
    expect(qualityOf(oneSegment(actions))).toEqual([]);
    const noRelease = releaseModel(DEFAULT_RUN_CONFIGURATION, {
      buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 }, tailSamples: '0',
    });
    expect(at(qualityOf(oneSegment(actions), noRelease), 'change_not_heard')).toEqual(['/segments/0/actions/2']);
  });

  it("a ramp's whole span counts: a note 2900 ms after a 2000 ms ramp's start is heard", () => {
    expect(qualityOf(oneSegment([ramp('filter.cutoff', 0.9, 2000), wait(2900), note(60, 500), wait(3000)]))).toEqual([]);
    const found = qualityOf(oneSegment([sweep('filter.cutoff', 0.1, 0.9, 2000, 2), wait(3001), note(60, 500), wait(3000)]));
    expect(at(found, 'change_not_heard')).toEqual(['/segments/0/actions/0']);
  });
});

describe('feature_not_demonstrated (DS19)', () => {
  it("a named feature whose related parameters are not changed: a warning at its featureIds entry", () => {
    const found = qualityOf(oneSegment([note(60, 2000), set('amp.level', 0.5), wait(3000)], { featureIds: ['feature.filter'] }));
    expect(at(found, 'feature_not_demonstrated')).toEqual(['/segments/0/featureIds/0']);
    expect(found.find((f) => f.ruleId === 'feature_not_demonstrated')?.value).toBe('feature.filter');
  });

  it('a related parameter changed but never heard: the same warning', () => {
    const found = qualityOf(oneSegment([set('filter.cutoff', 0.5), wait(3000)], { featureIds: ['feature.filter'] }));
    expect(at(found, 'feature_not_demonstrated')).toEqual(['/segments/0/featureIds/0']);
    expect(at(found, 'change_not_heard')).toEqual(['/segments/0/actions/0']);
  });

  it('a related parameter changed while a note sounds: no finding; an unknown feature is not this rule', () => {
    expect(qualityOf(oneSegment([note(60, 2000), set('filter.resonance', 0.5), wait(3000)], {
      featureIds: ['feature.filter'],
    }))).toEqual([]);
    expect(qualityOf(oneSegment([note(60, 2000), set('filter.resonance', 0.5), wait(3000)], {
      featureIds: ['feature.filter', 'feature.nope'],
    }))).toEqual([]);
  });

  it('the second of two features, not demonstrated, is named by its own index', () => {
    const found = qualityOf(oneSegment([note(60, 2000), set('filter.resonance', 0.5), wait(3000)], {
      featureIds: ['feature.filter', 'feature.oscillator'],
    }));
    expect(at(found, 'feature_not_demonstrated')).toEqual(['/segments/0/featureIds/1']);
  });
});

describe('narration_overruns_segment (DS19)', () => {
  /** Two segments: A at 0 lasting 3000 ms, B at 5000 lasting 2000 ms; narration estimates for A and B. */
  function twoSegments(estimateA: number, estimateB: number): DemoFile {
    const base = oneSegmentFile([note(60, 500), wait(3000)]);
    const [segA] = base.segments as Record<string, unknown>[];
    const [voiceA] = base.narration as Record<string, unknown>[];
    return {
      ...base,
      targetDurationMs: 7000,
      segments: [
        segA,
        { ...segA, id: 'second', startTimeMs: 5000, actions: [note(62, 500), wait(2000)], narrationSegmentId: 'second_voice' },
      ],
      narration: [
        { ...voiceA, estimatedDurationMs: estimateA },
        { ...voiceA, id: 'second_voice', demoSegmentId: 'second', estimatedDurationMs: estimateB },
      ],
    } as unknown as DemoFile;
  }

  it("against the time to the next segment's start, not the segment's own duration", () => {
    expect(qualityOf(twoSegments(5000, 2000))).toEqual([]);
    expect(at(qualityOf(twoSegments(5001, 2000)), 'narration_overruns_segment')).toEqual(['/narration/0/estimatedDurationMs']);
  });

  it('the last segment uses its own duration', () => {
    expect(at(qualityOf(twoSegments(4000, 2001)), 'narration_overruns_segment')).toEqual(['/narration/1/estimatedDurationMs']);
  });

  it('a narration entry of a segment that did not resolve is not judged', () => {
    const doc = twoSegments(9000, 9000);
    const first = doc.segments[0];
    if (first === undefined) throw new Error('no segment');
    const found = checked(doc, qualityFindings(doc, [resolveSegment(first, 0, catalog, release)], catalog));
    // A alone is now the last resolved segment: its own 3000 ms duration; B's entry names no resolved segment.
    expect(at(found, 'narration_overruns_segment')).toEqual(['/narration/0/estimatedDurationMs']);
  });
});
