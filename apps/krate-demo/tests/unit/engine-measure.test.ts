// SC-007 "Measuring in a take" (specs/krate-demo-phase23/spec.md FR-024 to FR-026, FR-029, FR-030; plan.md sections 2.2 and
// 7.2 row 007; tasks.md T047): whole runs of the engine on the fake host with the scripted plugin and the scripted capture,
// with the lists of needed areas given through `EngineDeps.neededAreas`. The steps of the measuring on their own are in
// measure-steps.test.ts, the late slate and the uniform frames in capture-measuring.test.ts, the failures in
// engine-measure-failures.test.ts. A block is 10 ms, the step of the clock.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import type { ElementAreas } from '../../src/assembly/areas.ts';
import { elementAreasProblem } from '../../src/assembly/schemas.ts';
import type { Area } from '../../src/capture/area.ts';
import type { TakeContent } from '../../src/capture/types.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunResult } from '../../src/engine/index.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { openProject } from '../../src/project/index.ts';
import type { ArtifactEntry } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { SegmentArea } from '../../src/validator/semantic-shots.ts';
import { DEMO_FILES_DIR, exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentation, FakePresentationCall } from '../helpers/fake-presentation.ts';
import { SCRIPTED_VIDEO, scriptedCapture } from '../helpers/scripted-capture.ts';
import type { ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-measure-');
useEngineHarness();

const hosts: FakeEngineHost[] = [];
afterEach(async () => {
  for (const host of hosts.splice(0)) for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  await settleEngine();
});

// ---- The file and the plugin -----------------------------------------------------------------------------------------

type Json = Record<string, unknown>;
const STYLES = ['demo_focus', 'measure_dark', 'measure_light'];
const EXAMPLE = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const SCHEMA: PresentationSchemaDocument = { ...EXAMPLE, highlightStyles: STYLES };
const CAPABILITIES: PresentationCapabilities = {
  ...readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities, highlightStyles: STYLES };

const PER_MS = 48;
const RUN_CONFIGURATION = { ...TEST_RUN_CONFIGURATION, retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };
/** `uiResponseMs` of a run configuration that does not name it (src/capture/configuration.ts). */
const UI_RESPONSE_MS = 500;
/** FR-026: each picture shows for at least six frames of the recording. */
const SIX_FRAMES_MS = (6 * 1000) / 60;

const ATTACK = 'env.attack_control';
const CUTOFF = 'filter.cutoff_control';
const PANEL = 'env.envelope_panel';
const POPUP = 'osc.wave_popup';
const SCROLL = 'main.voice_scroll';
const VOICE = 'main.voice_region';

const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });

/** `collapse` and `select_page` are the layout actions; the highlights, the popup and the marker are none. */
const ACTIONS: readonly Json[] = [wait(300), act('highlight', ATTACK), { type: 'capture_marker', marker: 'attack' }, wait(400),
  act('open', POPUP), wait(400), act('collapse', PANEL), wait(400), { type: 'select_page', pageId: 'page.filter' }, wait(400),
  act('highlight', CUTOFF), wait(200)];
const CONTENT_MS = 2100;
const COLLAPSED = ACTIONS.findIndex((a) => a['action'] === 'collapse');
const ON_FILTER_PAGE = ACTIONS.findIndex((a) => a['type'] === 'select_page');
const TOUR = 'tour';
const OUTRO = 'outro';

/** Two segments: one with an entry page, an open panel and `ACTIONS`, and one without anything on the screen. */
function demoFile(): Json {
  const tour = oneSegmentFile(ACTIONS, { narration: { id: 'tour_voice', demoSegmentId: TOUR }, segment: { id: TOUR,
    narrationSegmentId: 'tour_voice', entry: { pageId: 'page.main', panels: [{ elementId: PANEL, expanded: true }] } } });
  const outro = oneSegmentFile([wait(1200)], { narration: { id: 'outro_voice', demoSegmentId: OUTRO },
    segment: { id: OUTRO, narrationSegmentId: 'outro_voice', startTimeMs: CONTENT_MS } });
  const both = (member: 'segments' | 'narration'): unknown[] => [...tour[member] as unknown[], ...outro[member] as unknown[]];
  return { ...tour, targetDurationMs: CONTENT_MS + 1200, segments: both('segments'), narration: both('narration') };
}

