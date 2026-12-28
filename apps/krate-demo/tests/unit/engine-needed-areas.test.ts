// SC-007 "the seam" (specs/krate-demo-phase23/spec.md FR-024; plan sections 3.6 "The seam cannot change what is replayed",
// 3.15 and PD19; tasks.md T048): what `EngineDeps.neededAreas` may ask for, when the engine asks, and what no list can
// change. The segments run on the fake engine host with the scripted plugin, the scripted capture and vitest's fake timers.
// What a take with a list does step by step is in engine-measure.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, describe, expect, it } from 'vitest';

import type { ElementAreas } from '../../src/assembly/areas.ts';
import type { Area } from '../../src/capture/area.ts';
import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo, CompiledSegment } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunRequest } from '../../src/engine/index.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactKind } from '../../src/project/kinds.ts';
import type { SegmentArea } from '../../src/validator/semantic-shots.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import {
  driveEngine, makeRunContext, prepareTestRun, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness,
} from '../helpers/engine-run-context.ts';
import type { TestRunContext } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-needed-areas-');
const track = useEngineHarness();
const freshDir = (): string => fs.mkdtempSync(path.join(temp.path, 'run-'));

// ---- The plugin --------------------------------------------------------------------------------------------------------

type Json = Record<string, unknown>;
const STYLES = ['demo_focus', 'measure_dark', 'measure_light'];
const PANEL = 'env.envelope_panel';
const ATTACK = 'env.attack_control';
const CUTOFF = 'filter.cutoff_control';
const SCROLL = 'main.voice_scroll';
const VOICE = 'main.voice_region';
const POPUP = 'osc.wave_popup';
/** Declared, without `highlight`. */
const PLAIN = 'main.plain_control';
/** The contract lets no tooltip offer `highlight`. */
const TOOLTIP = 'filter.cutoff_control.tooltip';

const EXAMPLE = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const SCHEMA: PresentationSchemaDocument = { ...EXAMPLE, highlightStyles: STYLES, elements: [...EXAMPLE.elements,
  { id: PLAIN, type: 'control', label: 'Plain', parent: 'page.main', actions: ['scroll_to'] }] };
const CAPABILITIES: PresentationCapabilities = {
  ...readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities, highlightStyles: STYLES };
const LIVE = { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES };

/** Where the elements are in the 600 x 400 pictures of the scripted capture; the refused ones could be measured too. */
const PLACES: Readonly<Record<string, Area>> = {
  'page.main': { x: 0, y: 0, width: 60, height: 20 }, 'page.filter': { x: 60, y: 0, width: 60, height: 20 },
  'main.filter_tab': { x: 10, y: 30, width: 90, height: 24 }, [CUTOFF]: { x: 300, y: 200, width: 64, height: 48 },
  [PANEL]: { x: 20, y: 170, width: 400, height: 118 }, [ATTACK]: { x: 40, y: 200, width: 37, height: 29 },
  [SCROLL]: { x: 430, y: 40, width: 170, height: 200 }, [VOICE]: { x: 440, y: 50, width: 148, height: 53 },
  [POPUP]: { x: 200, y: 60, width: 80, height: 90 }, [PLAIN]: { x: 500, y: 300, width: 40, height: 40 },
  [TOOLTIP]: { x: 370, y: 200, width: 70, height: 20 },
};

// ---- The file ----------------------------------------------------------------------------------------------------------

const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const page = (pageId: string): Json => ({ type: 'select_page', pageId });
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });
/** `/segments/0/actions`: the layout actions are 2, 6 and 12. */
const ACTIONS: readonly Json[] = [
  /* 0 */ { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 200 }, /* 1 */ wait(300),
  /* 2 */ page('page.filter'), /* 3 */ wait(400), /* 4 */ act('highlight', CUTOFF), /* 5 */ wait(400),
  /* 6 */ page('page.main'), /* 7 */ wait(400), /* 8 */ act('open', POPUP), /* 9 */ wait(400),
  /* 10 */ act('close', POPUP), /* 11 */ wait(400), /* 12 */ act('collapse', PANEL), /* 13 */ wait(400),
];
const ON_FILTER_PAGE = 2;
const BACK_ON_MAIN = 6;
const COLLAPSED = 12;
/** The second segment. Its one layout action has the index that the note has in the first. */
const OTHER_ACTIONS: readonly Json[] = [page('page.filter'), wait(1200)];
const OTHERS_PAGE = 0;

const SEGMENTS = ['tour', 'other'] as const;

