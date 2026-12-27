// The Profundum fixture (specs/krate-demo-phase7/plan.md section 7.2 row `validator-profundum.test.ts`; spec FR-071,
// SC-003, PD9; tasks.md T060): a hand-written demo file validated against a byte copy of the committed lane-P6
// snapshot, a mutation table whose rows cover plan section 11's checks 1 to 13, 15 and 16 (check 14 depends only on the
// validation context, FR-071), and PD9's nearest-8 cut over Profundum's 91 parameter IDs.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import { HOST_PROFILE, DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { comparePointers } from '../../src/validator/pointer.ts';
import { ruleOf } from '../../src/validator/rules.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { validateReportShape } from '../../src/validator/schemas.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR, demoBytes } from '../helpers/demo-files.ts';

const PROFUNDUM_DIR = path.join(DEMO_FILES_DIR, 'profundum');
const DEMO_FILE = path.join(PROFUNDUM_DIR, 'demo.json');
const SNAPSHOT_FILE = path.join(PROFUNDUM_DIR, 'plugin-metadata.json');
const PRESENTATION_SNAPSHOT_FILE = path.join(PROFUNDUM_DIR, 'plugin-metadata-presentation.json');
const README_FILE = path.join(PROFUNDUM_DIR, 'README.md');

/** The committed record the snapshot is copied from, and its SHA-256 (spec FR-071, tasks.md T060). */
const SOURCE_RECORD = 'specs/krate-demo-phase6/evidence/records/lane-p6/plugin-metadata.json';
const SOURCE_SHA256 = 'd76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8';

function snapshot(): Snapshot {
  return readSnapshot(SNAPSHOT_FILE);
}

/** SC-003's context: the copied snapshot, its SHA-256, the snapshot's `build` as `pluginBuild`, no `pluginFacts`. */
function profundumContext(): ValidationContext {
  const s = snapshot();
  return {
    snapshot: s,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: s.build.pluginVersion, bundleSha256: s.build.bundleSha256 },
  };
}

/** The stored presentation schema of the second snapshot, with the tab of `page.settings` no longer selectable. */
function schemaWithoutSettingsTab(): unknown {
  const schema = readSnapshot(PRESENTATION_SNAPSHOT_FILE).presentation?.schema;
  if (schema === undefined) throw new Error('the snapshot has no presentation schema');
  return {
    ...schema,
    elements: schema.elements.map((e) => (e.id === 'page.settings' ? { ...e, actions: e.actions.filter((a) => a !== 'select') } : e)),
  };
}

function fixtureBytes(): Uint8Array {
  return new Uint8Array(fs.readFileSync(DEMO_FILE));
}

/** A fresh parsed copy of the fixture, for mutation. */
function fixtureDoc(): Record<string, unknown> {
  return JSON.parse(new TextDecoder().decode(fixtureBytes())) as Record<string, unknown>;
}

const errorsOf = (r: ValidationResult): readonly string[] =>
  r.report.findings.filter((f) => f.severity === 'error').map((f) => `${f.ruleId} ${f.path}`);

// JSON Pointer edits (RFC 6901, without escapes: no key of the fixture holds `~` or `/`).
type Container = Record<string, unknown> | unknown[];

function parentOf(doc: unknown, ptr: string): { readonly parent: Container; readonly key: string } {
  const tokens = ptr.split('/').slice(1);
  const key = tokens.pop();
  if (key === undefined) throw new Error(`pointer ${ptr} names the root`);
  let node: unknown = doc;
  for (const token of tokens) {
    if (typeof node !== 'object' || node === null) throw new Error(`pointer ${ptr} does not resolve at ${token}`);
    node = Array.isArray(node) ? node[Number(token)] : (node as Record<string, unknown>)[token];
  }
  if (typeof node !== 'object' || node === null) throw new Error(`pointer ${ptr} has no container`);
  return { parent: node as Container, key };
}

function setAt(doc: unknown, ptr: string, value: unknown): void {
  const { parent, key } = parentOf(doc, ptr);
  if (Array.isArray(parent)) parent[Number(key)] = value;
  else parent[key] = value;
}

function removeAt(doc: unknown, ptr: string): void {
  const { parent, key } = parentOf(doc, ptr);
  if (Array.isArray(parent)) parent.splice(Number(key), 1);
  else Reflect.deleteProperty(parent, key);
}