/** Where the elements are in the 600 x 400 pictures of the scripted capture. */
const AREAS = {
  [ATTACK]: { x: 41, y: 203, width: 37, height: 29 }, [CUTOFF]: { x: 311, y: 87, width: 64, height: 71 },
  [PANEL]: { x: 23, y: 171, width: 402, height: 118 }, [VOICE]: { x: 452, y: 0, width: 148, height: 53 },
} satisfies Readonly<Record<string, Area>>;

/** Three shots, two pairs: the first and the third show the same element in the entry state. */
const TWO_AREAS: readonly SegmentArea[] = [
  { elementId: ATTACK, afterAction: null, shotIndexes: [0, 2] },
  { elementId: CUTOFF, afterAction: ON_FILTER_PAGE, shotIndexes: [1] },
];

// ---- The run ---------------------------------------------------------------------------------------------------------

interface Ran {
  readonly project: EngineProject;
  readonly record: Extract<RunResult, { kind: 'ran' }>['record'];
  readonly fake: FakeEngineSession;
  readonly calls: readonly FakePresentationCall[];
  readonly capture: ScriptedCapture;
  readonly events: readonly RunEvent[];
}

interface RunOptions {
  /** What `EngineDeps.neededAreas` gives for the segment `tour`; undefined: the engine's own seam. */
  readonly areas?: readonly SegmentArea[];
  /** What happens in the editor `at` ms after the start of the first segment's content. */
  readonly moment?: { readonly at: number; readonly happens: (plugin: FakePresentation) => void };
  /** How long every operation of the first segment's measuring takes. */
  readonly operationMs?: number;
}

/** Runs the whole of `demoFile()`; both segments complete. */
async function run({ areas, moment, operationMs = 0 }: RunOptions = {}): Promise<Ran> {
  const snapshot: Snapshot = { ...exampleSnapshot(), presentation: { capabilities: CAPABILITIES, schema: SCHEMA } };
  const project = await buildEngineProject(fs.mkdtempSync(path.join(temp.path, 'run-')),
    { demo: demoFile(), snapshot, runConfiguration: RUN_CONFIGURATION });
  /** The loop's sample `ms` after the start of the first segment's content; undefined before the first take. */
  let contentStart: number | undefined;
  const sampleAt = (ms: number): number | undefined => (contentStart === undefined ? undefined : contentStart + ms * PER_MS);
  const host = fakeEngineHost({ clock: systemClock, snapshot, presentation: { schema: SCHEMA, areas: AREAS, script: ({ sample }) =>
    (operationMs > 0 && sample !== null && sample >= (sampleAt(CONTENT_MS) ?? Infinity) ? { delayMs: operationMs } : undefined) } });
  hosts.push(host);
  const capture = scriptedCapture({}, { clock: systemClock });
  const seams: Partial<EngineDeps> = { openHost: host.openHost, createCapture: () => capture, clock: systemClock,
    frameSource: () => host.frameSource(SCRIPTED_VIDEO),
    ...(areas === undefined ? {} : { neededAreas: (seg) => (seg.id === TOUR ? areas : []) }) };
  const engine = createExecutionEngine(seams);
  const events: RunEvent[] = [];
  engine.onEvent((event) => {
    events.push(event);
    if (event.type === 'take_started') contentStart ??= event.contentStartSample;
  });
  let left = moment;
  const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false,
    env: project.env, commandLine: ['krate-demo', 'run', project.dir] }), () => {
    const session = host.sessions[0];
    if (left === undefined || !session?.presentation) return;
    if (session.core.sampleClock().loopSample < (sampleAt(left.at) ?? Infinity)) return;
    left.happens(session.presentation);
    left = undefined;
  });
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  expect(left).toBeUndefined();
  expect(result.record.segments.map((s) => [s.id, s.outcome])).toEqual([[TOUR, 'completed'], [OUTRO, 'completed']]);
  const fake = host.sessions[0];
  if (!fake?.presentation) throw new Error('no session with a plugin');
  return { project, record: result.record, fake, calls: fake.presentation.calls, capture, events };
}

