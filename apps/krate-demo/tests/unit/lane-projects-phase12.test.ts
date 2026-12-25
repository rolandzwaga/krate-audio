// The demo files of lane C12 (specs/krate-demo-phase12/plan.md section 10 "Demo files"; tasks.md T080; spec SC-025 to
// SC-028): each file under specs/krate-demo-phase12/evidence/projects/ validates against its committed snapshot, and its
// compiled timeline has the content the lane's checks need, so a file that proves nothing is found before the desktop is used.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { beforeAll, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledSegment, LiveAction } from '../../src/engine/compile.ts';
import { readRunConfiguration } from '../../src/engine/run-configuration.ts';
import type { RunConfigurationFile } from '../../src/engine/run-configuration.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import { followView } from '../../src/validator/presentation-walk.ts';
import type { WalkAction } from '../../src/validator/presentation-walk.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const EVIDENCE_DIR = path.join(REPO_ROOT, 'specs', 'krate-demo-phase12', 'evidence');
const PROJECTS_DIR = path.join(EVIDENCE_DIR, 'projects');

type PluginKey = 'profundum' | 'fixture' | 'off';
/** What this test reads of lane-c12.mjs. */
interface Lane {
  readonly PROJECTS: Readonly<Record<string, { readonly dir: string; readonly plugin: PluginKey }>>;
  readonly abortSignalPath: (demo: DemoFile) => string | null;
}

/** The committed snapshot of each plugin of the lane; the OFF build's is the one without a presentation schema. */
const SNAPSHOTS: Readonly<Record<PluginKey, string>> = {
  profundum: path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json'),
  fixture: path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'),
  off: path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json'),
};

/** The run configurations lane C10 used. */
const REFERENCES: Readonly<Record<PluginKey, string>> = {
  profundum: path.join(DEMO_FILES_DIR, 'profundum-reference'),
  fixture: path.join(DEMO_FILES_DIR, 'fixture-reference'),
  off: path.join(DEMO_FILES_DIR, 'profundum-reference'),
};

/** Nothing free-running may sound differently in the two runs of the null (specs/krate-demo-phase10/spec.md DS14). */
const DS14_VALUES = { 'motion.source': 0, 'field.motion_depth': 0, 'motion.cycle_retrigger': 1, 'morph.mod_source': 0 };

const NAMES = ['abort', 'fixture', 'fixture-plain', 'off', 'off-refused', 'profundum', 'profundum-plain'];

let lane: Lane;
beforeAll(async () => {
  lane = (await import(pathToFileURL(path.join(EVIDENCE_DIR, 'lane-c12.mjs')).href)) as Lane;
});

const pluginOf = (name: string): PluginKey => {
  const project = lane.PROJECTS[name];
  if (project === undefined) throw new Error(`lane-c12.mjs has no project ${name}`);
  return project.plugin;
};
const demoPath = (name: string): string => path.join(PROJECTS_DIR, name, 'demo.json');
const demoOf = (name: string): DemoFile => JSON.parse(fs.readFileSync(demoPath(name), 'utf8')) as DemoFile;

async function configurationIn(dir: string): Promise<RunConfigurationFile> {
  const read = await readRunConfiguration(dir);
  if (!read.ok) throw new Error(`${read.path}: ${read.reason} ${read.pointer ?? ''} ${read.message}`);
  return read.configuration;
}

async function validate(name: string): Promise<ValidationResult> {
  const file = SNAPSHOTS[pluginOf(name)];
  const snapshot = readSnapshot(file);
  return validateDemo(new Uint8Array(fs.readFileSync(demoPath(name))), {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(file)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: (await configurationIn(path.join(PROJECTS_DIR, name))).process,
    ...(snapshot.presentation === undefined ? {} : {
      presentationSchema: snapshot.presentation.schema, presentationCapabilities: snapshot.presentation.capabilities,
    }),
  });
}

function only<T>(items: readonly T[], what: string): T {
  const [first] = items;
  if (first === undefined || items.length !== 1) throw new Error(`${String(items.length)} x ${what}, required is 1`);
  return first;
}

