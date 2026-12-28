// The reference demo files (specs/krate-demo-phase10/spec.md FR-064 to FR-066, DS14; plan section 3.14 "The FR-066
// test" and section 7.3 row FR-064 to FR-066; tasks.md T043): the Profundum and fixture reference projects under
// tests/fixtures/demo-files/. Each validates with 0 errors against its committed snapshot, its run configuration reads
// ok, and the Profundum file places its one live preset load inside the silence its README's table shows.
// And the committed snapshots with a presentation schema (specs/krate-demo-phase12/spec.md FR-059, FR-067; tasks.md T040).
// And the committed Seraphis snapshot against its README and the sidecar it was made from
// (specs/krate-demo-phase18/spec.md FR-008, SC-003; tasks.md T083).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readRunConfiguration } from '../../src/engine/run-configuration.ts';
import type { RunConfigurationFile } from '../../src/engine/run-configuration.ts';
import { presentationProblems } from '../../src/metadata/presentation-check.ts';
import { byKey, readSidecar } from '../../src/metadata/sidecar.ts';
import type { LoadedSidecar } from '../../src/metadata/sidecar.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { comparePointers } from '../../src/validator/pointer.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
/** Lane C9's take table: its Profundum `seeds` entry is the seed the reference run configuration copies (:58-61). */
const LANE_C9_TAKES = path.join(REPO_ROOT, 'specs', 'krate-demo-phase9', 'evidence', 'lane-c9-takes.json');

interface ReferenceDir {
  readonly name: 'profundum-reference' | 'fixture-reference';
  readonly dir: string;
  /** Profundum's is the lane-P6 copy beside the Phase 7 fixture; the fixture's is its own (FR-066). */
  readonly snapshotFile: string;
}

const PROFUNDUM: ReferenceDir = {
  name: 'profundum-reference',
  dir: path.join(DEMO_FILES_DIR, 'profundum-reference'),
  snapshotFile: path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json'),
};
const FIXTURE: ReferenceDir = {
  name: 'fixture-reference',
  dir: path.join(DEMO_FILES_DIR, 'fixture-reference'),
  snapshotFile: path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'),
};

/** The Phase 7 fixture directory: the snapshot without a presentation schema, and the one with it. */
const PROFUNDUM_DIR = path.join(DEMO_FILES_DIR, 'profundum');
const PROFUNDUM_WITH_SCHEMA = path.join(PROFUNDUM_DIR, 'plugin-metadata-presentation.json');

/** DS14's entry values (plan section 3.14): Motion Source Off, Motion Depth 0 %, Cycle Retrigger On, Morph Mod Source Off. */
const DS14_VALUES: Readonly<Record<string, number>> = {
  'motion.source': 0,
  'field.motion_depth': 0,
  'motion.cycle_retrigger': 1,
  'morph.mod_source': 0,
};

/** Fails naming the path when the snapshot is absent (plan section 3.14 "The FR-066 test"). */
function snapshotBytes(ref: ReferenceDir): Buffer {
  if (!fs.existsSync(ref.snapshotFile)) throw new Error(`${ref.name}: the snapshot ${ref.snapshotFile} is missing`);
  return fs.readFileSync(ref.snapshotFile);
}

function snapshotOf(ref: ReferenceDir): Snapshot {
  snapshotBytes(ref);
  return readSnapshot(ref.snapshotFile);
}

function fileIn(ref: ReferenceDir, name: string): string {
  const file = path.join(ref.dir, name);
  if (!fs.existsSync(file)) throw new Error(`${ref.name}: ${file} is missing`);
  return file;
}

function demoOf(ref: ReferenceDir): DemoFile {
  return JSON.parse(fs.readFileSync(fileIn(ref, 'demo.json'), 'utf8')) as DemoFile;
}

function readmeOf(ref: ReferenceDir): string {
  return fs.readFileSync(fileIn(ref, 'README.md'), 'utf8');
}

async function configurationOf(ref: ReferenceDir): Promise<RunConfigurationFile> {
  fileIn(ref, 'run-configuration.json');
  const read = await readRunConfiguration(ref.dir);
  if (!read.ok) throw new Error(`${ref.name}: ${read.path} ${read.reason} ${read.pointer ?? ''} ${read.message}`);
  return read.configuration;
}