const fileIn = ({ project }: Ran, relative: string): string => path.join(project.dir, ...relative.split('/'));
const areasFileOf = (ran: Ran, segment: string): string => fileIn(ran, expectedPath('element-areas', segment));
const logOf = (ran: Ran, segment = TOUR): ExecutionLog =>
  readExecutionLog(fs.readFileSync(fileIn(ran, expectedPath('execution-log', segment)), 'utf8'));

/** The document that the first segment's measuring left; the case fails here when there is none. */
function documentOf(ran: Ran): ElementAreas {
  const file = areasFileOf(ran, TOUR);
  expect(fs.existsSync(file), 'the segment has an element-areas.json').toBe(true);
  return JSON.parse(fs.readFileSync(file, 'utf8')) as ElementAreas;
}

async function areaEntriesOf({ project }: Ran): Promise<readonly ArtifactEntry[]> {
  const pm = await openProject(project.dir, { env: project.env });
  return pm.entries().filter((e) => e.kind === 'element-areas');
}

/** What `finish` was given for the first segment, when, and the start of its content. */
function finishOf({ capture, events }: Ran): { readonly content: TakeContent; readonly atMs: number; readonly contentStart: number } {
  const finish = capture.calls.find((c) => c.method === 'finish');
  const started = events.find((e) => e.type === 'take_started');
  if (finish === undefined || started === undefined) throw new Error('no take, or it was not finished');
  return { content: finish.content, atMs: finish.atMs, contentStart: started.contentStartSample };
}

// ---- The operations --------------------------------------------------------------------------------------------------

interface Operation { readonly text: string; readonly sample: number; readonly ms: number }

/** What a request that starts an operation asks for: the same texts for an action and for the state change that does the same. */
function textsOf(call: FakePresentationCall): readonly string[] {
  switch (call.method) {
    case 'presentation.performAction': {
      const { action, elementId, arguments: args } = call.params.request;
      if (action === 'expand' || action === 'collapse') return [`expanded ${elementId} ${String(action === 'expand')}`];
      return [[action, elementId, ...(args?.style === undefined ? [] : [args.style])].join(' ')];
    }
    case 'presentation.setState':
      return call.params.request.changes.map(({ elementId, property, value }) => `${property} ${elementId} ${String(value)}`);
    case 'presentation.clearAllHighlights': return ['clear all highlights'];
    case 'presentation.resetState': return ['reset'];
    default: return []; // a query, or the wait for an operation
  }
}

/** The operations of the first segment from the end of its content to the end of its loop. */
function measuringOf(ran: Ran): readonly Operation[] {
  const { content: { contentEndSample }, atMs } = finishOf(ran);
  return ran.calls.flatMap((call) => {
    const { sample, ms } = call;
    return sample === null || sample < contentEndSample || ms > atMs ? [] : textsOf(call).map((text) => ({ text, sample, ms }));
  });
}

/** Those of one area. */
const shown = (elementId: string): readonly [string, string, string] =>
  [`highlight ${elementId} measure_dark`, `highlight ${elementId} measure_light`, `clear_highlight ${elementId}`];
const ENTRY = ['reset', 'selected page.main true', `expanded ${PANEL} true`];
const COLLAPSE = `expanded ${PANEL} false`;
const FILTER_PAGE = 'selected page.filter true';
const TWO_AREAS_SHOWN = [...ENTRY, ...shown(ATTACK), COLLAPSE, FILTER_PAGE, ...shown(CUTOFF)];

/** The one operation with this text. */
function operation(operations: readonly Operation[], text: string): Operation {
  const [found, ...others] = operations.filter((o) => o.text === text);
  if (found === undefined || others.length > 0) throw new Error(`not one operation '${text}': ${JSON.stringify(operations)}`);
  return found;
}