/** The one segment of the file, as written and compiled. */
async function compiled(name: string): Promise<{ readonly source: DemoFileSegment; readonly segment: CompiledSegment }> {
  const { validated } = await validate(name);
  if (validated === undefined) throw new Error(`${name}: not valid`);
  const { sampleRate, blockSize } = validated.runConfiguration;
  const { segments } = await compile(validated, { demoFilePath: demoPath(name), sampleRate, blockSize });
  return { source: only(demoOf(name).segments, 'segment'), segment: only(segments, 'compiled segment') };
}

/** `select_page page.main`, `open the_anchor.anchor_waveform`: what a live action does, and to what. */
const nameOf = ({ type, pageId, presentation }: LiveAction): string =>
  (type === 'presentation' ? `${presentation?.action ?? ''} ${presentation?.elementId ?? ''}` : `${type} ${pageId ?? ''}`);
const liveAction = (segment: CompiledSegment, name: string): LiveAction =>
  only(segment.liveActions.filter((a) => nameOf(a) === name), name);
const indexOf = (at: string): number => Number(at.slice(at.lastIndexOf('/') + 1));

const rampsOf = (s: CompiledSegment): readonly string[] =>
  s.transitions.flatMap((t) => (t.kind === 'ramp' ? [t.parameter] : []));
const noteCount = (s: CompiledSegment): number => s.dry.notes.filter((n) => n.kind === 'noteOn').length;

/** A marker of the file, the action that makes the view it is named after, and the one that ends it. */
interface View { readonly marker: string; readonly from: string; readonly until?: string }

const PROFUNDUM_VIEWS: readonly View[] = [
  { marker: 'modulation_page', from: 'select_page page.modulation', until: 'select_page page.main' },
  { marker: 'main_page', from: 'select_page page.main' },
  { marker: 'anchor_waveform_popup', from: 'open the_anchor.anchor_waveform', until: 'close the_anchor.anchor_waveform' },
  { marker: 'mass_tooltip', from: 'show_tooltip the_mass.macro_mass.tooltip', until: 'hide_tooltip the_mass.macro_mass.tooltip' },
  { marker: 'dark_bright_highlight', from: 'highlight the_mass.macro_dark_bright', until: 'clear_highlight the_mass.macro_dark_bright' },
  { marker: 'mass_highlight', from: 'highlight the_mass.macro_mass', until: 'clear_highlight the_mass.macro_mass' },
];
const FIXTURE_VIEWS: readonly View[] = [
  { marker: 'about_page', from: 'select_page main.about_tab', until: 'select_page main.controls_tab' },
  { marker: 'notes_region', from: 'scroll_to about.notes_region', until: 'select_page main.controls_tab' },
  { marker: 'controls_page', from: 'select_page main.controls_tab' },
  { marker: 'tone_panel_expanded', from: 'expand controls.tone_panel', until: 'collapse controls.tone_panel' },
  { marker: 'tone_panel_highlight', from: 'highlight controls.tone_panel', until: 'clear_highlight controls.tone_panel' },
  { marker: 'gain_highlight', from: 'highlight controls.gain_control', until: 'clear_highlight controls.gain_control' },
  { marker: 'mode_popup', from: 'open controls.mode_popup', until: 'close controls.mode_popup' },
  { marker: 'gain_tooltip', from: 'show_tooltip controls.gain_control.tooltip', until: 'hide_tooltip controls.gain_control.tooltip' },
  { marker: 'tone_panel_collapsed', from: 'collapse controls.tone_panel' },
];

/** Every action of the file belongs to `views`, and each view has its one marker while it shows. */
function expectViews(segment: CompiledSegment, views: readonly View[]): void {
  expect(new Set(segment.liveActions.map(nameOf))).toEqual(new Set(views.flatMap((v) => [v.from, ...(v.until === undefined ? [] : [v.until])])));
  expect(segment.markers.map((m) => m.marker)).toEqual(views.map((v) => v.marker));
  for (const { marker, from, until } of views) {
    const at = only(segment.markers.filter((m) => m.marker === marker), marker).atMs;
    const start = liveAction(segment, from);
    if (start.presentation?.action === 'highlight') {
      expect(at, marker).toBeGreaterThanOrEqual(start.atMs + LIMITS.settleMs);
      const { durationMs } = start.presentation.arguments ?? {};
      if (durationMs !== undefined) expect(at, marker).toBeLessThan(start.atMs + durationMs);
    }
    expect(at, marker).toBeGreaterThan(start.atMs);
    if (until !== undefined) expect(at, marker).toBeLessThan(liveAction(segment, until).atMs);
  }
}