/** `validateDemo` with the snapshot, its hash, its `build` as the plugin build, the reference `process`, no facts. */
async function validate(ref: ReferenceDir): Promise<ValidationResult> {
  const bytes = snapshotBytes(ref);
  const snapshot = snapshotOf(ref);
  const configuration = await configurationOf(ref);
  return validateDemo(new Uint8Array(fs.readFileSync(fileIn(ref, 'demo.json'))), {
    snapshot,
    snapshotSha256: sha256Hex(bytes),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: configuration.process,
  });
}

const errorsOf = (r: ValidationResult): readonly string[] =>
  r.report.findings.filter((f) => f.severity === 'error').map((f) => `${f.ruleId} ${f.path}: ${f.message}`);

/** The README's `Snapshot SHA-256: \`<hex>\`` line. */
function readmeSha256(readme: string): string | undefined {
  return /Snapshot SHA-256: `([0-9a-f]{64})`/.exec(readme)?.[1];
}

/** Every parameter ID a segment's entry or actions name. */
function parameterIdsOf(doc: DemoFile): readonly string[] {
  return doc.segments.flatMap((s) => [
    ...(s.entry?.parameters ?? []).map((p) => p.parameterId),
    ...s.actions.flatMap((a) => (a.type === 'set_parameter' || a.type === 'sweep_parameter' ? [a.parameterId] : [])),
  ]);
}

const isMidi = (a: DemoFileAction, action: string): boolean => a.type === 'midi' && a.action === action;

describe.each([PROFUNDUM, FIXTURE])('FR-066 $name', (ref) => {
  it('the snapshot exists and hashes as the README states', () => {
    const hash = sha256Hex(snapshotBytes(ref));
    expect(readmeSha256(readmeOf(ref)), `${ref.name}/README.md: no "Snapshot SHA-256" line`).toBe(hash);
  });

  it('demo.json validates with 0 errors against the snapshot', async () => {
    const result = await validate(ref);
    expect(errorsOf(result)).toEqual([]);
    expect(result.report.valid).toBe(true);
    expect(result.validated).toBeDefined();
  });

  it('run-configuration.json reads ok with the default process', async () => {
    const configuration = await configurationOf(ref);
    expect(configuration.process).toEqual(DEFAULT_RUN_CONFIGURATION);
    expect(configuration.retries).toBe(1);
    expect(configuration.audibleWindowMs).toBe(250);
  });
});