describe('the operations of a take with needed areas', () => {
  it('are the reset, the entry, the layout actions, and dark, light and clear for each area after its state', async () => {
    const ran = await run({ areas: TWO_AREAS });
    expect(measuringOf(ran).map((o) => o.text)).toEqual(TWO_AREAS_SHOWN);
  });

  it('follow the states and not the list, and the elements of one state come one after the other', async () => {
    const area = (elementId: string, afterAction: number | null): SegmentArea => ({ elementId, afterAction, shotIndexes: [0] });
    const ran = await run({ areas: [area(CUTOFF, ON_FILTER_PAGE), area(PANEL, COLLAPSED), area(ATTACK, null), area(VOICE, null)] });
    expect(measuringOf(ran).map((o) => o.text)).toEqual([...ENTRY, ...shown(ATTACK), ...shown(VOICE), COLLAPSE, ...shown(PANEL),
      FILTER_PAGE, ...shown(CUTOFF)]);
    const measured = documentOf(ran).areas.map(({ elementId, afterAction, ...place }) => [elementId, { afterAction, place }] as const);
    expect(measured).toHaveLength(4);
    expect(Object.fromEntries(measured)).toEqual({
      [ATTACK]: { afterAction: null, place: AREAS[ATTACK] }, [VOICE]: { afterAction: null, place: AREAS[VOICE] },
      [PANEL]: { afterAction: COLLAPSED, place: AREAS[PANEL] }, [CUTOFF]: { afterAction: ON_FILTER_PAGE, place: AREAS[CUTOFF] },
    });
  });

  it('start after the content and its last visible change, wait for each other, and end before the take is finished', async () => {
    const operationMs = 30;
    const ran = await run({ areas: TWO_AREAS, operationMs });
    const operations = measuringOf(ran);
    expect(operations.map((o) => o.text)).toEqual(TWO_AREAS_SHOWN);
    const { content, atMs, contentStart } = finishOf(ran);
    const first = operation(operations, 'reset');
    const last = operation(operations, `clear_highlight ${CUTOFF}`);

    expect(content.contentEndSample).toBe(contentStart + CONTENT_MS * PER_MS); // the measuring is no part of the content
    const lastChange = Math.max(...content.visibleChanges.map((v) => v.sample));
    expect(lastChange).toBeGreaterThan(content.contentEndSample - UI_RESPONSE_MS * PER_MS); // so the second bar is the later one
    expect(first.sample).toBeGreaterThanOrEqual(content.contentEndSample);
    expect(first.sample).toBeGreaterThanOrEqual(lastChange + UI_RESPONSE_MS * PER_MS);

    const starts = [...new Set(operations.map((o) => o.sample))]; // the changes of one request share its sample
    expect(starts.length).toBeGreaterThanOrEqual(10); // the entry in one request or in two
    starts.slice(1).forEach((sample, i) => {
      expect(sample - (starts[i] ?? NaN)).toBeGreaterThanOrEqual(operationMs * PER_MS);
    });
    for (const elementId of [ATTACK, CUTOFF]) {
      const [dark, light, clear] = shown(elementId);
      const sampleOf = (text: string): number => operation(operations, text).sample;
      expect(sampleOf(light) - sampleOf(dark)).toBeGreaterThanOrEqual((operationMs + SIX_FRAMES_MS) * PER_MS);
      expect(sampleOf(clear) - sampleOf(light)).toBeGreaterThanOrEqual((operationMs + SIX_FRAMES_MS) * PER_MS);
    }

    // The range that the checks of the recording leave out.
    const { startSample = NaN, endSample = NaN } = content.measuring ?? {};
    expect(startSample).toBeGreaterThanOrEqual(content.contentEndSample);
    expect(startSample).toBeLessThanOrEqual(first.sample);
    expect(endSample).toBeGreaterThanOrEqual(last.sample + operationMs * PER_MS);
    expect(atMs).toBeGreaterThanOrEqual(last.ms + operationMs);
  });

  it('are the only requests but for the looks at the loop: no note, no parameter and no preset', async () => {
    const { fake } = await run({ areas: TWO_AREAS });
    const methods = fake.received.map((m) => m.method);
    const from = fake.received.findIndex(({ params }) => JSON.stringify(params ?? null).includes('"measure_dark"'));
    expect(from).toBeGreaterThan(0);
    const during = methods.slice(from, methods.indexOf('schedule.clear', from)); // the first request of `finish`
    expect([...new Set(during)].filter((m) => m !== 'process.stats' && !m.startsWith('presentation.'))).toEqual([]);
  });
});

