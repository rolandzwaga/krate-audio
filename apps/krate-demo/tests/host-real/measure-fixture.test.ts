// SC-037, its rules on the fixture plugin: the measuring's operations and their times on a real editor, without a
// recorder (specs/krate-demo-phase23/spec.md SC-037, FR-026, FR-030; plan.md sections 3.6, 8.4 and 8.5 step 5; tasks.md
// T049). The places in the picture need a recording: lane M23 measures those on Profundum, after this case.
//
// OPT-IN, and no agent runs it: it opens a real editor window. Lane M23 runs it on the user's unlocked desktop with
// `npm run test:host -- tests/host-real/measure-fixture.test.ts` and KRATE_DEMO_HOST_EXE (the built krate_demo_host.exe),
// KRATE_DEMO_FIXTURE_VST3 (the fixture bundle in the build tree, never a system VST3 folder) and
// KRATE_DEMO_PRESENTATION_EDITOR=1. Every file it writes is in the per-test directory of `useRealHostTempDir`.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, describe, expect, it } from 'vitest';

import type { CompiledSegment, LiveAction } from '../../src/engine/compile.ts';
import { measureElements } from '../../src/engine/measure.ts';
import type { MeasureIo } from '../../src/engine/measure.ts';
import { systemClock, waitUntil } from '../../src/host/clock.ts';
import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, HostPresentationApi, PluginAnswer } from '../../src/host/index.ts';
import type { StartedOperation, StateChangeRequest } from '../../src/host/presentation-types.ts';
import { validateIncoming } from '../../src/host/schemas.ts';
import type { HostEvent } from '../../src/host/types.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import type { SegmentArea } from '../../src/validator/semantic-shots.ts';
import { TIMING_CLASS } from '../../src/validator/types.ts';
import { fixtureParameterMap, requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3', 'KRATE_DEMO_PRESENTATION_EDITOR']);
if (ENV.KRATE_DEMO_PRESENTATION_EDITOR !== '1') {
  throw new Error('this case opens an editor window: it needs KRATE_DEMO_PRESENTATION_EDITOR=1');
}
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const FIXTURE_VST3 = envValue('KRATE_DEMO_FIXTURE_VST3');

/** The elements of fixture_provider.cpp `kElements` this case uses. */
const CONTROLS_TAB = 'main.controls_tab';
const ABOUT_TAB = 'main.about_tab';
const TONE_PANEL = 'controls.tone_panel';
const NOTES_REGION = 'about.notes_region';

const SAMPLE_RATE = 48_000;
const FRAME_RATE = 60;
const SAMPLES_PER_FRAME = SAMPLE_RATE / FRAME_RATE;
const POLL_MS = 5;

/** The bars of SC-037. */
const MAX_FIXED_MS = 1000;
const MAX_AREA_MS = 500;

/** The content's end, a moment the run has not reached when the measuring is asked for. */
const AFTER_SAMPLE = SAMPLE_RATE;

function layoutAction(at: number, action: 'collapse' | 'select' | 'scroll_to', elementId: string): LiveAction {
  const timingClass = TIMING_CLASS({ type: 'presentation', action });
  if (timingClass === null) throw new Error(`${action} has no timing class`);
  return {
    path: `/segments/0/actions/${String(at)}`, type: 'presentation', atMs: at * 100, sample: (at * SAMPLE_RATE) / 10,
    timingClass, presentation: { action, elementId },
  };
}

/** The entry opens the panel on the first page; the layout actions lead to an element of the other page. */
const SEGMENT: CompiledSegment = {
  id: 'measuring', index: 0, startTimeMs: 0, actionCount: 3, durationMs: 1000, durationSamples: AFTER_SAMPLE,
  entry: {
    parameters: [], page: { pageId: CONTROLS_TAB, tabs: [CONTROLS_TAB] }, panels: [{ elementId: TONE_PANEL, expanded: true }],
  },
  transitions: [], spans: [], clears: [], midi: [],
  liveActions: [
    layoutAction(0, 'collapse', TONE_PANEL), layoutAction(1, 'select', ABOUT_TAB), layoutAction(2, 'scroll_to', NOTES_REGION),
  ],
  markers: [], dry: { params: [], notes: [], controllers: [] },
};

/** Two areas in two states: the entry's, and the one after the last layout action. */
const AREAS: readonly SegmentArea[] = [
  { elementId: TONE_PANEL, afterAction: null, shotIndexes: [0] },
  { elementId: NOTES_REGION, afterAction: 2, shotIndexes: [1] },
];

const fills = (elementId: string): readonly string[] =>
  [`highlight ${elementId} measure_dark`, `highlight ${elementId} measure_light`, `clear_highlight ${elementId}`];

/** FR-026 from the entry on: each area comes right after the state it names. */
const EXPECTED_FROM_ENTRY: readonly string[] = [
  `set ${CONTROLS_TAB} selected true`, `set ${TONE_PANEL} expanded true`,
  ...fills(TONE_PANEL),
  `collapse ${TONE_PANEL}`, `select ${ABOUT_TAB}`, `scroll_to ${NOTES_REGION}`,
  ...fills(NOTES_REGION),
];

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function valueOf<T>(answer: PluginAnswer<T>): T {
  if (!answer.ok) throw new Error(`the plugin refused: ${answer.error.code}: ${answer.error.message}`);
  return answer.value;
}

interface OperationTrace {
  /** What each operation does, in the order of the requests; one text for each change of a `setState`. */
  readonly requested: string[];
  readonly startedIds: number[];
  /** The operations whose wait ended `completed`, in the order of the answers. */
  readonly completedIds: number[];
  /** What was requested while an earlier operation had not ended. */
  readonly overlapping: string[];
}

/** `api` with a trace of its changing operations; every call goes to the plugin unchanged. */
function traced(api: HostPresentationApi, trace: OperationTrace): HostPresentationApi {
  const begin = async (
    what: readonly string[], request: () => Promise<PluginAnswer<StartedOperation>>,
  ): Promise<PluginAnswer<StartedOperation>> => {
    if (trace.completedIds.length < trace.startedIds.length) trace.overlapping.push(...what);
    trace.requested.push(...what);
    const answer = await request();
    if (answer.ok) trace.startedIds.push(answer.value.operationId);
    return answer;
  };
  const changesOf = ({ changes }: StateChangeRequest): readonly string[] =>
    changes.map(({ elementId, property, value }) => `set ${elementId} ${property} ${String(value)}`);
  return {
    ...api,
    performAction: (request) => {
      const style = request.arguments?.style;
      return begin([`${request.action} ${request.elementId}${style === undefined ? '' : ` ${style}`}`],
        () => api.performAction(request));
    },
    setState: (request) => begin(changesOf(request), () => api.setState(request)),
    clearAllHighlights: (options) => begin(['clear_all_highlights'], () => api.clearAllHighlights(options)),
    resetState: (options) => begin(['reset'], () => api.resetState(options)),
    waitForOperation: async (operationId, timeoutMs) => {
      const answer = await api.waitForOperation(operationId, timeoutMs);
      if (answer.outcome === 'ended' && answer.record.status === 'completed') trace.completedIds.push(operationId);
      return answer;
    },
  };
}

describe('the measuring on the real fixture editor (opt-in)', () => {
  const temp = useRealHostTempDir();
  let open: HostAdapter | undefined;

  // Registered after the temp-dir hooks, so it runs before the directory is removed: no host outlives a failed case.
  afterEach(async () => {
    const left = open;
    open = undefined;
    // The host may have ended already; the case's own assertion is then the reported failure.
    await left?.shutdown().catch(() => undefined);
  });

  it('SC-037: two areas in two states, the operations end in order and in time, the events are contract-valid', async () => {
    const recordDir = path.join(temp.path, 'record');
    const workDir = path.join(temp.path, 'work');
    fs.mkdirSync(recordDir);
    fs.mkdirSync(workDir);
    const notifications: Extract<HostEvent, { readonly method: 'presentation.events' }>[] = [];
    const adapter = await openHostSession({
      hostExe: HOST_EXE, modulePath: FIXTURE_VST3, parameterMap: fixtureParameterMap(), presetMap: { entries: [] },
      recordDir, workDir,
      onEvent: (event) => {
        if (event.method === 'presentation.events') notifications.push(event);
      },
    });
    open = adapter;
    await adapter.configure({ sampleRate: SAMPLE_RATE, pacing: 'realtime' });
    await adapter.presentation.openEditor('krate-demo-measure-fixture');

    const schema = valueOf(await adapter.presentationApi.getSchema());
    const { pluginId, schemaRevision, schemaGeneration } = schema;
    const trace: OperationTrace = { requested: [], startedIds: [], completedIds: [], overlapping: [] };
    const sampleNow = async (): Promise<number> => Number((await adapter.stats()).samples);
    const io: MeasureIo = {
      presentation: {
        api: traced(adapter.presentationApi, trace), clock: systemClock, index: indexSchema(schema),
        identity: { pluginId, schemaRevision, schemaGeneration }, sampleNow,
      },
      waitUntilSample: async (sample) => {
        while (await sampleNow() < sample) await waitUntil(systemClock, systemClock.now() + POLL_MS);
      },
      checkStop: () => undefined,
      sampleRate: SAMPLE_RATE, frameRate: FRAME_RATE,
    };

    await adapter.start(path.join(temp.path, 'measuring.wav'), { startSample: 0 });
    const outcome = await measureElements(io, SEGMENT, AREAS, AFTER_SAMPLE);
    if (!outcome.ok) throw new Error(`the measuring failed: ${outcome.failure.path}: ${outcome.failure.message}`);
    const endedAt = await sampleNow();

    // FR-026: the reset first, then the entry, the areas and the layout actions, each only after the one before it ended.
    expect(trace.requested[0]).toBe('reset');
    expect(trace.requested.slice(trace.requested.findIndex((what) => what.startsWith('set ')))).toEqual(EXPECTED_FROM_ENTRY);
    expect(trace.overlapping).toEqual([]);
    expect(trace.completedIds).toEqual(trace.startedIds);

    // FR-025, FR-026: after the content, and each fill stands for at least six frames.
    const { range, areas, log } = outcome;
    expect(range.startSample).toBeGreaterThanOrEqual(AFTER_SAMPLE);
    expect(range.endSample).toBeLessThanOrEqual(endedAt);
    expect(areas).toMatchObject(AREAS);
    let previous = range.startSample;
    for (const { elementId, darkSample, lightSample } of areas) {
      expect(darkSample, elementId).toBeGreaterThan(previous);
      expect(lightSample - darkSample, elementId).toBeGreaterThanOrEqual(6 * SAMPLES_PER_FRAME);
      previous = lightSample;
    }
    expect(previous).toBeLessThan(range.endSample);

    // FR-030 and the bars of SC-037.
    expect(log.fixedMs).toBeGreaterThan(0);
    expect(log.fixedMs).toBeLessThanOrEqual(MAX_FIXED_MS);
    expect(log.areas.map(({ elementId, afterAction }) => ({ elementId, afterAction })))
      .toEqual(AREAS.map(({ elementId, afterAction }) => ({ elementId, afterAction })));
    for (const { elementId, ms } of log.areas) {
      expect(ms, elementId).toBeGreaterThan(0);
      expect(ms, elementId).toBeLessThanOrEqual(MAX_AREA_MS);
    }

    // The plugin's own account: every notification fits its contract, none was lost, and each fill was really shown.
    for (const { method, params } of notifications) {
      expect(validateIncoming({ jsonrpc: '2.0', protocol: 1, method, params })).toEqual({ ok: true });
      expect(params.dropped).toBeUndefined();
    }
    const events = notifications.flatMap(({ params }) => params.events);
    expect(events.filter(({ type }) => type === 'action_failed')).toEqual([]);
    expect(events.filter(({ type }) => type === 'action_completed').map(({ operationId }) => operationId))
      .toEqual(trace.startedIds);
    const stylesShown = events.flatMap((event) =>
      event.type === 'presentation_state_changed' && event.state.highlighted !== undefined
        ? [`${event.elementId} ${event.state.highlighted.style}`] : []);
    expect(stylesShown).toEqual(AREAS.flatMap(({ elementId }) =>
      [`${elementId} measure_dark`, `${elementId} measure_light`]));

    // Nothing stays filled.
    const { state } = valueOf(await adapter.presentationApi.getState());
    expect(Object.entries(state.elements).filter(([, { highlighted }]) => highlighted !== undefined)).toEqual([]);

    await adapter.stop();
    await adapter.presentation.closeEditor();
    open = undefined;
    expect((await adapter.shutdown()).outcome).toBe('stopped');
  });
});