/** The file without its presentation actions, `select_page`, `entry.pageId` and `entry.panels`. */
function withoutPresentation(demo: DemoFile): unknown {
  return { ...demo, segments: demo.segments.map((s) => ({
    ...s,
    ...(s.entry === undefined ? {} : { entry: Object.fromEntries(
      Object.entries(s.entry).filter(([key]) => key !== 'pageId' && key !== 'panels')) }),
    actions: s.actions.filter((a) => a.type !== 'presentation' && a.type !== 'select_page'),
  })) };
}

/** The forms without `path`: an action's index is another one in the copy. */
const withoutPath = (forms: readonly { readonly path: string }[]): unknown =>
  forms.map((form) => Object.fromEntries(Object.entries(form).filter(([key]) => key !== 'path')));

describe('T080 the projects of lane C12', () => {
  it('the names in lane-c12.mjs equal the directories that exist, each with its two files', () => {
    expect(fs.readdirSync(PROJECTS_DIR).sort()).toEqual(NAMES);
    expect(Object.keys(lane.PROJECTS).sort()).toEqual(NAMES);
    for (const name of NAMES) {
      expect(path.resolve(REPO_ROOT, lane.PROJECTS[name]?.dir ?? '')).toBe(path.join(PROJECTS_DIR, name));
      expect(fs.readdirSync(path.join(PROJECTS_DIR, name)).sort()).toEqual(['demo.json', 'run-configuration.json']);
    }
  });

  it.each(NAMES)('%s: the run configuration is lane C10\'s, with a list of seeds', async (name) => {
    const plugin = pluginOf(name);
    const reference = await configurationIn(REFERENCES[plugin]);
    const configuration = await configurationIn(path.join(PROJECTS_DIR, name));
    expect(configuration).toEqual(plugin === 'fixture' ? { ...reference, seeds: [] } : reference);
    expect(configuration.seeds).toHaveLength(plugin === 'fixture' ? 0 : 1);
  });

  it.each(NAMES.filter((n) => n !== 'off-refused'))('%s: validates without a finding', async (name) => {
    const { report, validated } = await validate(name);
    expect(report.findings).toEqual([]);
    expect(validated).toBeDefined();
  });
});

describe('T080 SC-025 profundum', () => {
  it('has the pages, the popup, the tooltip and two highlights, each with its marker, and ramps and notes', async () => {
    const { source, segment } = await compiled('profundum');
    expectViews(segment, PROFUNDUM_VIEWS);
    expect(rampsOf(segment).length).toBeGreaterThanOrEqual(1);
    expect(noteCount(segment)).toBeGreaterThanOrEqual(2);
    const entry = Object.fromEntries((source.entry?.parameters ?? []).map((p) => [p.parameterId, p.value]));
    expect(entry).toMatchObject(DS14_VALUES);
  });

  it('highlights two different controls', async () => {
    const { segment } = await compiled('profundum');
    const elements = readSnapshot(SNAPSHOTS.profundum).presentation?.schema.elements ?? [];
    const highlighted = segment.liveActions.flatMap(({ presentation: p }) => (p?.action === 'highlight' ? [p.elementId] : []));
    expect(new Set(highlighted).size).toBe(2);
    for (const id of highlighted) expect(elements.find((e) => e.id === id)?.type, id).toBe('control');
  });

  it('page.modulation is nested under a page that is not showing before its select_page', async () => {
    const { source, segment } = await compiled('profundum');
    const { validated } = await validate('profundum');
    if (validated?.presentation === undefined) throw new Error('no presentation');
    const { schema, capabilities, maxHighlights } = validated.presentation;
    const index = indexSchema(schema);
    const actions = segment.liveActions.map((live): WalkAction => {
      const action = source.actions[indexOf(live.path)];
      if (action?.type !== 'select_page' && action?.type !== 'presentation') throw new Error(`${live.path} is no presentation action`);
      return { index: indexOf(live.path), atMs: live.atMs, action };
    });
    const views = followView({ index, tables: { catalog: { pages: validated.snapshot.authoring.pages.map((p) => p.id) } },
      segment: { actions }, entry: { panels: [] }, capabilities, maxHighlights });
    const before = views[segment.liveActions.indexOf(liveAction(segment, 'select_page page.modulation'))];
    expect(index.pageTabs('page.modulation')).toEqual(['page.advanced', 'page.modulation']);
    expect(before?.selected.has('page.main')).toBe(true);
    expect(before?.selected.has('page.advanced')).toBe(false);
    expect(before?.selected.has('page.modulation')).toBe(false);
  });
});