describe('what a take with needed areas leaves', () => {
  it('three shots with two pairs give two areas, with the hash and the size of the promoted recording', async () => {
    const ran = await run({ areas: TWO_AREAS });
    const document = documentOf(ran);
    expect(elementAreasProblem(document)).toBeNull();
    const size = logOf(ran).capture?.configuration.videoSize;
    expect(size).toEqual({ width: 600, height: 400 });
    expect(document).toEqual({ schemaVersion: 1, segmentId: TOUR,
      recording: { sha256: sha256Hex(fs.readFileSync(fileIn(ran, expectedPath('screen-recording', TOUR)))), ...size },
      areas: [{ elementId: ATTACK, afterAction: null, ...AREAS[ATTACK] },
        { elementId: CUTOFF, afterAction: ON_FILTER_PAGE, ...AREAS[CUTOFF] }] });

    const entries = await areaEntriesOf(ran);
    expect(entries).toHaveLength(1);
    expect(entries[0]).toMatchObject({ key: TOUR, path: expectedPath('element-areas', TOUR),
      sha256: sha256Hex(fs.readFileSync(areasFileOf(ran, TOUR))) });
    expect(fs.existsSync(areasFileOf(ran, OUTRO))).toBe(false); // the segment with an empty list
    expect(logOf(ran, OUTRO).measuring).toBeUndefined();
  });

  it('the log has one time for the fixed part and one for each area', async () => {
    const operationMs = 30;
    const ran = await run({ areas: TWO_AREAS, operationMs });
    const { measuring } = logOf(ran);
    expect(measuring?.areas.map(({ elementId, afterAction }) => [elementId, afterAction]))
      .toEqual([[ATTACK, null], [CUTOFF, ON_FILTER_PAGE]]);
    if (measuring === undefined) return;
    const operations = measuringOf(ran);
    const at = (text: string): number => operation(operations, text).ms;

    /** The engine sees an end up to two looks after the plugin has it. */
    const slackMs = 20;
    let areasMs = 0;
    for (const { elementId, ms } of measuring.areas) {
      const [dark, , clear] = shown(elementId);
      const tookMs = at(clear) + operationMs - at(dark);
      expect(ms).toBeGreaterThanOrEqual(tookMs - 1);
      expect(ms).toBeLessThanOrEqual(tookMs + slackMs);
      areasMs += tookMs;
    }
    const wholeMs = at(`clear_highlight ${CUTOFF}`) + operationMs - at('reset');
    expect(measuring.fixedMs).toBeGreaterThanOrEqual(4 * operationMs); // the reset, the entry and two layout actions
    expect(measuring.fixedMs).toBeLessThanOrEqual(wholeMs - areasMs + slackMs);
  });

  it('no warning, and the content, its changes and its markers are those of the same segment without a list', async () => {
    const measured = await run({ areas: TWO_AREAS });
    const plain = await run();
    expect(measuringOf(measured)).not.toEqual([]);
    expect(measuringOf(plain)).toEqual([]);
    for (const ran of [measured, plain]) {
      expect(logOf(ran).warnings).toEqual([]);
      expect(ran.record.warnings).toEqual([]);
    }

    /** With every sample counted from the start of the content, and without the range of the measuring. */
    const contentOf = (ran: Ran): unknown => {
      const { content, contentStart } = finishOf(ran);
      const fromStart = <T extends { readonly sample: number }>(e: T): T => ({ ...e, sample: e.sample - contentStart });
      const { measuring, ...others } = content;
      expect(measuring === undefined).toBe(ran === plain);
      return { ...others, contentEndSample: content.contentEndSample - contentStart, markers: content.markers.map(fromStart),
        visibleChanges: content.visibleChanges.map(fromStart) };
    };
    expect(finishOf(plain).content.visibleChanges).toHaveLength(5);
    expect(finishOf(plain).content.markers).toHaveLength(1);
    expect(contentOf(measured)).toEqual(contentOf(plain));
  });

  it('a change in the content that no action asked for is still reported, once', async () => {
    const ran = await run({ areas: TWO_AREAS, moment: { at: 500, happens: (plugin) => {
      plugin.scroll(SCROLL, { vertical: 0.25, horizontal: 0 });
    } } });
    expect(measuringOf(ran)).not.toEqual([]);
    const { warnings } = logOf(ran);
    expect(warnings.map((w) => w.name)).toEqual(['presentation_changed_unexpectedly']);
    expect(warnings[0]?.message).toMatch(new RegExp(`^${SCROLL} changed \\(\\w+\\) at 5[0-2]\\d ms of the segment`));
    expect(ran.record.warnings).toEqual(warnings);
  });
});