function demoFile(): Json {
  const entry = { pageId: 'page.main', panels: [{ elementId: PANEL, expanded: true }] };
  const parts = [ACTIONS, OTHER_ACTIONS].map((actions, i) => {
    const id = String(SEGMENTS[i]);
    return oneSegmentFile(actions, { narration: { id: `${id}_voice`, demoSegmentId: id },
      segment: { id, narrationSegmentId: `${id}_voice`, entry, startTimeMs: i === 0 ? 0 : 2700 } });
  });
  const both = (member: 'segments' | 'narration'): unknown[] => parts.flatMap((p) => p[member] as unknown[]);
  return { ...parts[0], targetDurationMs: 2700 + 1200, segments: both('segments'), narration: both('narration') };
}

const area = (elementId: string, afterAction: number | null): SegmentArea => ({ elementId, afterAction, shotIndexes: [0] });
const GOOD = area(ATTACK, null);
const VALID: readonly SegmentArea[] = [GOOD, area(CUTOFF, ON_FILTER_PAGE)];

// ---- The rig -----------------------------------------------------------------------------------------------------------

/** The engine's question, as the seam got it. */
interface Question {
  readonly segment: CompiledSegment;
  /** The loop's sample and the number of messages at the question. */
  readonly loopSample: number;
  readonly messages: number;
  /** What the capture was called with until then. */
  readonly captureCalls: readonly string[];
}

interface Took {
  readonly rc: TestRunContext;
  readonly result: SegmentRunResult;
  readonly fake: FakeEngineSession;
  readonly questions: readonly Question[];
}

const PER_MS = 48;
const PROCESS = { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 };

/** Runs one segment of `demoFile()` with `areas` from the seam, and with three retries left. */
async function take(areas: readonly SegmentArea[], segmentIndex = 0): Promise<Took> {
  const questions: Question[] = [];
  const rc: TestRunContext = track(await makeRunContext(freshDir(), {
    demo: demoFile(), snapshot: exampleSnapshot(), cfg: { retries: 3, process: PROCESS }, live: LIVE,
    host: { presentation: { schema: SCHEMA, areas: PLACES } },
    deps: { neededAreas: (segment) => {
      const session = rc.host.sessions.at(-1);
      questions.push({ segment, loopSample: session?.core.sampleClock().loopSample ?? -1,
        messages: session?.received.length ?? -1, captureCalls: rc.capture.calls.map((c) => c.method) });
      return areas;
    } } }));
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, segmentIndex));
  const fake = rc.host.sessions[0];
  if (fake === undefined) throw new Error('no session');
  return { rc, result, fake, questions };
}

const KINDS = ['screen-recording', 'plugin-audio', 'execution-log', 'element-areas'] as const satisfies readonly ArtifactKind[];
const fileOf = ({ rc }: Took, kind: ArtifactKind, segment: string = SEGMENTS[0]): string =>
  path.join(rc.ctx.projectDir, ...expectedPath(kind, segment).split('/'));
/** The kinds of the segment's artifacts that have a file or an entry. */
const promoted = (took: Took, segment: string = SEGMENTS[0]): readonly ArtifactKind[] => KINDS.filter((kind) =>
  fs.existsSync(fileOf(took, kind, segment)) || took.rc.ctx.pm.entries().some((e) => e.kind === kind && e.key === segment));

/** The measuring highlights that were sent: `measure_dark <element>`. */
const measuringSent = ({ fake }: Took): readonly string[] => (fake.presentation?.calls ?? []).flatMap((call) => {
  if (call.method !== 'presentation.performAction') return [];
  const { elementId, arguments: args } = call.params.request;
  return args?.style?.startsWith('measure_') === true ? [`${args.style} ${elementId}`] : [];
});

/** The measured pairs with their rectangles, from the promoted file; the case fails here when there is none. */
function measuredOf(took: Took, segment: string = SEGMENTS[0]): ElementAreas['areas'] {
  expect([took.result.outcome, took.result.failure]).toEqual(['completed', undefined]);
  expect(promoted(took, segment)).toEqual(KINDS);
  return (JSON.parse(fs.readFileSync(fileOf(took, 'element-areas', segment), 'utf8')) as ElementAreas).areas;
}

const placed = (areas: readonly SegmentArea[]): unknown =>
  areas.map(({ elementId, afterAction }) => ({ elementId, afterAction, ...PLACES[elementId] }));

/** Refused as a defect of the engine: one attempt, no measuring, nothing promoted, and the host session is given up. */
function expectRefused(took: Took): void {
  const { result } = took;
  expect(result).toMatchObject({ outcome: 'failed', failure: { category: 'engine_defect', path: '/segments/0' } });
  expect(result.failure?.message).toMatch(/^invariant: /);
  expect(result.attempts.map((a) => [a.outcome, a.sessionEnded])).toEqual([['failed', true]]); // the retries are not used
  expect(result.attempts[0]?.log).toMatchObject({ outcome: 'failed', category: 'engine_defect', artifacts: [] });
  expect(measuringSent(took)).toEqual([]);
  expect(promoted(took)).toEqual([]);
  expect(took.fake.exited).toBe(true);
}