describe('T080 SC-026 fixture', () => {
  it('has the pages, the region, the panel, the popup, the tooltip and two highlights, each with its marker', async () => {
    const { segment } = await compiled('fixture');
    expectViews(segment, FIXTURE_VIEWS);
    expect(rampsOf(segment)).toContain('output.gain');
    expect(noteCount(segment)).toBeGreaterThanOrEqual(2);
  });

  it('shows the about page, scrolls there, then shows the controls page', async () => {
    const { segment } = await compiled('fixture');
    expect(segment.liveActions.slice(0, 3).map(nameOf)).toEqual(
      ['select_page main.about_tab', 'scroll_to about.notes_region', 'select_page main.controls_tab']);
  });
});

describe('T080 the copies without presentation', () => {
  it.each(['profundum', 'fixture'])('%s-plain: the same file without its presentation, and the same sound', async (name) => {
    expect(demoOf(`${name}-plain`)).toEqual(withoutPresentation(demoOf(name)));
    const { segment: original } = await compiled(name);
    const { segment: copy } = await compiled(`${name}-plain`);
    expect(copy.liveActions).toEqual([]);
    expect(copy.durationMs).toBe(original.durationMs);
    expect(withoutPath(copy.transitions)).toEqual(withoutPath(original.transitions));
    expect(withoutPath(copy.midi)).toEqual(withoutPath(original.midi));
    expect(copy.dry).toEqual(original.dry);
  });
});

describe('T080 SC-028 abort', () => {
  it('opens a popup under a held note, then has the signal, then at least 5 s before the close', async () => {
    const { source, segment } = await compiled('abort');
    const [open, close, ...others] = segment.liveActions;
    if (open === undefined || close === undefined) throw new Error('no open and close');
    expect(others).toEqual([]);
    expect([open, close].map((a) => a.presentation?.action)).toEqual(['open', 'close']);
    expect(close.presentation?.elementId).toBe(open.presentation?.elementId);

    const held = segment.midi.filter((m) => m.kind === 'note' && m.atMs < open.atMs
      && m.atMs + m.durationMs > close.atMs);
    expect(held.length).toBeGreaterThanOrEqual(1);

    const between = source.actions.slice(indexOf(open.path) + 1, indexOf(close.path));
    const isWait = (a: DemoFileAction): boolean => a.type === 'wait';
    const signal = only(between.filter((a) => !isWait(a)), 'action between the open and the close');
    const waits = between.map((a) => (a.type === 'wait' ? a.durationMs : null));
    const at = between.indexOf(signal);
    expect(Math.max(0, ...waits.slice(0, at).map(Number))).toBeGreaterThanOrEqual(300);
    expect(Math.max(0, ...waits.slice(at + 1).map(Number))).toBeGreaterThanOrEqual(5000);
    expect(lane.abortSignalPath(demoOf('abort'))).toBe(`/segments/0/actions/${String(source.actions.indexOf(signal))}`);
  });
});

describe('T080 SC-027 off', () => {
  it('off: a ramp and notes, and no presentation', async () => {
    const { segment } = await compiled('off');
    expect(segment.liveActions).toEqual([]);
    expect(segment.entry.page).toBeUndefined();
    expect(segment.entry.panels).toBeUndefined();
    expect(rampsOf(segment).length).toBeGreaterThanOrEqual(1);
    expect(noteCount(segment)).toBeGreaterThanOrEqual(2);
  });

  it('off-refused: the same file with a highlight, refused with exactly presentation_unavailable', async () => {
    const demo = demoOf('off-refused');
    expect(withoutPresentation(demo)).toEqual(demoOf('off'));
    const at = only(demo.segments, 'segment').actions.findIndex((a) => a.type === 'presentation' && a.action === 'highlight');
    const { report, validated } = await validate('off-refused');
    expect(report.findings.map((f) => [f.ruleId, f.path])).toEqual([['presentation_unavailable', `/segments/0/actions/${String(at)}/action`]]);
    expect(validated).toBeUndefined();
  });
});