/** Inserts into an array before index `key`; `-` appends. */
function insertAt(doc: unknown, ptr: string, value: unknown): void {
  const { parent, key } = parentOf(doc, ptr);
  if (!Array.isArray(parent)) throw new Error(`pointer ${ptr} is not inside an array`);
  if (key === '-') parent.push(value);
  else parent.splice(Number(key), 0, value);
}

interface Mutation {
  readonly name: string;
  readonly planCheck: number;   // plan section 11 check
  readonly mutate: (doc: Record<string, unknown>) => void;
  readonly rule: RuleId;
  readonly presentationSchema?: () => unknown;   // none: the first snapshot stores no schema
}

// The fixture's layout the rows edit (demo.json): segment 0 `the_mass` (entry preset; 0 play_pattern, 1 ramp of
// macro.mass, 2 wait 2000, 3 play_note 36, 4 sweep of core.edge, 5 wait, 6 capture_marker), segment 1 `bass_morph`
// (0 instant set of morph.edit_target, 1 ramp of macro.morph_position, 2 play_chord, 3 wait 2000, 4 play_events,
// 5 instant set of morph.mod_amount, 6 ramp of morph.mod_amount, 7 wait), segment 2 `glide_line` (0 load_preset,
// 1 wait 300, 2 ramp of note.portamento, 3 play_note 36, 4 wait 1000, 5 play_note 43, 6 wait 2700).
const MUTATIONS: readonly Mutation[] = [
  // Check 1.
  { name: 'segment purpose removed', planCheck: 1, rule: 'schema_violation',
    mutate: (d) => { removeAt(d, '/segments/0/purpose'); } },
  { name: '"type": "parameter"', planCheck: 1, rule: 'noncanonical_name',
    mutate: (d) => { setAt(d, '/segments/0/actions/1/type', 'parameter'); } },
  { name: 'schemaVersion 2', planCheck: 1, rule: 'schema_version_unsupported',
    mutate: (d) => { setAt(d, '/schemaVersion', 2); } },
  // Check 2.
  { name: 'another plugin ID', planCheck: 2, rule: 'plugin_mismatch',
    mutate: (d) => { setAt(d, '/pluginId', 'profundm'); } },
  { name: 'a newer major version', planCheck: 2, rule: 'plugin_version_incompatible',
    mutate: (d) => { setAt(d, '/pluginVersion', '2.0.0.0'); } },
  // Check 3.
  { name: 'unknown parameter', planCheck: 3, rule: 'unknown_parameter',
    mutate: (d) => { setAt(d, '/segments/0/actions/1/parameterId', 'macro.mas'); } },
  // Check 4: no Profundum parameter is read-only; morph.edit_target is the one that is not automatable.
  { name: 'ramp of morph.edit_target', planCheck: 4, rule: 'ramp_not_automatable',
    mutate: (d) => { setAt(d, '/segments/1/actions/0/rampDurationMs', 500); } },
  // Check 5.
  { name: 'ramp target 1.5', planCheck: 5, rule: 'value_out_of_range',
    mutate: (d) => { setAt(d, '/segments/1/actions/1/value', 1.5); } },
  // Check 6.
  { name: 'morph.edit_target 0.5', planCheck: 6, rule: 'not_a_step_value',
    mutate: (d) => { setAt(d, '/segments/1/actions/0/value', 0.5); } },
  { name: 'ramp of global.voice_mode', planCheck: 6, rule: 'ramp_on_stepped_parameter',
    mutate: (d) => { setAt(d, '/segments/2/actions/2/parameterId', 'global.voice_mode'); setAt(d, '/segments/2/actions/2/value', 1); } },
  // Check 7.
  { name: 'unknown entry preset', planCheck: 7, rule: 'unknown_preset',
    mutate: (d) => { setAt(d, '/segments/0/entry/presetId', 'preset.sub.heavy_mas'); } },
  { name: 'unknown load_preset', planCheck: 7, rule: 'unknown_preset',
    mutate: (d) => { setAt(d, '/segments/2/actions/0/presetId', 'preset.resonant.glide'); } },
  // Check 8.
  { name: 'select_page of an unknown page', planCheck: 8, rule: 'unknown_page',
    mutate: (d) => { insertAt(d, '/segments/2/actions/-', { type: 'select_page', pageId: 'page.mian' }); } },
  // Check 9.
  { name: 'select_page of a known page without a presentation schema', planCheck: 9, rule: 'presentation_unavailable',
    mutate: (d) => { insertAt(d, '/segments/2/actions/-', { type: 'select_page', pageId: 'page.main' }); } },
  { name: 'select_page of a page without a tab', planCheck: 9, rule: 'action_not_supported', presentationSchema: schemaWithoutSettingsTab,
    mutate: (d) => { insertAt(d, '/segments/2/actions/-', { type: 'select_page', pageId: 'page.settings' }); } },
  { name: 'presentation action without a presentation schema', planCheck: 9, rule: 'presentation_unavailable',
    mutate: (d) => { insertAt(d, '/segments/2/actions/-', { type: 'presentation', action: 'clear_all_highlights' }); } },
  // Check 10.
  { name: 'note 128', planCheck: 10, rule: 'midi_value_out_of_range',
    mutate: (d) => { setAt(d, '/segments/0/actions/3/note', 128); } },
  { name: 'unknown pattern', planCheck: 10, rule: 'unknown_pattern',
    mutate: (d) => { setAt(d, '/segments/0/actions/0/patternId', 'pattern.low_octave_wlak'); } },
  // Check 11.
  { name: 'play_events note-off removed', planCheck: 11, rule: 'missing_note_off',
    mutate: (d) => { removeAt(d, '/segments/1/actions/4/events/1'); } },
  { name: 'note past the segment end', planCheck: 11, rule: 'note_past_segment_end',
    mutate: (d) => { setAt(d, '/segments/2/actions/5/durationMs', 5000); } },
  // Check 12. The DS6 row: an instant set of morph.edit_target (not automatable, clears every known start) at cursor 0,
  // while the ramp of macro.mass that starts there earlier in file order runs to 1500 ms.
  { name: 'DS6 set of morph.edit_target while a ramp of another parameter runs', planCheck: 12,
    rule: 'transition_crosses_state_change',
    mutate: (d) => { insertAt(d, '/segments/0/actions/2', { type: 'set_parameter', parameterId: 'morph.edit_target', value: 1 }); } },
  { name: 'instant set of a ramping parameter', planCheck: 12, rule: 'contradictory_parameter',
    mutate: (d) => { insertAt(d, '/segments/0/actions/2', { type: 'set_parameter', parameterId: 'macro.mass', value: 0.4 }); } },
  { name: 'note 100 ms after load_preset', planCheck: 12, rule: 'settle_too_short',
    mutate: (d) => { setAt(d, '/segments/2/actions/1/durationMs', 100); } },
  { name: 'marker used twice', planCheck: 12, rule: 'duplicate_marker',
    mutate: (d) => { insertAt(d, '/segments/0/actions/-', { type: 'capture_marker', marker: 'mass_heavy' }); } },
  { name: 'release past the final cursor', planCheck: 12, rule: 'segment_not_ended',
    mutate: (d) => { setAt(d, '/segments/2/actions/6/durationMs', 1000); } },
  { name: 'segments overlap', planCheck: 12, rule: 'segments_overlap',
    mutate: (d) => { setAt(d, '/segments/1/startTimeMs', 5000); } },
  { name: 'ramp past the segment end', planCheck: 12, rule: 'transition_past_segment_end',
    mutate: (d) => { setAt(d, '/segments/1/actions/6/rampDurationMs', 4000); } },
  // Check 13.
  { name: 'wait of 60001 ms', planCheck: 13, rule: 'duration_out_of_limits',
    mutate: (d) => { setAt(d, '/segments/0/actions/2/durationMs', 60001); } },
  // Check 15.
  { name: 'segment names no narration entry', planCheck: 15, rule: 'unknown_narration_segment',
    mutate: (d) => { setAt(d, '/segments/0/narrationSegmentId', 'the_mass_vo'); } },
  { name: 'marker named con', planCheck: 15, rule: 'unsafe_key',
    mutate: (d) => { setAt(d, '/segments/0/actions/6/marker', 'con'); } },
  // Check 16.
  { name: 'unknown catalog reference', planCheck: 16, rule: 'unknown_reference',
    mutate: (d) => { setAt(d, '/segments/0/documentationReferences/0/catalog', 'feature.the_mas'); } },
];

