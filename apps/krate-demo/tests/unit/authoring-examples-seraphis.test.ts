// The Seraphis examples (specs/krate-demo-phase18/tasks.md T080; spec FR-019, FR-020, SC-010; plan section 3.8, PD7):
// the 23 files, each 0 / 0 / 0 against the committed snapshot, and what the hand-written demonstration must hold. Its
// covered passage is judged with the engine's own PresentationTracker on the states that the validator's view model
// gives; three planted demonstrations show that a wrong passage is refused.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { beforeAll, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { PresentationTracker } from '../../src/engine/presentation-tracker.ts';
import type { PresentationElementState, PresentationStateDocument } from '../../src/host/presentation-types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { indexSchema, visibleIn } from '../../src/validator/presentation-state.ts';
import type { PresentationIndex, ViewModel } from '../../src/validator/presentation-state.ts';
import { followView } from '../../src/validator/presentation-walk.ts';
import type { WalkAction } from '../../src/validator/presentation-walk.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { tables } from '../../src/validator/tables.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR, demoBytes } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/seraphis/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'seraphis', 'plugin-metadata.json');
const SPECS_DIR = fileURLToPath(new URL('../../../../specs/', import.meta.url));
const TRIAL_RULES_FILE = path.join(SPECS_DIR, 'krate-demo-phase16', 'evidence', 'trial-rules.mjs');
const LANE_DATA_FILE = path.join(SPECS_DIR, 'krate-demo-phase18', 'evidence', 'projects', 'seraphis', 'lane-data.json');

const WALKTHROUGH = 'walkthrough.json';
const DEMONSTRATION = 'walkthrough-presentation.json';
/** One file per supported action kind, in ordinal order. */
const ACTION_NAMES = [
  'action-capture_marker.json',
  'action-load_preset.json',
  'action-midi-play_chord.json',
  'action-midi-play_events.json',
  'action-midi-play_note.json',
  'action-midi-play_pattern.json',
  'action-presentation-clear_all_highlights.json',
  'action-presentation-clear_highlight.json',
  'action-presentation-close.json',
  'action-presentation-collapse.json',
  'action-presentation-expand.json',
  'action-presentation-hide_tooltip.json',
  'action-presentation-highlight.json',
  'action-presentation-open.json',
  'action-presentation-reset_presentation_state.json',
  'action-presentation-select.json',
  'action-presentation-show_tooltip.json',
  'action-select_page.json',
  'action-set_parameter.json',
  'action-sweep_parameter.json',
  'action-wait.json',
];
const EXPECTED_NAMES = [...ACTION_NAMES, DEMONSTRATION, WALKTHROUGH];

const DRAWER = 'drawer';
const MACRO = /^macros\.macro_[a-z]+$/;

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

const snapshot = readSnapshot(SNAPSHOT_FILE);
if (snapshot.presentation === undefined) throw new Error(`${SNAPSHOT_FILE} has no presentation schema`);
const context: ValidationContext = {
  snapshot,
  snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
  pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
  runConfiguration: DEFAULT_RUN_CONFIGURATION,
  presentationSchema: snapshot.presentation.schema,
  presentationCapabilities: snapshot.presentation.capabilities,
};

/** Lane H18 reads the same member. */
const { coveredHighlight } = JSON.parse(fs.readFileSync(LANE_DATA_FILE, 'utf8')) as {
  readonly coveredHighlight: { readonly segmentId: string; readonly clearsWithoutVisibleChange: number };
};

/** The file's bytes; a missing file fails an assertion (the red run). */
function bytesOf(name: string): Uint8Array {
  const file = path.join(EXAMPLES_DIR, name);
  expect(fs.existsSync(file), `${name} exists`).toBe(true);
  return new Uint8Array(fs.readFileSync(file));
}

const parse = (bytes: Uint8Array): DemoFile => JSON.parse(new TextDecoder().decode(bytes)) as DemoFile;
const actionsOf = (demo: DemoFile): readonly DemoFileAction[] => demo.segments.flatMap((s) => s.actions);

