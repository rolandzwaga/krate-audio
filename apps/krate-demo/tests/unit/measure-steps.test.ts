// The measuring's steps, the failure of an area and the reading of the frames, over the scripted plugin
// (specs/krate-demo-phase23/plan.md sections 2.2, 3.6 and 4.3; tasks.md T041; FR-026, FR-028, FR-030). No pipe, no host
// process and no video file is involved; the clock is vitest's.

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import type { Area } from '../../src/capture/area.ts';
import type { FrameSource } from '../../src/capture/seams.ts';
import type { CompiledSegment, LiveAction } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { areaFailure, measureElements, readAreas } from '../../src/engine/measure.ts';
import type { MeasuredArea, MeasureIo, MeasureOutcome } from '../../src/engine/measure.ts';
import { systemClock } from '../../src/host/clock.ts';
import { createPresentationApi } from '../../src/host/presentation-api.ts';
import type { PresentationLink } from '../../src/host/presentation-api.ts';
import type { ContractError, PresentationElement, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import type { SegmentArea } from '../../src/validator/semantic-shots.ts';
import { TIMING_CLASS } from '../../src/validator/types.ts';
import { FakePresentation } from '../helpers/fake-presentation.ts';
import type { FakeMeasuringFault, FakePresentationCall, FakePresentationScript } from '../helpers/fake-presentation.ts';

// ---- The plugin and the segment --------------------------------------------------------------------------------------

const control = (id: string, parent: string): PresentationElement =>
  ({ id, type: 'control', label: id, parent, actions: ['highlight', 'clear_highlight'] });

const SCHEMA: PresentationSchemaDocument = {
  apiVersion: { major: 1, minor: 0 }, pluginId: 'scripted_synth', schemaRevision: 3, schemaGeneration: 2,
  elements: [
    { id: 'page.main', type: 'tab', label: 'Main', actions: ['select'], default: { selected: true } },
    { id: 'page.mod', type: 'tab', label: 'Mod', actions: ['select'], default: { selected: false } },
    { id: 'mod.panel', type: 'panel', label: 'Shape', parent: 'page.mod', actions: ['expand', 'collapse'] },
    { id: 'mod.extra', type: 'panel', label: 'Extra', parent: 'page.mod', actions: ['expand', 'collapse'],
      default: { expanded: true } },
    control('main.cutoff', 'page.main'),
    control('mod.rate', 'page.mod'),
    control('mod.depth', 'page.mod'),
  ],
  actionTypes: ['select', 'expand', 'collapse', 'highlight', 'clear_highlight'],
  capabilities: ['tab_selection', 'panel_expansion', 'highlighting', 'state_inspection'],
  highlightStyles: ['demo_focus', 'measure_dark', 'measure_light'],
};
const IDENTITY = { pluginId: 'scripted_synth', schemaRevision: 3, schemaGeneration: 2 };
const SEGMENT = 2;
const at = (action: number): string => `/segments/${String(SEGMENT)}/actions/${String(action)}`;

const presentation = (action: number, what: NonNullable<LiveAction['presentation']>): LiveAction => ({
  path: at(action), type: 'presentation', atMs: action * 1000, sample: action * 48_000,
  timingClass: TIMING_CLASS({ type: 'presentation', action: what.action }) ?? 'must_complete', presentation: what,
});

/** Starts on the page `page.mod` with two panels set; 1, 4 and 6 are its layout actions. */
const segment: CompiledSegment = {
  id: 'intro', index: SEGMENT, startTimeMs: 0, actionCount: 7, durationMs: 8000, durationSamples: 384_000,
  entry: { parameters: [], page: { pageId: 'page.mod', tabs: ['page.mod'] },
    panels: [{ elementId: 'mod.panel', expanded: true }, { elementId: 'mod.extra', expanded: false }] },
  transitions: [], spans: [], clears: [], midi: [], markers: [], dry: { params: [], notes: [], controllers: [] },
  liveActions: [
    { path: at(0), type: 'load_preset', atMs: 0, sample: 0, timingClass: 'must_complete', presetId: 'preset.one' },
    presentation(1, { action: 'collapse', elementId: 'mod.panel' }),
    presentation(2, { action: 'highlight', elementId: 'mod.rate', arguments: { style: 'demo_focus' } }),
    presentation(3, { action: 'clear_highlight', elementId: 'mod.rate' }),
    { path: at(4), type: 'select_page', atMs: 4000, sample: 192_000, timingClass: 'must_complete', pageId: 'page.main',
      pageTabs: ['page.main'] },
    presentation(6, { action: 'reset_presentation_state' }),
  ],
};
const PLAIN: CompiledSegment = { ...segment, entry: { parameters: [] } };

const area = (elementId: string, afterAction: number | null, ...shotIndexes: number[]): SegmentArea =>
  ({ elementId, afterAction, shotIndexes });
/** Two areas in the entry state, one after the action 4; not in the order of the states. */
const AREAS: readonly SegmentArea[] = [area('main.cutoff', 4, 0), area('mod.rate', null, 2, 4), area('mod.depth', null, 5)];

// ---- The rig ---------------------------------------------------------------------------------------------------------

const SAMPLE_RATE = 48_000;
/** Every operation takes this long. */
const OPERATION_MS = 3;
const samplesNow = (): number => Math.floor((systemClock.now() * SAMPLE_RATE) / 1000);

interface RigOptions {
  readonly frameRate?: number;
  /** Beside the time every operation takes. */
  readonly script?: (call: FakePresentationCall) => FakePresentationScript | undefined;
  /** Asked before the plugin: an error of the host itself. */
  readonly hostFails?: () => boolean;
  /** Asked with the number of the question, from 1: whether the run was stopped. */
  readonly stopped?: (question: number) => boolean;
  readonly areas?: Readonly<Record<string, Area>>;
  readonly measuringFault?: (elementId: string) => FakeMeasuringFault | undefined;
}

/** `order`: the operations by their word, and `ended`, `wait` and `stop?` between them. */
interface Rig { readonly plugin: FakePresentation; readonly io: MeasureIo; readonly order: readonly string[] }

class Stopped extends Error {}

/**
 * One text for a request that starts an operation, null for a query or a wait. An expansion has the same text as an action
 * and as a change of the state.
 */
function operationOf(call: FakePresentationCall): string | null {
  switch (call.method) {
    case 'presentation.resetState': return 'reset';
    case 'presentation.clearAllHighlights': return 'clear all';
    case 'presentation.setState':
      return call.params.request.changes.map(({ elementId, property, value }) => (property === 'expanded'
        ? `${value ? 'expand' : 'collapse'} ${elementId}` : `${property} ${elementId} ${String(value)}`)).join(', ');
    case 'presentation.performAction': {
      const { action, elementId, arguments: args } = call.params.request;
      return `${action} ${elementId}${args?.style === undefined ? '' : ` ${args.style}`}`;
    }
    default: return null;
  }
}

function openRig({ frameRate = 60, script, hostFails, stopped, areas, measuringFault }: RigOptions = {}): Rig {
  const order: string[] = [];
  let questions = 0;
  const plugin = new FakePresentation({
    schema: SCHEMA,
    script: (call) => {
      const operation = operationOf(call);
      if (operation !== null) order.push(operation);
      return { delayMs: OPERATION_MS, ...script?.(call) };
    },
    ...(areas === undefined ? {} : { areas }), ...(measuringFault === undefined ? {} : { measuringFault }),
  }, { clock: systemClock, sample: samplesNow, notify: () => undefined });
  plugin.editorOpened();
  const link = {
    capabilities: { hostVersion: '0.3.0', presentation: { rung: 2 } },
    call: async (method: string, params: unknown): Promise<unknown> => {
      if (hostFails?.() === true) throw new Error('the host is gone');
      const answer = await plugin.handle(method, params);
      if (answer === 'none' || 'error' in answer) throw new Error('the rig needs a result');
      if (method === 'presentation.waitForOperation') order.push('ended');
      return answer.result;
    },
  } as PresentationLink;
  return {
    plugin, order,
    io: {
      presentation: { api: createPresentationApi(link), clock: systemClock, index: indexSchema(SCHEMA), identity: IDENTITY,
        sampleNow: () => Promise.resolve(samplesNow()) },
      sampleRate: SAMPLE_RATE, frameRate,
      waitUntilSample: async (sample) => {
        order.push('wait');
        while (samplesNow() < sample) {
          await new Promise<void>((resolve) => {
            systemClock.setTimeout(resolve, 1);
          });
        }
      },
      checkStop: () => {
        questions += 1;
        order.push('stop?');
        if (stopped?.(questions) === true) throw new Stopped();
      },
    },
  };
}

/** Runs the timers until `promise` has settled, for at most 30 s of their time. */
async function settle<T>(promise: Promise<T>): Promise<T> {
  const seen = { settled: false };
  const mark = (): void => {
    seen.settled = true;
  };
  promise.then(mark, mark);
  for (let ms = 0; ms < 30_000 && !seen.settled; ms += 1) await vi.advanceTimersByTimeAsync(1);
  if (!seen.settled) throw new Error('not settled after 30 s');
  return promise;
}

const AFTER_SAMPLE = 9600;
const measure = (rig: Rig, areas: readonly SegmentArea[] = AREAS, seg = segment): Promise<MeasureOutcome> =>
  settle(measureElements(rig.io, seg, areas, AFTER_SAMPLE));

async function measured(rig: Rig, areas?: readonly SegmentArea[], seg?: CompiledSegment):
Promise<Extract<MeasureOutcome, { ok: true }>> {
  const outcome = await measure(rig, areas, seg);
  if (!outcome.ok) throw new Error(outcome.failure.message);
  return outcome;
}

const operationCalls = (rig: Rig): FakePresentationCall[] => rig.plugin.calls.filter((call) => operationOf(call) !== null);
const operations = (rig: Rig): string[] => rig.plugin.calls.flatMap((call) => operationOf(call) ?? []);
const sampleOf = (call: FakePresentationCall | undefined): number => call?.sample ?? Number.NaN;

const ENTRY = ['reset', 'selected page.mod true', 'expand mod.panel', 'collapse mod.extra'];
const shown = (id: string): string[] =>
  [`highlight ${id} measure_dark`, `highlight ${id} measure_light`, `clear_highlight ${id}`];

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(() => {
  vi.useRealTimers();
});

// ---- The operations --------------------------------------------------------------------------------------------------

describe('the steps (FR-026)', () => {
  it('nothing is sent before afterSample', async () => {
    const rig = openRig();
    await measured(rig);
    expect(sampleOf(rig.plugin.calls[0])).toBeGreaterThanOrEqual(AFTER_SAMPLE);
  });

  it('reset, the entry, the layout actions in order, and the areas of a state right after it', async () => {
    const rig = openRig();
    await measured(rig);
    expect(operations(rig)).toEqual([
      ...ENTRY, ...shown('mod.rate'), ...shown('mod.depth'),
      'collapse mod.panel', 'selected page.main true', ...shown('main.cutoff'),
    ]);
  });

  it('the last clearing is the last operation: no layout action follows it', async () => {
    const rig = openRig();
    await measured(rig, [area('mod.rate', 1, 0)]);
    expect(operations(rig)).toEqual([...ENTRY, 'collapse mod.panel', ...shown('mod.rate')]);
  });

  it('a segment without an entry page and panels starts with the reset alone', async () => {
    const rig = openRig();
    await measured(rig, [area('main.cutoff', null, 0)], PLAIN);
    expect(operations(rig)).toEqual(['reset', ...shown('main.cutoff')]);
  });

  it('every operation has ended before the next step', async () => {
    const rig = openRig();
    await measured(rig);
    const steps = rig.order.filter((what) => what !== 'stop?' && what !== 'wait');
    expect(steps).toEqual(operations(rig).flatMap((operation) => [operation, 'ended']));
  });

  it.each([30, 60])('at %i frames per second each picture is held for eight frames and read in the sixth', async (frameRate) => {
    const rig = openRig({ frameRate });
    const { areas } = await measured(rig);
    const frame = SAMPLE_RATE / frameRate;
    const calls = operationCalls(rig);
    expect(areas.map(({ elementId }) => elementId)).toEqual(['mod.rate', 'mod.depth', 'main.cutoff']);
    for (const { elementId, darkSample, lightSample } of areas) {
      const first = calls.findIndex((call) => operationOf(call) === `highlight ${elementId} measure_dark`);
      for (const [step, sample] of [[first, darkSample], [first + 1, lightSample]] as const) {
        const ended = sampleOf(calls[step]) + (OPERATION_MS * SAMPLE_RATE) / 1000;
        expect(Number.isInteger(sample)).toBe(true);
        expect(Math.floor((sample - ended) / frame) + 1).toBe(6);
        expect(sampleOf(calls[step + 1]) - ended).toBeGreaterThanOrEqual(8 * frame);
        expect(sampleOf(calls[step + 1]) - ended).toBeLessThan(9 * frame);
      }
    }
  });

  it('the areas keep their shots and moments', async () => {
    const { areas } = await measured(openRig());
    expect(areas.map(({ elementId, afterAction, shotIndexes }) => ({ elementId, afterAction, shotIndexes })))
      .toEqual([AREAS[1], AREAS[2], AREAS[0]]);
  });

  it('an area after an action that is no layout action is a defect of the caller, and nothing is sent', async () => {
    const rig = openRig();
    await expect(measure(rig, [area('mod.rate', 2, 0)])).rejects.toThrow(EngineError);
    expect(rig.plugin.calls).toEqual([]);
  });
});

describe('the times (FR-030)', () => {
  it('the log has the time of the fixed part and of each area, and no place', async () => {
    const { log } = await measured(openRig());
    expect(Object.keys(log).sort()).toEqual(['areas', 'fixedMs']);
    // Six operations: the reset, the page, two panels, two layout actions.
    expect(log.fixedMs).toBeGreaterThanOrEqual(6 * OPERATION_MS);
    expect(log.fixedMs).toBeLessThan(100);
    expect(log.areas.map(({ elementId, afterAction }) => [elementId, afterAction]))
      .toEqual([['mod.rate', null], ['mod.depth', null], ['main.cutoff', 4]]);
    for (const entry of log.areas) {
      expect(Object.keys(entry).sort()).toEqual(['afterAction', 'elementId', 'ms']);
      expect(entry.ms).toBeGreaterThanOrEqual((16 * 1000) / 60);
      expect(entry.ms).toBeLessThan(350);
    }
  });

  it('the range runs from the first operation to the end of the last clearing', async () => {
    const rig = openRig();
    const { range } = await measured(rig);
    const calls = operationCalls(rig);
    const oneMs = SAMPLE_RATE / 1000;
    const lastEnd = sampleOf(calls.at(-1)) + OPERATION_MS * oneMs;
    expect(range.startSample).toBeGreaterThanOrEqual(AFTER_SAMPLE);
    expect(range.startSample).toBeLessThanOrEqual(sampleOf(calls[0]));
    expect(sampleOf(calls[0]) - range.startSample).toBeLessThanOrEqual(oneMs);
    expect(range.endSample).toBeGreaterThanOrEqual(lastEnd);
    expect(range.endSample - lastEnd).toBeLessThanOrEqual(oneMs);
  });
});

// ---- A stop, a failure -----------------------------------------------------------------------------------------------

describe('a stop', () => {
  it('is asked for before and after every operation, and after every wait', async () => {
    const rig = openRig();
    await measured(rig);
    const { order } = rig;
    for (const [i, what] of order.entries()) {
      if (what === 'stop?') continue;
      const operation = what !== 'ended' && what !== 'wait';
      expect(order[i + 1], `after ${what} (${String(i)})`).toBe(operation ? 'ended' : 'stop?');
      if (operation) expect(order[i - 1], `before ${what} (${String(i)})`).toBe('stop?');
    }
  });

  it('leaves at once, whatever the step', async () => {
    const whole = openRig();
    await measured(whole);
    const questions = whole.order.filter((what) => what === 'stop?').length;
    expect(questions).toBeGreaterThanOrEqual(2 * operations(whole).length);
    for (let question = 1; question <= questions; question += 1) {
      const rig = openRig({ stopped: (n) => n === question });
      await expect(measure(rig), `question ${String(question)}`).rejects.toThrow(Stopped);
      const sent = rig.plugin.calls.length;
      await vi.advanceTimersByTimeAsync(1000);
      expect(rig.order.at(-1)).toBe('stop?');
      expect(rig.plugin.calls).toHaveLength(sent);
    }
  });

  it('counts before the failure of an operation that it ended', async () => {
    let cancelled = false;
    const rig = openRig({
      script: (call) => {
        if (operationOf(call) !== 'highlight mod.rate measure_light') return undefined;
        cancelled = true;
        return { end: { code: 'operation_cancelled', message: 'Reset.' } };
      },
      stopped: () => cancelled,
    });
    await expect(measure(rig)).rejects.toThrow(Stopped);
  });
});

const REFUSAL: ContractError = { code: 'element_unavailable', reason: 'not_now', message: 'The plugin says no.' };
const refuses = (operation: string): RigOptions =>
  ({ script: (call) => (operationOf(call) === operation ? { refuse: REFUSAL } : undefined) });

describe('a failed operation (FR-028)', () => {
  it.each(shown('mod.depth'))("%s: the finding is the area's, and nothing follows", async (operation) => {
    const rig = openRig(refuses(operation));
    const outcome = await measure(rig);
    if (outcome.ok) throw new Error('it was refused');
    expect(outcome.failure).toMatchObject({ category: 'action_failed', path: '/shots/5',
      contractError: { code: 'element_unavailable', reason: 'not_now' } });
    expect(outcome.failure.message).toContain('mod.depth');
    expect(outcome.failure.message).toContain('The plugin says no.');
    expect(operations(rig).at(-1)).toBe(operation);
  });

  it.each([
    ['reset', '/shots/2', 'mod.rate'], ['selected page.mod true', '/shots/2', 'mod.rate'],
    ['collapse mod.extra', '/shots/2', 'mod.rate'],
    ['collapse mod.panel', '/shots/0', 'main.cutoff'], ['selected page.main true', '/shots/0', 'main.cutoff'],
  ])('%s: the finding is that of the first area not measured yet', async (operation, path, elementId) => {
    const rig = openRig(refuses(operation));
    const outcome = await measure(rig);
    if (outcome.ok) throw new Error('it was refused');
    expect(outcome.failure).toMatchObject({ category: 'action_failed', path,
      contractError: { code: 'element_unavailable', reason: 'not_now' } });
    expect(outcome.failure.message).toContain(elementId);
    expect(operations(rig).at(-1)).toBe(operation);
  });

  it('an operation that does not end is given up after five seconds', async () => {
    const rig = openRig({
      script: (call) => (operationOf(call) === 'highlight mod.rate measure_dark' ? { end: 'never' } : undefined),
    });
    const outcome = await measure(rig);
    const tookMs = systemClock.now() - (operationCalls(rig).at(-1)?.ms ?? 0);
    expect(outcome).toMatchObject({ ok: false, failure: { category: 'action_failed', path: '/shots/2',
      contractError: { code: 'action_execution_failed', reason: 'completed_late' } } });
    expect(tookMs).toBeGreaterThanOrEqual(5000);
    expect(tookMs).toBeLessThan(5100);
  });

  it('an error of the host itself is thrown on', async () => {
    let calls = 0;
    const rig = openRig({
      hostFails: () => {
        calls += 1;
        return calls > 8;
      },
    });
    await expect(measure(rig)).rejects.toThrow('the host is gone');
  });
});

describe('areaFailure', () => {
  const unusable = { unusable: 'not_filled' };

  it('names every shot, at the path of the first', () => {
    expect(areaFailure(segment, area('mod.rate', null, 2, 4), unusable)).toEqual({
      category: 'capture_failed', reason: 'element_not_measured', path: '/shots/2',
      message: 'shots 2 and 4: the place of mod.rate could not be measured (not_filled)',
    });
    expect(areaFailure(segment, area('mod.rate', null, 1, 2, 4), unusable).message).toMatch(/^shots 1, 2 and 4: /);
    expect(areaFailure(segment, area('mod.rate', null, 3), unusable)).toMatchObject({
      path: '/shots/3', message: 'shot 3: the place of mod.rate could not be measured (not_filled)' });
  });

  it('without a shot it is at the segment', () => {
    expect(areaFailure(segment, area('mod.rate', null), unusable)).toMatchObject({
      path: '/segments/2', message: 'the place of mod.rate could not be measured (not_filled)' });
  });

  it("a refusal keeps the contract's error", () => {
    expect(areaFailure(segment, area('mod.rate', null, 2, 4), { refused: REFUSAL })).toEqual({
      category: 'action_failed', path: '/shots/2',
      message: 'shots 2 and 4: the place of mod.rate could not be measured (The plugin says no.)',
      contractError: { code: 'element_unavailable', reason: 'not_now' },
      presentation: { action: 'highlight', elementId: 'mod.rate' },
    });
    const late: ContractError = { code: 'operation_timeout', message: 'Late.' };
    expect(areaFailure(segment, area('mod.rate', null), { refused: late }).contractError).toEqual({ code: 'operation_timeout' });
  });
});

// ---- The frames ------------------------------------------------------------------------------------------------------

const SIZE = { width: 160, height: 100 };
const VIDEO = 'C:/takes/one/screen-recording.mkv';
const PLACES: Readonly<Record<string, Area>> = {
  'mod.rate': { x: 10, y: 6, width: 40, height: 20 },
  'mod.depth': { x: 90, y: 40, width: 24, height: 30 },
  'main.cutoff': { x: 0, y: 70, width: 160, height: 30 },
};
const FRAME_RATE = 60;
const frameOf = (sample: number): number => Math.floor((sample * FRAME_RATE) / SAMPLE_RATE);

describe('readAreas', () => {
  /** Measures `AREAS` in front of the camera; `opened` counts how often the film is read. */
  async function filmed(measuringFault?: RigOptions['measuringFault']):
  Promise<{ readonly areas: readonly MeasuredArea[]; readonly source: FrameSource; readonly opened: () => number }> {
    const rig = openRig({ areas: PLACES, ...(measuringFault === undefined ? {} : { measuringFault }) });
    const film = rig.plugin.startFilm(SAMPLE_RATE);
    const { areas } = await measured(rig);
    rig.plugin.stopFilm();
    let opened = 0;
    const source: FrameSource = {
      frames: (video, size) => {
        expect(video).toBe(VIDEO);
        opened += 1;
        return film.frames({ frameRate: FRAME_RATE }, size);
      },
    };
    return { areas, source, opened: () => opened };
  }

  it('gives each area its place, from one pass over the recording', async () => {
    const { areas, source, opened } = await filmed();
    await expect(readAreas(source, VIDEO, SIZE, areas, frameOf)).resolves.toEqual([
      { elementId: 'mod.rate', afterAction: null, ...PLACES['mod.rate'] },
      { elementId: 'mod.depth', afterAction: null, ...PLACES['mod.depth'] },
      { elementId: 'main.cutoff', afterAction: 4, ...PLACES['main.cutoff'] },
    ]);
    expect(opened()).toBe(1);
  });

  it('uses the wanted frames only', async () => {
    const { areas, source } = await filmed();
    const wanted = new Set(areas.flatMap((a) => [frameOf(a.darkSample), frameOf(a.lightSample)]));
    expect(wanted.size).toBe(6);
    const others: FrameSource = {
      async *frames(video, size) { // every other frame is one that findArea refuses
        let i = 0;
        for await (const frame of source.frames(video, size)) {
          yield wanted.has(i) ? frame : new Uint8Array();
          i += 1;
        }
      },
    };
    await expect(readAreas(others, VIDEO, SIZE, areas, frameOf)).resolves.toHaveLength(3);
  });

  it.each([['smeared_edge', 'not_filled'], ['second_spot', 'not_filled'], ['one_picture', 'no_filled_rectangle']] as const)(
    'the fault %s gives the area and the word %s', async (fault, why) => {
      const { areas, source } = await filmed((elementId) => (elementId === 'mod.depth' ? fault : undefined));
      await expect(readAreas(source, VIDEO, SIZE, areas, frameOf)).resolves.toEqual({ failed: areas[1], why });
    });

  it('a recording that ends before a wanted frame gives the area and the word frame_missing', async () => {
    const { areas, source } = await filmed();
    const last = areas[2];
    if (last === undefined) throw new Error('three areas were measured');
    const short: FrameSource = {
      async *frames(video, size) {
        let left = frameOf(last.lightSample);
        for await (const frame of source.frames(video, size)) {
          if (left === 0) return;
          left -= 1;
          yield frame;
        }
      },
    };
    await expect(readAreas(short, VIDEO, SIZE, areas, frameOf)).resolves.toEqual({ failed: last, why: 'frame_missing' });
  });
});