describe('a run without needed areas', () => {
  it('leaves no file, no manifest entry and no time in the log', async () => {
    const ran = await run();
    for (const segment of [TOUR, OUTRO]) {
      expect(fs.existsSync(areasFileOf(ran, segment))).toBe(false);
      expect(logOf(ran, segment).measuring).toBeUndefined();
    }
    expect(await areaEntriesOf(ran)).toEqual([]);
  });

  // engine-base-messages.test.ts compares the same run with the engine's own seam. Here the seam is given and is asked.
  it('sends the messages of the phase base when the seam gives an empty list', async () => {
    const snapshot = readSnapshot(path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json'));
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the snapshot has no presentation schema');
    const demo = fileURLToPath(new URL('../../authoring/examples/profundum/walkthrough-presentation.json', import.meta.url));
    const project = await buildEngineProject(temp.path,
      { demo: fs.readFileSync(demo), snapshot, runConfiguration: TEST_RUN_CONFIGURATION });
    const host = fakeEngineHost({ clock: systemClock, snapshot,
      presentation: { schema: presentation.schema, maxHighlights: presentation.capabilities.maxHighlights } });
    hosts.push(host);
    const capture = scriptedCapture({}, { clock: systemClock });
    const asked: string[] = [];
    const engine = createExecutionEngine({ openHost: host.openHost, createCapture: () => capture, clock: systemClock,
      neededAreas: ({ id }) => {
        asked.push(id);
        return [];
      } });
    const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full',
      dryRun: false, env: project.env, commandLine: ['krate-demo', 'run', project.dir] }));
    if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}`);
    expect(new Set(asked)).toEqual(new Set(result.record.segments.map((s) => s.id)));

    const stored = JSON.parse(fs.readFileSync(new URL('../fixtures/engine/phase23-base-messages.json', import.meta.url), 'utf8')) as
      { readonly messages: readonly { readonly method: string; readonly params: unknown; readonly times: number }[] };
    const expected = stored.messages.flatMap(({ method, params, times }) =>
      Array.from({ length: times }, () => JSON.stringify([method, params])));
    // The words of the stored list for the folder and the run. JSON writes a backslash twice.
    const folder = JSON.stringify(temp.path).slice(1, -1);
    const sent = (host.sessions[0]?.received ?? []).map(({ method, params }) =>
      JSON.stringify([method, params]).replaceAll(folder, '<folder>').replaceAll(result.record.runId, '<run>'));
    const at = sent.findIndex((message, i) => message !== expected[i]);
    expect(at === -1 ? null : { at, stored: expected[at], sent: sent[at] }).toBeNull();
    expect(sent).toHaveLength(expected.length);
  });
});