/** `action-<type>.json`, or `action-<type>-<action>.json` for a MIDI or a presentation form. */
function fileNameOf(kind: { readonly type: string; readonly action?: string }): string {
  return kind.action === undefined ? `action-${kind.type}.json` : `action-${kind.type}-${kind.action}.json`;
}

function expectClean(bytes: Uint8Array): void {
  const { report } = validateDemo(bytes, context);
  const bar = { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems };
  expect(bar, renderReportText(report)).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
}

const temp = useTempDir('krate-demo-p18-examples-');

async function compiledOf(bytes: Uint8Array): Promise<CompiledDemo> {
  const { report, validated } = validateDemo(bytes, context);
  if (validated === undefined) throw new Error(renderReportText(report));
  const demoFilePath = path.join(temp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { sampleRate, blockSize } = validated.runConfiguration;
  return compile(validated, { demoFilePath, sampleRate, blockSize });
}

// ---- the covered passage --------------------------------------------------------------------------------------------

/** What the plugin reports for a view: a covered element stays `visible`, because only a panel is drawn over it. */
function stateOf(
  uncovered: PresentationIndex, { apiVersion, schemaRevision, schemaGeneration }: PresentationStateDocument,
  view: ViewModel, highlighted: ReadonlySet<string>,
): PresentationStateDocument {
  const elements = Object.fromEntries([...uncovered.byId.values()].map(({ id, type }): [string, PresentationElementState] => {
    const expanded = view.expanded.get(id);
    return [id, {
      visible: visibleIn(uncovered, view, id).ok,
      ...(type === 'tab' ? { selected: view.selected.has(id) } : {}),
      ...(expanded === undefined ? {} : { expanded }),
      ...(highlighted.has(id) ? { highlighted: { style: 'demo_focus', persistent: true } } : {}),
    }];
  }));
  return { apiVersion, schemaRevision, schemaGeneration, state: { elements } };
}

/** The highlights after an action. */
function highlightsAfter(before: ReadonlySet<string>, action: WalkAction['action']): ReadonlySet<string> {
  if (action.type === 'select_page') return before;
  switch (action.action) {
    case 'highlight': return new Set([...before, action.elementId]);
    case 'clear_highlight': return new Set([...before].filter((id) => id !== action.elementId));
    case 'clear_all_highlights': case 'reset_presentation_state': return new Set();
    default: return before;
  }
}

interface Passage {
  /** Why the file has no passage as FR-020 asks for it; [] when it has. */
  readonly problems: readonly string[];
  /** How many presentation actions and page selections of the segment change something that shows. */
  readonly visibleChanges: number;
}

/**
 * The passage in the segment that lane-data.json names: a macro is highlighted, the drawer opens over it, all highlights
 * are cleared. A popup or a tooltip is not followed: an action that opens one counts as showing nothing, so it is refused.
 */
async function passageOf(bytes: Uint8Array): Promise<Passage> {
  const demo = parse(bytes);
  const compiled = await compiledOf(bytes);
  const { segmentId, clearsWithoutVisibleChange } = coveredHighlight;
  const s = demo.segments.findIndex(({ id }) => id === segmentId);
  const [source, segment] = [demo.segments[s], compiled.segments[s]];
  if (source === undefined || segment === undefined) return { problems: [`no segment ${segmentId}`], visibleChanges: 0 };
  if (compiled.presentation === undefined) throw new Error('compiled without the presentation schema');
  const { schema, capabilities, maxHighlights } = compiled.presentation;

  const problems: string[] = [];
  if (s !== 0) problems.push(`the passage lies in segment ${String(s + 1)}, not in the first`);
  if (segment.midi.length > 0) problems.push(`the segment has ${String(segment.midi.length)} MIDI items, not 0`);

  const atMs = new Map(segment.liveActions.map((a) => [a.path, a.atMs]));
  const steps = source.actions.flatMap((action, index): WalkAction[] => {
    if (action.type !== 'select_page' && action.type !== 'presentation') return [];
    const at = atMs.get(`/segments/${String(s)}/actions/${String(index)}`);
    if (at === undefined) throw new Error(`the action ${String(index)} is not in the compiled segment`);
    return [{ index, atMs: at, action }];
  });

  const highlights = steps.filter(({ action }) => action.type === 'presentation' && action.action === 'highlight');
  if (highlights.length !== 1) problems.push(`${String(highlights.length)} highlights are set, not 1`);

  const lit = steps.findIndex(({ action: a }) => a.type === 'presentation' && a.action === 'highlight' && MACRO.test(a.elementId));
  const opened = steps.findIndex(({ action: a }, i) =>
    lit >= 0 && i > lit && a.type === 'presentation' && a.action === 'expand' && a.elementId === DRAWER);
  const cleared = steps.findIndex(({ action: a }, i) =>
    opened >= 0 && i > opened && a.type === 'presentation' && a.action === 'clear_all_highlights');
  const [highlight, clear] = [steps[lit], steps[cleared]];
  if (highlight === undefined || clear === undefined) {
    problems.push(`no highlight of a macro, expand of ${DRAWER} and clear_all_highlights in this order`);
  } else if (highlight.action.type === 'presentation' && highlight.action.action === 'highlight') {
    const durationMs = highlight.action.arguments?.durationMs;
    if (durationMs !== undefined && highlight.atMs + durationMs <= clear.atMs) problems.push('the highlight ends before the clear');
  }

  // followView gives the view before each action, so a harmless last action gives the view after the real ones.
  const index = indexSchema(schema, snapshot.authoring.coveredElements);
  const uncovered = indexSchema(schema);
  const views = followView({
    index, tables: { catalog: { pages: [...indexCatalog(snapshot).pages] } },
    segment: { actions: [...steps, { index: source.actions.length, atMs: segment.durationMs,
      action: { type: 'presentation', action: 'clear_all_highlights' } }] },
    entry: {
      ...(source.entry?.pageId === undefined ? {} : { pageId: source.entry.pageId }),
      panels: (source.entry?.panels ?? []).map((p, k) => ({ index: k, ...p })),
    },
    capabilities, maxHighlights,
  });
  let highlighted: ReadonlySet<string> = new Set();
  const identity: PresentationStateDocument = { ...schema, state: { elements: {} } };
  const unseen = steps.filter(({ action }, i) => {
    const [before, after] = [views[i], views[i + 1]];
    if (before === undefined || after === undefined) throw new Error('followView gave too few views');
    const tracker = new PresentationTracker(index, stateOf(uncovered, identity, before, highlighted));
    highlighted = highlightsAfter(highlighted, action);
    tracker.resync(stateOf(uncovered, identity, after, highlighted), [1]);
    return !tracker.changedVisibly(1);
  });
  const isTheClear = unseen.length === 1 && unseen[0] === clear;
  if (unseen.length !== clearsWithoutVisibleChange || !isTheClear) {
    problems.push(`actions that change nothing that shows: [${unseen.map((u) => String(u.index)).join(', ')}], `
      + `not the clear alone`);
  }
  return { problems, visibleChanges: steps.length - unseen.length };
}

// ---- what else the demonstration holds ------------------------------------------------------------------------------

interface TrialRules {
  readonly visibleChanges: (demo: DemoFile, used: typeof snapshot, app: Readonly<Record<string, unknown>>) =>
    readonly { readonly segmentId: string; readonly parameterId: string }[];
}

let rules: TrialRules;
beforeAll(async () => {
  rules = (await import(pathToFileURL(TRIAL_RULES_FILE).href)) as TrialRules;
});

const within = (ms: number): boolean => ms >= 30_000 && ms <= 90_000;

/** What the file lacks of FR-020, the passage aside; [] when it has everything. */
async function demonstrationProblems(bytes: Uint8Array): Promise<readonly string[]> {
  const demo = parse(bytes);
  const { segments } = await compiledOf(bytes);
  const problems: string[] = [];

  if (demo.segments.length < 2) problems.push(`${String(demo.segments.length)} segments, at least 2 are needed`);
  if (!within(demo.targetDurationMs)) problems.push(`targetDurationMs ${String(demo.targetDurationMs)} is not from 30 to 90 s`);
  const endMs = Math.max(...segments.map((s) => s.startTimeMs + s.durationMs));
  if (!within(endMs)) problems.push(`the timeline ends at ${String(endMs)} ms, not from 30 to 90 s`);
  if (!segments.some((s) => s.midi.length > 0)) problems.push('no MIDI');

  const voiced = demo.narration.map((n) => n.demoSegmentId).sort(ordinal);
  const wanted = demo.segments.map((s) => s.id).sort(ordinal);
  if (JSON.stringify(voiced) !== JSON.stringify(wanted)) problems.push(`narration for [${voiced.join(', ')}], not one entry per segment`);

  const drawerOpens = demo.segments.some((s) =>
    s.entry?.panels?.some((p) => p.elementId === DRAWER && p.expanded) === true
    || s.actions.some((a) => a.type === 'presentation' && a.action === 'expand' && a.elementId === DRAWER));
  if (!drawerOpens) problems.push('the drawer is never expanded');

  // Different parameters: lane H18 judges the frames of the first two.
  const seen = new Set(rules.visibleChanges(demo, snapshot,
    { indexCatalog, resolveSegment, releaseModel, indexSchema, visibleIn, followView }).map((c) => c.parameterId));
  if (seen.size < 2) problems.push(`visible changes of [${[...seen].join(', ')}], at least 2 parameters are needed`);
  return problems;
}

// ---- planted demonstrations -----------------------------------------------------------------------------------------

type PlantedSegment = Pick<DemoFile['segments'][number], 'id' | 'entry' | 'actions'>;

const wait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs });
const highlightOf = (elementId: string): DemoFileAction => ({ type: 'presentation', action: 'highlight', elementId });
const NOTE: DemoFileAction = { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 1000 };