describe('FR-064 the Profundum reference', () => {
  it('names Profundum at the snapshot version', () => {
    const doc = demoOf(PROFUNDUM);
    expect(doc.pluginId).toBe('profundum');
    expect(doc.pluginVersion).toBe(snapshotOf(PROFUNDUM).build.pluginVersion);
  });

  it('carries every action kind FR-064 lists', () => {
    const doc = demoOf(PROFUNDUM);
    const actions = doc.segments.flatMap((s) => s.actions);
    expect(doc.segments.length).toBeGreaterThanOrEqual(3);
    expect(actions.some((a) => a.type === 'set_parameter' && a.rampDurationMs === undefined)).toBe(true);
    expect(actions.some((a) => a.type === 'set_parameter' && a.rampDurationMs !== undefined)).toBe(true);
    expect(actions.some((a) => a.type === 'sweep_parameter')).toBe(true);
    expect(actions.some((a) => a.type === 'wait')).toBe(true);
    expect(actions.some((a) => isMidi(a, 'play_note'))).toBe(true);
    expect(actions.some((a) => isMidi(a, 'play_pattern') || isMidi(a, 'play_chord'))).toBe(true);
    expect(doc.segments.some((s) => s.entry?.presetId !== undefined)).toBe(true);
    expect(doc.segments.some((s) => (s.entry?.parameters ?? []).length > 0)).toBe(true);
    expect(actions.filter((a) => a.type === 'load_preset')).toHaveLength(1);
  });

  it('DS14: the four values are in every entry', () => {
    for (const segment of demoOf(PROFUNDUM).segments) {
      const entry = new Map((segment.entry?.parameters ?? []).map((p) => [p.parameterId, p.value] as const));
      for (const [id, value] of Object.entries(DS14_VALUES)) {
        expect(entry.get(id), `${segment.id} entry ${id}`).toBe(value);
      }
    }
  });

  it('DS14: the live load lies in silence, the four values are set again after it, and the README shows the window', async () => {
    const doc = demoOf(PROFUNDUM);
    const catalog = indexCatalog(snapshotOf(PROFUNDUM));
    const { process } = await configurationOf(PROFUNDUM);
    const release = releaseModel(process, undefined);
    // Stage 1 has no plugin facts, so the release is the allowance (plan section 3.14 "Release used ...").
    expect(release.releaseMs).toBe(LIMITS.releaseAllowanceMs);

    const resolved = doc.segments.map((s, i) => resolveSegment(s, i, catalog, release));
    const withLoad = resolved.filter((r) => r.clears.some((c) => c.kind === 'load_preset'));
    expect(withLoad).toHaveLength(1);
    const seg = withLoad[0];
    if (seg === undefined) throw new Error('no segment holds the load');
    const load = seg.clears.find((c) => c.kind === 'load_preset');
    if (load === undefined) throw new Error('no load');
    const loadAt = load.atMs;
    expect(loadAt).toBeGreaterThan(0); // mid-segment

    const earlierNotes = seg.notes.filter((n) => n.onMs < loadAt);
    const earlierTransitions = seg.transitions.filter((t) => t.startMs < loadAt);
    const laterNotes = seg.notes.filter((n) => n.onMs >= loadAt);
    expect(earlierNotes.length).toBeGreaterThan(0);
    expect(laterNotes.length).toBeGreaterThan(0);
    for (const n of earlierNotes) expect(n.offMs + LIMITS.releaseAllowanceMs, n.path).toBeLessThan(loadAt);
    for (const t of earlierTransitions) expect(t.endMs, t.path).toBeLessThan(loadAt);

    const lastNoteOff = Math.max(...earlierNotes.map((n) => n.offMs));
    const silentFrom = Math.max(...earlierNotes.map((n) => n.soundsUntilMs));
    const lastTransitionEnd = Math.max(...earlierTransitions.map((t) => t.endMs));
    const nextNote = Math.min(...laterNotes.map((n) => n.onMs));
    expect(nextNote).toBeGreaterThanOrEqual(loadAt + LIMITS.settleMs);

    // The four values again, instant sets after the load in file order and before the next note.
    const resets = seg.transitions.filter((t) =>
      t.kind === 'immediate' && comparePointers(t.path, load.path) > 0 && t.startMs >= loadAt && t.startMs < nextNote);
    for (const [id, value] of Object.entries(DS14_VALUES)) {
      expect(resets.find((t) => t.parameterId === id)?.value, `${seg.id} set of ${id} after the load`).toBe(value);
    }

    // The README's table (plan section 3.14 "The silent window of j3").
    const readme = readmeOf(PROFUNDUM);
    const cell = (label: string): number => {
      const row = readme.split('\n').find((line) => line.startsWith(`| ${label} |`));
      if (row === undefined) throw new Error(`README.md: no "${label}" row`);
      const value = row.split('|')[2] ?? '';
      const match = /\*\*(\d+)\*\*/.exec(value) ?? /(\d+)/.exec(value);
      if (match?.[1] === undefined) throw new Error(`README.md: no number in the "${label}" row`);
      return Number(match[1]);
    };
    expect(cell('last earlier note-off')).toBe(lastNoteOff);
    expect(cell('plus the release allowance')).toBe(silentFrom);
    expect(cell('last earlier transition end')).toBe(lastTransitionEnd);
    expect(cell("the load's cursor")).toBe(loadAt);
    expect(cell("the next note's start")).toBe(nextNote);
    expect(readme).toContain(`settle end ${String(loadAt + LIMITS.settleMs)}`);
    expect(readme).toContain(`\`[${String(silentFrom)}, ${String(nextNote)})\``);

    // The Amp Release of the preset in effect before the load fits inside the window (plan section 3.14).
    expect(readme).toContain('tools/profundum_preset_defs.h:1643');
    const ampRelease = /Amp Release of `([a-z0-9_.]+)`: \*\*(\d+) ms\*\*/.exec(readme);
    expect(ampRelease?.[1]).toBe(seg.entry.presetId);
    expect(lastNoteOff + Number(ampRelease?.[2])).toBeLessThanOrEqual(loadAt);
  });

  it('run-configuration.json: video 960 x 600 and lane C9 seeds member for member', async () => {
    const configuration = await configurationOf(PROFUNDUM);
    expect(configuration.capture.videoSize).toEqual({ width: 960, height: 600 });
    const takes = JSON.parse(fs.readFileSync(LANE_C9_TAKES, 'utf8')) as {
      readonly plugins: readonly { readonly key: string; readonly seeds?: unknown }[];
    };
    const laneSeeds = takes.plugins.find((p) => p.key === 'profundum')?.seeds;
    expect(laneSeeds).toBeDefined();
    expect(configuration.seeds).toEqual(laneSeeds);
  });
});