/** Validates one mutated copy of the fixture under SC-003's context. */
function validateMutation(row: Mutation): ValidationResult {
  const doc = fixtureDoc();
  row.mutate(doc);
  const schema = row.presentationSchema?.();
  return validateDemo(demoBytes(doc), { ...profundumContext(), ...(schema === undefined ? {} : { presentationSchema: schema }) });
}

describe('SC-003 the Profundum fixture', () => {
  it('SC-003 the Profundum fixture is valid', () => {
    const result = validateDemo(fixtureBytes(), profundumContext());
    expect(validateReportShape(result.report)).toEqual([]);
    expect(errorsOf(result)).toEqual([]);
    expect(result.report.valid).toBe(true);
    expect(result.validated).toBeDefined();
    expect(result.report.conditionsNotChecked).toEqual(['plugin_has_no_audio_output', 'plugin_has_no_event_input', 'release_tail']);
    expect(result.report.snapshot).toMatchObject({ pluginId: 'profundum', pluginVersion: '1.1.3.1' });
    // The default run configuration and host profile: the context sets neither.
    expect(result.report.runConfiguration).toEqual(DEFAULT_RUN_CONFIGURATION);
    expect(HOST_PROFILE.sampleRates).toContain(result.report.runConfiguration.sampleRate);
  });

  it('README names the lane-P6 record and its SHA-256, and the copy hashes to it', () => {
    const readme = fs.readFileSync(README_FILE, 'utf8');
    expect(readme).toContain(SOURCE_RECORD);
    expect(readme).toContain(SOURCE_SHA256);
    expect(sha256Hex(fs.readFileSync(SNAPSHOT_FILE))).toBe(SOURCE_SHA256);
  });

  it('FR-071 fixture contents', () => {
    const doc = JSON.parse(new TextDecoder().decode(fixtureBytes())) as DemoFile;
    const catalog = indexCatalog(snapshot());
    const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined);
    const report = validateDemo(fixtureBytes(), profundumContext()).report;

    expect(doc.segments.length).toBeGreaterThanOrEqual(3);
    expect(doc.segments.some((s) => s.entry?.presetId !== undefined)).toBe(true);

    const actions = doc.segments.flatMap((s) => s.actions);
    const continuous = (id: string): boolean => catalog.parameters.get(id)?.type === 'continuous';
    expect(actions.some((a) => a.type === 'set_parameter' && a.parameterId === 'morph.edit_target' && a.rampDurationMs === undefined))
      .toBe(true);
    expect(actions.some((a) => a.type === 'set_parameter' && a.rampDurationMs !== undefined && continuous(a.parameterId))).toBe(true);
    expect(actions.some((a) => a.type === 'sweep_parameter' && continuous(a.parameterId))).toBe(true);

    // A ramp after the morph.edit_target set, with no instant set of its parameter since, resolves run-time (DS6).
    const runTimeAfterEditTarget = doc.segments.some((source, i) => {
      const { transitions } = resolveSegment(source, i, catalog, release);
      const setIndex = transitions.findIndex((t) => t.kind === 'immediate' && t.parameterId === 'morph.edit_target');
      if (setIndex < 0) return false;
      return transitions.slice(setIndex + 1).some((t, k) => t.kind === 'ramp' && t.parameterId !== 'morph.edit_target'
        && t.fromAtRunTime && !('from' in t)
        && !transitions.slice(setIndex + 1, setIndex + 1 + k).some((x) => x.kind === 'immediate' && x.parameterId === t.parameterId));
    });
    expect(runTimeAfterEditTarget).toBe(true);

    const midi = (name: string): number => actions.filter((a) => a.type === 'midi' && a.action === name).length;
    expect(midi('play_note')).toBeGreaterThanOrEqual(1);
    expect(midi('play_chord')).toBeGreaterThanOrEqual(1);
    expect(midi('play_events')).toBeGreaterThanOrEqual(1);
    expect(actions.some((a) => a.type === 'midi' && a.action === 'play_pattern' && a.patternId === 'pattern.low_octave_walk')).toBe(true);

    expect(report.outline.some((s) => s.markers.some((m) => m.holdable))).toBe(true);
    expect(doc.narration.some((n) => n.needsReview !== undefined)).toBe(true);
    expect(report.reviewItems.map((r) => r.ruleId)).toContain('needs_review');

    const references = [
      ...doc.segments.flatMap((s) => s.documentationReferences),
      ...doc.narration.flatMap((n) => n.references ?? []),
    ];
    expect(references.some((r) => r.catalog !== undefined)).toBe(true);
    expect(references.some((r) => r.manual !== undefined)).toBe(true);
  });
});