/** The passage as plan section 3.8 describes it. */
const PASSAGE: PlantedSegment = {
  id: coveredHighlight.segmentId,
  actions: [
    highlightOf('macros.macro_dissolve'), wait(3000),
    { type: 'presentation', action: 'expand', elementId: DRAWER }, wait(3000),
    { type: 'presentation', action: 'clear_all_highlights' }, wait(3000),
    { type: 'select_page', pageId: 'page.atmos' }, wait(3000),
    { type: 'presentation', action: 'collapse', elementId: DRAWER }, wait(4000),
  ],
};
/** With the drawer open, Bloom's knob still shows, and so does the page's own control. */
const SOUND: PlantedSegment = {
  id: 'sound',
  entry: {
    pageId: 'page.life_env', panels: [{ elementId: DRAWER, expanded: true }],
    parameters: [{ parameterId: 'macro.bloom', value: 0.2 }, { parameterId: 'env.stage_one', value: 0.2 }],
  },
  actions: [
    { ...NOTE, durationMs: 11_000 }, wait(1000),
    { type: 'set_parameter', parameterId: 'macro.bloom', value: 0.8, rampDurationMs: 2000 }, wait(5000),
    { type: 'set_parameter', parameterId: 'env.stage_one', value: 0.8, rampDurationMs: 2000 }, wait(10_000),
  ],
};