describe('FR-065 the fixture reference', () => {
  it('names the fixture at the snapshot version and README states it', () => {
    const doc = demoOf(FIXTURE);
    const snapshot = snapshotOf(FIXTURE);
    expect(doc.pluginId).toBe(snapshot.plugin.id);
    expect(doc.pluginVersion).toBe(snapshot.build.pluginVersion);
    expect(readmeOf(FIXTURE)).toContain(`\`${snapshot.build.pluginVersion}\``);
  });

  it('uses only output.gain and notes, in two or more segments', () => {
    const doc = demoOf(FIXTURE);
    expect(doc.segments.length).toBeGreaterThanOrEqual(2);
    expect(new Set(parameterIdsOf(doc))).toEqual(new Set(['output.gain']));
    const actions = doc.segments.flatMap((s) => s.actions);
    const allowed = new Set(['set_parameter', 'sweep_parameter', 'wait', 'midi', 'capture_marker']);
    for (const a of actions) expect(allowed.has(a.type), a.type).toBe(true);
    expect(actions.some((a) => a.type === 'midi')).toBe(true);
    expect(doc.segments.every((s) => s.entry?.presetId === undefined)).toBe(true);
  });

  it('run-configuration.json: video 600 x 400 and no seeds', async () => {
    const configuration = await configurationOf(FIXTURE);
    expect(configuration.capture.videoSize).toEqual({ width: 600, height: 400 });
    expect(configuration.seeds).toBeUndefined();
  });
});

describe('Phase 12 FR-059, FR-067 the snapshots with a presentation schema', () => {
  it('the fixture snapshot stores the schema, and its two pages are the two tabs', () => {
    const snapshot = snapshotOf(FIXTURE);
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the fixture snapshot has no presentation schema');
    expect(presentationProblems(presentation, snapshot)).toEqual([]);
    expect(presentation.schema.pluginId).toBe('fixture');
    expect(presentation.schema.schemaRevision).toBe(3);
    expect(presentation.schema.elements).toHaveLength(9);
    const tabs = presentation.schema.elements.filter((e) => e.type === 'tab').map((e) => e.id);
    expect(tabs).toEqual(['main.controls_tab', 'main.about_tab']);
    // A snapshot sorts its pages by ID; the elements keep the plugin's order.
    expect(snapshot.authoring.pages.map((p) => p.id)).toEqual(tabs.toSorted());
  });

  it('the second Profundum snapshot hashes as its README states, and its schema has no problem', () => {
    const readme = fs.readFileSync(path.join(PROFUNDUM_DIR, 'README.md'), 'utf8');
    const stated = /`plugin-metadata-presentation\.json`[^]*?SHA-256\s+`([0-9a-f]{64})`/.exec(readme)?.[1];
    expect(sha256Hex(fs.readFileSync(PROFUNDUM_WITH_SCHEMA))).toBe(stated);

    const snapshot = readSnapshot(PROFUNDUM_WITH_SCHEMA);
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the second Profundum snapshot has no presentation schema');
    expect(presentationProblems(presentation, snapshot)).toEqual([]);
    expect(presentation.schema.elements).toHaveLength(275);
  });

  it('the first Profundum snapshot stays the one without a schema', () => {
    expect(snapshotOf(PROFUNDUM).presentation).toBeUndefined();
  });
});