// ---- What is refused -----------------------------------------------------------------------------------------------------

describe('an entry of the list that does not fit the segment', () => {
  const BAD: readonly (readonly [string, SegmentArea])[] = [
    ['an element that the plugin does not declare', area('filter.nobody', null)],
    ['an element without the action highlight', area(PLAIN, null)],
    ['a popup', area(POPUP, null)],
    ['a tooltip', area(TOOLTIP, ON_FILTER_PAGE)],
    ['after a wait', area(ATTACK, 1)],
    ['after a note, where another segment has a layout action', area(CUTOFF, OTHERS_PAGE)],
    ['after a highlight', area(CUTOFF, 4)],
    ['after a popup has opened', area(ATTACK, 8)],
    ['after an action that is not there', area(ATTACK, ACTIONS.length)],
    ['after an action with a negative index', area(ATTACK, -1)],
    ['after a part of an action', area(ATTACK, 2.5)],
  ];

  it.each(BAD)('%s: engine_defect, and nothing is promoted', async (_name, bad) => {
    expectRefused(await take([bad]));
  });

  it.each([['an unknown element', BAD[0]], ['a popup', BAD[2]], ['a wait', BAD[4]]] as const)(
    '%s behind a valid entry: refused before the valid one is measured', async (_name, bad) => {
      if (bad === undefined) throw new Error('no such entry');
      expectRefused(await take([GOOD, bad[1]]));
    });

  it('the same entry is measured in the segment whose layout action it names', async () => {
    const entry = area(CUTOFF, OTHERS_PAGE);
    const took = await take([entry], 1);
    expect(measuredOf(took, SEGMENTS[1])).toEqual(placed([entry]));
  });
});

describe('the length of the list', () => {
  const ON_MAIN = ['page.main', 'page.filter', PANEL, ATTACK, SCROLL, VOICE];
  const ON_FILTER = ['page.main', 'page.filter', 'main.filter_tab', CUTOFF];
  const SEVENTEEN: readonly SegmentArea[] = [...ON_MAIN.map((id) => area(id, null)),
    ...ON_FILTER.map((id) => area(id, ON_FILTER_PAGE)), ...ON_MAIN.map((id) => area(id, BACK_ON_MAIN)), area(PANEL, COLLAPSED)];

  it('17 areas are refused', async () => {
    expect(SEVENTEEN).toHaveLength(17);
    expectRefused(await take(SEVENTEEN));
  });

  it.each([['the first', SEVENTEEN.slice(0, 16)], ['the last', SEVENTEEN.slice(1)]] as const)(
    '%s 16 of them are measured', async (_name, areas) => {
      expect(measuredOf(await take(areas))).toEqual(placed(areas));
    });
});

// ---- A valid list ----------------------------------------------------------------------------------------------------------

describe('a valid list', () => {
  /** The messages until the engine asks, without the looks at the loop and with every sample counted from the content's start. */
  function messagesUntilAsked({ rc, fake, questions }: Took): readonly string[] {
    const started = rc.events.find((e) => e.type === 'take_started');
    if (started === undefined) throw new Error('no take');
    return fake.received.slice(0, questions[0]?.messages ?? 0).filter((m) => m.method !== 'process.stats').map(({ method, params }) =>
      `${method} ${JSON.stringify(params, (key, value: unknown) => (key === 'atSample' && typeof value === 'number'
        ? value - started.contentStartSample : value))}`.replaceAll(/\brun-\w{6}\b/g, '<folder>')); // `freshDir`
  }
  const uploadsOf = ({ fake }: Took): number => fake.received.filter((m) => m.method === 'schedule.upload').length;
  /** What the log says of every action, without its wall times and the few samples by which a look differs. */
  const actionsOf = ({ result }: Took): unknown =>
    result.attempts[0]?.log?.actions.map(({ path: at, type, status }) => ({ at, type, status }));

  it('is measured, and what is replayed is that of a take without a list', async () => {
    const measured = await take(VALID);
    const plain = await take([]);
    expect(measuredOf(measured)).toEqual(placed(VALID));
    expect(measuringSent(measured)).toEqual([ATTACK, CUTOFF].flatMap((id) => [`measure_dark ${id}`, `measure_light ${id}`]));
    expect([plain.result.outcome, measuringSent(plain)]).toEqual(['completed', []]);

    const replayed = messagesUntilAsked(measured);
    expect(replayed.filter((m) => m.startsWith('schedule.upload '))).toHaveLength(uploadsOf(measured)); // none after it
    expect(uploadsOf(measured)).toBeGreaterThan(0);
    expect(replayed).toEqual(messagesUntilAsked(plain));
    expect(actionsOf(measured)).toEqual(actionsOf(plain));
  });

  it.each([['with areas', VALID], ['that is empty', []]] as const)(
    'the engine asks for a list %s once, when the content has ended and before the take does', async (_name, areas) => {
      const { rc, result, questions } = await take(areas);
      expect(result.outcome).toBe('completed');
      expect(questions).toHaveLength(1);
      const [question] = questions;
      const [segment] = rc.ctx.compiled.segments;
      const started = rc.events.find((e) => e.type === 'take_started');
      if (question === undefined || segment === undefined || started === undefined) throw new Error('unreachable');
      expect(question.segment).toBe(segment);
      expect(question.loopSample).toBeGreaterThanOrEqual(started.contentStartSample + segment.durationSamples);
      expect(question.captureCalls).toContain('start');
      expect(question.captureCalls).not.toContain('finish');
    });
});

