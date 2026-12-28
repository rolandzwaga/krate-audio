// Plan 3.10 with tasks.md correction 1, PD8 (spec FR-021 step 5, "every structurally valid element"): the semantic
// orchestrator resolves each structurally valid segment once, calls the seven rule families with one FamilyInput and
// appends the timeline findings of every resolved segment (specs/krate-demo-phase7/tasks.md T031). The seven family
// modules are mocked, so this file proves the orchestration whatever the families find.

import { beforeEach, describe, expect, it, vi } from 'vitest';

import { indexCatalog } from '../../src/validator/catalog.ts';
import type { Finding, ReviewItem } from '../../src/validator/findings.ts';
import { DEFAULT_RUN_CONFIGURATION, HOST_PROFILE } from '../../src/validator/host-profile.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { semanticFindings } from '../../src/validator/semantic.ts';
import type { FamilyInput, ResolvedContext, SemanticInput } from '../../src/validator/semantic-input.ts';
import { releaseModel, resolveSegment, timelineFindings } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { exampleSnapshot, exampleSnapshotSha256, examplePluginBuild, oneSegmentFile } from '../helpers/demo-files.ts';

type Family = (input: FamilyInput) => readonly Finding[];
type NarrationFamily = (input: FamilyInput) => { readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[] };

const families = vi.hoisted(() => ({
  identity: vi.fn<Family>(),
  parameters: vi.fn<Family>(),
  references: vi.fn<Family>(),
  midi: vi.fn<Family>(),
  host: vi.fn<Family>(),
  segments: vi.fn<Family>(),
  narration: vi.fn<NarrationFamily>(),
}));

vi.mock('../../src/validator/semantic-identity.ts', () => ({ identityFindings: families.identity }));
vi.mock('../../src/validator/semantic-parameters.ts', () => ({ parameterFindings: families.parameters }));
vi.mock('../../src/validator/semantic-references.ts', () => ({ referenceFindings: families.references }));
vi.mock('../../src/validator/semantic-midi.ts', () => ({ midiFindings: families.midi }));
vi.mock('../../src/validator/semantic-host.ts', () => ({ hostFindings: families.host }));
vi.mock('../../src/validator/semantic-segments.ts', () => ({ segmentFindings: families.segments }));
vi.mock('../../src/validator/semantic-narration.ts', () => ({ narrationFindings: families.narration }));

const FINDING_FAMILIES = [
  families.identity, families.parameters, families.references, families.midi, families.host, families.segments,
] as const;

beforeEach(() => {
  for (const f of FINDING_FAMILIES) f.mockReset().mockReturnValue([]);
  families.narration.mockReset().mockReturnValue({ findings: [], reviewItems: [] });
});

const snapshot = exampleSnapshot();
const catalog = indexCatalog(snapshot);
const context: ResolvedContext = {
  snapshot,
  snapshotSha256: exampleSnapshotSha256(),
  pluginBuild: examplePluginBuild(),
  hostProfile: HOST_PROFILE,
  runConfiguration: DEFAULT_RUN_CONFIGURATION,
  presentation: { status: 'absent' },
  release: releaseModel(DEFAULT_RUN_CONFIGURATION, undefined),
};

const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });

/**
 * Two segments, each with a timeline defect: segment 0's note ends 1000 ms after its 500 ms end, segment 1's note ends
 * 800 ms after its 200 ms end (both `note_past_segment_end` and `segment_not_ended`). Segment 1 has three actions, so
 * `/segments/1/actions/2` exists.
 */
function twoSegmentFile(): DemoFile {
  const file = oneSegmentFile([note(60, 1500), wait(500)], { targetDurationMs: 3200 });
  const segments = file.segments as Record<string, unknown>[];
  const narration = file.narration as Record<string, unknown>[];
  segments.push({
    id: 'outro', title: 'Outro', purpose: 'Close.', documentationReferences: [{ catalog: 'filter.cutoff' }],
    startTimeMs: 3000, actions: [note(62, 1000), wait(200), marker('end')], narrationSegmentId: 'outro_voice',
  });
  narration.push({ id: 'outro_voice', demoSegmentId: 'outro', text: 'That was the filter.', estimatedDurationMs: 200 });
  return file as unknown as DemoFile;
}

/** `valid` as the gate builds it: no schema finding at or below `ptr`. */
function validExcept(...invalidPointers: readonly string[]): (ptr: string) => boolean {
  return (ptr) => !invalidPointers.some((bad) => bad === ptr || bad.startsWith(`${ptr}/`));
}

function inputOf(doc: unknown, valid = validExcept()): SemanticInput {
  return { doc: doc as DemoFile, catalog, context, valid };
}

function segmentAt(doc: DemoFile, i: number): DemoFile['segments'][number] {
  const s = doc.segments[i];
  if (s === undefined) throw new Error(`no segment ${String(i)}`);
  return s;
}