describe('Phase 18 FR-008, SC-003 the committed Seraphis snapshot', () => {
  const dir = path.join(DEMO_FILES_DIR, 'seraphis');
  const snapshotFile = path.join(dir, 'plugin-metadata.json');
  const sidecarFile = path.join(REPO_ROOT, 'plugins', 'seraphis', 'demo', 'metadata.json');

  /** What the authoring view takes from the sidecar; the names, categories and displays come from the plugin. */
  const authoredIn = ({ authoring }: Snapshot) => ({
    parameters: authoring.parameters.map(({ id, description, page, section, relatedParameterIds, documentationSectionIds }) =>
      ({ id, description, page, section, relatedParameterIds, documentationSectionIds })),
    pages: authoring.pages,
    features: authoring.features,
    presets: authoring.presets.map(({ id, description, tags, useCases }) => ({ id, description, tags, useCases })),
    scenarioHints: authoring.scenarioHints,
    pronunciation: authoring.pronunciation,
    coveredElements: authoring.coveredElements,
  });

  /** The same members from the sidecar, in the order the generator writes them (snapshot.ts, generate.ts). */
  const authoredBy = ({ sidecar }: LoadedSidecar): ReturnType<typeof authoredIn> => ({
    parameters: sidecar.parameters.toSorted(byKey((p) => p.vstId))
      .map(({ id, description, page, section, relatedParameterIds, documentationSectionIds }) =>
        ({ id, description, page, section, relatedParameterIds, documentationSectionIds })),
    pages: sidecar.pages.toSorted(byKey((p) => p.id)),
    features: sidecar.features.toSorted(byKey((f) => f.id)),
    presets: sidecar.presets.toSorted(byKey((p) => p.id))
      .map(({ id, description, tags, useCases }) => ({ id, description, tags, useCases })),
    scenarioHints: sidecar.scenarioHints.toSorted(byKey((h) => h.id)),
    pronunciation: sidecar.pronunciation?.toSorted(byKey((e) => e.term)),
    coveredElements: sidecar.coveredElements?.toSorted(byKey((c) => c.panelId)),
  });

  it('hashes as its README states', () => {
    const stated = readmeSha256(fs.readFileSync(path.join(dir, 'README.md'), 'utf8'));
    expect(sha256Hex(fs.readFileSync(snapshotFile))).toBe(stated);
  });

  it('reads as version 1 with 107 parameters, 42 presets and 245 elements, and its schema has no problem', () => {
    const snapshot = readSnapshot(snapshotFile);
    expect(snapshot.schemaVersion).toBe(1);
    expect(snapshot.authoring.parameters).toHaveLength(107);
    expect(snapshot.adapter.parameters).toHaveLength(107);
    expect(snapshot.authoring.presets).toHaveLength(42);
    expect(snapshot.adapter.presets).toHaveLength(42);
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the Seraphis snapshot has no presentation schema');
    expect(presentationProblems(presentation, snapshot)).toEqual([]);
    expect(presentation.schema.elements).toHaveLength(245);
  });

  it('was made from the committed sidecar: the same content hash and the same authored members', () => {
    const snapshot = readSnapshot(snapshotFile);
    const loaded = readSidecar(sidecarFile);
    expect(snapshot.sources.sidecarSha256).toBe(loaded.sha256);
    expect(snapshot.authoring.pronunciation).toBeDefined();
    expect(snapshot.authoring.coveredElements).toBeDefined();
    expect(authoredIn(snapshot)).toEqual(authoredBy(loaded));
  });

  it('one changed description is seen', () => {
    const snapshot = readSnapshot(snapshotFile);
    const presets = snapshot.authoring.presets.map((p, i) => (i === 0 ? { ...p, description: 'changed' } : p));
    const planted: Snapshot = { ...snapshot, authoring: { ...snapshot.authoring, presets } };
    expect(authoredIn(planted)).not.toEqual(authoredBy(readSidecar(sidecarFile)));
  });
});