// ---- The guard of the schedule ------------------------------------------------------------------------------------------------

describe('requireIssuedFor', () => {
  const hosts: FakeEngineHost[] = [];
  afterEach(async () => {
    for (const host of hosts.splice(0)) for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
    await settleEngine();
  });

  /** An engine whose stage "compile" gives `change` of the real result, and the request for a run of the file. */
  async function engineWith(change: (compiled: CompiledDemo) => CompiledDemo): Promise<{ readonly host: FakeEngineHost;
    readonly starts: () => number; readonly engine: ReturnType<typeof createExecutionEngine>; readonly request: RunRequest }> {
    const snapshot = { ...exampleSnapshot(), presentation: { capabilities: CAPABILITIES, schema: SCHEMA } };
    const project = await buildEngineProject(freshDir(), { demo: demoFile(), snapshot,
      runConfiguration: { ...TEST_RUN_CONFIGURATION, process: PROCESS, retries: 0 } });
    const host = fakeEngineHost({ clock: systemClock, snapshot, presentation: { schema: SCHEMA, areas: PLACES } });
    hosts.push(host);
    const capture = scriptedCapture({}, { clock: systemClock });
    const seams: Partial<EngineDeps> = { openHost: host.openHost, createCapture: () => capture, clock: systemClock,
      compile: async (validated, options) => change(await compile(validated, options)) };
    return { host, starts: () => capture.calls.filter((c) => c.method === 'start').length, engine: createExecutionEngine(seams),
      request: { projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false, env: project.env,
        commandLine: ['krate-demo', 'run', project.dir] } };
  }

  /** The segments with `areas` as what they need. */
  const needing = (compiled: CompiledDemo, areas: readonly SegmentArea[]): CompiledDemo => ({ ...compiled,
    segments: compiled.segments.map((segment) => ({ ...segment, neededAreas: areas })) });

  it.each([
    ['a copy', (compiled: CompiledDemo) => ({ ...compiled })],
    ['a deep copy', (compiled: CompiledDemo) => structuredClone(compiled)],
    ['one with other needed areas', (compiled: CompiledDemo) => needing(compiled, [GOOD])],
    ['one with an empty list of needed areas', (compiled: CompiledDemo) => needing(compiled, [])],
  ] as const)('%s of the compiled demo is refused, in a run and in a dry run', async (_name, change) => {
    const { host, starts, engine, request } = await engineWith(change);
    const result = await driveEngine(engine.run(request));
    expect(result).toMatchObject({ kind: 'ran', exitCode: 4, record: { category: 'engine_defect',
      segments: [{ outcome: 'not_run' }, { outcome: 'not_run' }] } });
    const sent = host.sessions.flatMap((s) => s.received.map((m) => m.method));
    expect(sent).not.toContain('editor.open');
    expect(sent).not.toContain('schedule.upload');
    expect(starts()).toBe(0);

    const dry = await engineWith(change);
    const error: unknown = await driveEngine(dry.engine.run({ ...dry.request, dryRun: true })).then(() => null, (e: unknown) => e);
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect(dry.host.spawns).toHaveLength(0);
  });

  it('the result itself is accepted', async () => {
    const { starts, engine, request } = await engineWith((compiled) => compiled);
    const result = await driveEngine(engine.run(request));
    expect(result).toMatchObject({ kind: 'ran', exitCode: 0 });
    expect(starts()).toBe(2);
  });
});