describe('semanticFindings (plan 3.10, PD8)', () => {
  it('resolves every segment of a file with no schema finding', () => {
    const doc = twoSegmentFile();
    const result = semanticFindings(inputOf(doc));
    expect(result.segments).toEqual([
      resolveSegment(segmentAt(doc, 0), 0, catalog, context.release),
      resolveSegment(segmentAt(doc, 1), 1, catalog, context.release),
    ]);
    expect(result.segments.map((s) => [s.index, s.id, s.durationMs])).toEqual([[0, 'intro', 500], [1, 'outro', 200]]);
  });

  it('includes the timeline findings of each resolved segment', () => {
    const doc = twoSegmentFile();
    const result = semanticFindings(inputOf(doc));
    const expected = [0, 1].flatMap((i) =>
      timelineFindings(resolveSegment(segmentAt(doc, i), i, catalog, context.release), segmentAt(doc, i)));
    expect(expected.map((f) => f.path)).toEqual(expect.arrayContaining(['/segments/0/actions/0', '/segments/1/actions/0']));
    expect(result.findings).toEqual(expected);
  });

  it('skips a segment with a schema finding below it: no resolution and no timeline finding', () => {
    const doc = twoSegmentFile();
    const result = semanticFindings(inputOf(doc, validExcept('/segments/1/actions/2')));
    expect(result.segments.map((s) => s.index)).toEqual([0]);
    expect(result.findings.length).toBeGreaterThan(0);
    expect(result.findings.filter((f) => f.path.startsWith('/segments/1'))).toEqual([]);
    expect(result.findings.every((f) => f.path.startsWith('/segments/0/'))).toBe(true);
    // The families still run, on the segments that resolved.
    for (const f of FINDING_FAMILIES) expect(f.mock.calls[0]?.[0].segments).toBe(result.segments);
  });

  it('returns an empty result for a root that is not a plain object', () => {
    for (const root of [null, [], 'demo', 1, true]) {
      expect(semanticFindings(inputOf(root))).toEqual({ findings: [], reviewItems: [], segments: [] });
    }
    for (const f of [...FINDING_FAMILIES, families.narration]) expect(f).not.toHaveBeenCalled();
  });

  it('resolves nothing when segments is not an array, and still runs the families', () => {
    const doc = { ...twoSegmentFile(), segments: 'none' };
    const result = semanticFindings(inputOf(doc, validExcept('/segments')));
    expect(result.segments).toEqual([]);
    for (const f of [...FINDING_FAMILIES, families.narration]) expect(f).toHaveBeenCalledTimes(1);
  });

  it("returns each family's findings and the narration family's review items", () => {
    const sentinel = (ruleId: RuleId, path: string): Finding =>
      ({ ruleId, severity: 'error', path, allowed: { description: 'sentinel' }, fixHint: 'sentinel', message: ruleId });
    const sentinels: readonly Finding[] = [
      sentinel('plugin_mismatch', '/pluginId'),
      sentinel('unknown_parameter', '/segments/0/actions/0/parameterId'),
      sentinel('unknown_preset', '/segments/0/entry/presetId'),
      sentinel('midi_value_out_of_range', '/segments/0/actions/0/note'),
      sentinel('action_not_supported', '/segments/0/actions/1/type'),
      sentinel('segments_overlap', '/segments/1/startTimeMs'),
    ];
    FINDING_FAMILIES.forEach((f, k) => f.mockReturnValue([sentinels[k] as Finding]));
    const narrationFinding = sentinel('duplicate_id', '/narration/1/id');
    const review: ReviewItem = {
      ruleId: 'needs_review', severity: 'review', path: '/narration/0/needsReview', allowed: { description: 'sentinel' },
      fixHint: 'sentinel', message: 'needs_review', narrationId: 'intro_voice', reason: 'check the wording',
    };
    families.narration.mockReturnValue({ findings: [narrationFinding], reviewItems: [review] });

    const doc = twoSegmentFile();
    const input = inputOf(doc);
    const result = semanticFindings(input);

    for (const s of [...sentinels, narrationFinding]) expect(result.findings).toContain(s);
    expect(result.reviewItems).toEqual([review]);
    expect(result.findings.filter((f) => f.ruleId === 'needs_review')).toEqual([]);

    // One FamilyInput for all seven: the semantic input plus the resolved segments.
    const calls = [...FINDING_FAMILIES, families.narration].map((f) => {
      expect(f).toHaveBeenCalledTimes(1);
      return f.mock.calls[0]?.[0];
    });
    const first = calls[0];
    for (const c of calls) expect(c).toBe(first);
    expect(first?.doc).toBe(doc);
    expect(first?.catalog).toBe(catalog);
    expect(first?.context).toBe(context);
    expect(first?.valid).toBe(input.valid);
    expect(first?.segments).toBe(result.segments);
    expect(result.segments).toHaveLength(2);
  });
});