/** `PASSAGE` with `added` before its action `at`. */
const passageWith = (added: DemoFileAction, at: number): PlantedSegment =>
  ({ ...PASSAGE, actions: PASSAGE.actions.toSpliced(at, 0, added) });

/** The bytes of a demonstration with these segments, one after the other. */
function planted(...segments: readonly PlantedSegment[]): Uint8Array {
  let startTimeMs = 0;
  const placed = segments.map((segment) => {
    const own = startTimeMs;
    for (const a of segment.actions) if (a.type === 'wait') startTimeMs += a.durationMs;
    return { ...segment, title: segment.id, purpose: 'A planted segment.', documentationReferences: [{ catalog: 'macro.bloom' }],
      startTimeMs: own, narrationSegmentId: `${segment.id}_voice` };
  });
  return demoBytes({
    schemaVersion: 1, pluginId: 'seraphis', pluginVersion: snapshot.build.pluginVersion, title: 'A planted demonstration',
    targetDurationMs: startTimeMs, demoType: 'short_feature_walkthrough', segments: placed,
    narration: segments.map(({ id }) => ({ id: `${id}_voice`, demoSegmentId: id, text: 'A planted sentence.',
      estimatedDurationMs: 2000, references: [{ catalog: 'macro.bloom' }] })),
  } satisfies DemoFile);
}