describe('SC-003 mutations', () => {
  it.each(MUTATIONS.map((row) => [row.name, row] as const))('SC-003 mutation: %s', (_name, row) => {
    expect(row.planCheck, `${row.rule} is a plan check ${String(row.planCheck)} rule`).toBe(ruleOf(row.rule).planCheck);
    const result = validateMutation(row);
    expect(result.report.valid).toBe(false);
    expect(result.validated).toBeUndefined();
    expect(result.report.findings.filter((f) => f.severity === 'error').map((f) => f.ruleId)).toContain(row.rule);
  });

  it('Phase 25 FR-018: a controlChange and a pitchBend event are not refused for their type', () => {
    const doc = fixtureDoc();
    insertAt(doc, '/segments/1/actions/4/events/1', { timeMs: 500, type: 'pitchBend', channel: 0, value: 8192 });
    insertAt(doc, '/segments/1/actions/4/events/1', { timeMs: 500, type: 'controlChange', channel: 0, controller: 1, value: 0 });
    const { findings } = validateDemo(demoBytes(doc), profundumContext()).report;
    const atType = /^\/segments\/1\/actions\/4\/events\/[12]\/type$/;
    expect(findings.filter((f) => f.ruleId === 'schema_violation' || atType.test(f.path))).toEqual([]);
  });

  it('SC-003 mutation coverage: the rows\' planCheck set equals {1..13, 15, 16}', () => {
    const covered = [...new Set(MUTATIONS.map((row) => row.planCheck))].sort((a, b) => a - b);
    expect(covered).toEqual([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16]);
  });

  it('FR-071 required rows', () => {
    const rowsOf = (planCheck: number, rule: RuleId): readonly Mutation[] =>
      MUTATIONS.filter((row) => row.planCheck === planCheck && row.rule === rule);

    // Check 8: an unknown pageId gives unknown_page alone (krate-demo-phase12 FR-023, PD8).
    const page = rowsOf(8, 'unknown_page');
    expect(page.length).toBeGreaterThanOrEqual(1);
    for (const row of page) {
      const errors = validateMutation(row).report.findings.filter((f) => f.severity === 'error').map((f) => f.ruleId);
      expect(errors).toEqual(['unknown_page']);
    }

    // Check 9's two rows.
    for (const rule of ['action_not_supported', 'presentation_unavailable'] as const) {
      expect(rowsOf(9, rule).length, `check 9 ${rule}`).toBeGreaterThanOrEqual(1);
    }
    const knownPage = rowsOf(9, 'action_not_supported');
    for (const row of knownPage) {
      expect(validateMutation(row).report.findings.map((f) => f.ruleId)).not.toContain('unknown_page');
    }

    // Check 12's DS6 row: an instant set of morph.edit_target while a ramp of another parameter runs.
    const ds6 = rowsOf(12, 'transition_crosses_state_change');
    expect(ds6.length).toBeGreaterThanOrEqual(1);
    const catalog = indexCatalog(snapshot());
    const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined);
    const crossesWithRamp = ds6.some((row) => {
      const doc = fixtureDoc();
      row.mutate(doc);
      return (doc as unknown as DemoFile).segments.some((source, i) => {
        const s = resolveSegment(source, i, catalog, release);
        return s.transitions.some((set) => set.kind === 'immediate' && set.parameterId === 'morph.edit_target'
          && s.transitions.some((r) => r.kind === 'ramp' && r.parameterId !== 'morph.edit_target'
            && set.startMs < r.endMs
            && (r.startMs < set.startMs || (r.startMs === set.startMs && comparePointers(r.path, set.path) < 0))));
      });
    });
    expect(crossesWithRamp).toBe(true);
  });
});

describe('PD9', () => {
  it('PD9 the nearest-8 cut on 91 parameters', () => {
    expect(snapshot().authoring.parameters).toHaveLength(91);
    const doc = fixtureDoc();
    setAt(doc, '/segments/1/actions/0/parameterId', 'morph.edit_targt');
    const { report } = validateDemo(demoBytes(doc), profundumContext());
    const found = report.findings.find((f) => f.ruleId === 'unknown_parameter' && f.path === '/segments/1/actions/0/parameterId');
    expect(found?.value).toBe('morph.edit_targt');
    // Distances 1, 8, 8, 9, 9, 9, 9, 10; ties in ordinal order (plan section 7.2).
    expect(found?.allowed).toEqual({
      values: [
        'morph.edit_target', 'morph.mod_attack', 'morph.ramp_time', 'morph.mod_amount', 'morph.mod_decay',
        'morph.mod_source', 'morph.mod_sustain', 'core.edge',
      ],
      more: 83,
    });
  });
});