// ---- the cases ------------------------------------------------------------------------------------------------------

describe('SC-010 the Seraphis examples (T080)', () => {
  it('FR-019 the folder has exactly the 23 files: one per supported kind of the snapshot, and two walkthroughs', () => {
    expect(EXPECTED_NAMES).toHaveLength(23);
    const supported = tables(snapshot).actions.filter((a) => a.supported).map(fileNameOf).sort(ordinal);
    expect(supported).toEqual(ACTION_NAMES);
    expect(supported).not.toContain('action-presentation-scroll_to.json');

    // A missing folder is an empty list (the red run).
    const entries = fs.existsSync(EXAMPLES_DIR) ? fs.readdirSync(EXAMPLES_DIR, { withFileTypes: true }) : [];
    expect(entries.filter((e) => e.isFile()).map((e) => e.name).sort(ordinal)).toEqual(EXPECTED_NAMES);
    expect(entries).toHaveLength(EXPECTED_NAMES.length);
  });

  it.each(EXPECTED_NAMES)('FR-019 %s validates with 0 errors, 0 warnings and 0 review items, and holds no CR byte', (name) => {
    const bytes = bytesOf(name);
    expectClean(bytes);
    expect(bytes.includes(0x0d), `${name} holds a CR byte`).toBe(false);
  });

  it.each(ACTION_NAMES)('FR-019 %s holds an action of its kind', (name) => {
    const kinds = actionsOf(parse(bytesOf(name))).map((a) =>
      fileNameOf(a.type === 'midi' || a.type === 'presentation' ? { type: a.type, action: a.action } : { type: a.type }));
    expect(kinds).toContain(name);
  });

  it(`${WALKTHROUGH} has at least two segments and no presentation action`, () => {
    const demo = parse(bytesOf(WALKTHROUGH));
    expect(demo.segments.length).toBeGreaterThanOrEqual(2);
    expect(actionsOf(demo).filter((a) => a.type === 'presentation')).toEqual([]);
  });

  it(`FR-020 ${DEMONSTRATION} has the length, the MIDI, the narration, the open drawer and two changes that show`, async () => {
    expect(await demonstrationProblems(bytesOf(DEMONSTRATION))).toEqual([]);
  });

  it(`FR-020 ${DEMONSTRATION} has the covered passage in its silent first segment, with 4 visible changes`, async () => {
    expect(await passageOf(bytesOf(DEMONSTRATION))).toEqual({ problems: [], visibleChanges: 4 });
  });
});

describe('SC-010 the checks on planted demonstrations (T080)', () => {
  it('a demonstration as FR-020 asks for it is accepted', async () => {
    const bytes = planted(PASSAGE, SOUND);
    expectClean(bytes);
    expect(await demonstrationProblems(bytes)).toEqual([]);
    expect(await passageOf(bytes)).toEqual({ problems: [], visibleChanges: 4 });
  });

  it.each([
    // Under the drawer too, so that only the count of the highlights is wrong.
    ['a second highlight in the passage', [passageWith(highlightOf('macros.macro_gravity'), 1), SOUND],
      ['2 highlights are set, not 1']],
    ['a note in the first segment', [passageWith(NOTE, 0), SOUND], ['the segment has 1 MIDI items, not 0']],
    ['a passage in the second segment', [SOUND, PASSAGE], ['the passage lies in segment 2, not in the first']],
  ] as const)('%s is refused', async (_, segments, problems) => {
    expect((await passageOf(planted(...segments))).problems).toEqual(problems);
  });
});
