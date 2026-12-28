// Measuring where elements are in the recorded picture (specs/krate-demo-phase23/plan.md section 3.6; FR-024 to FR-030):
// after the content of a segment each needed element is filled dark and then light, and the frames of the finished
// recording give its rectangle. The host is reached only through the functions of presentation.ts.

import type { ElementAreas } from '../assembly/areas.ts';
import { findArea } from '../capture/area.ts';
import type { FrameSource } from '../capture/seams.ts';
import type { SampleRange } from '../capture/types.ts';
import type { ContractError } from '../host/presentation-types.ts';
import { isLayoutAction } from '../validator/semantic-shots.ts';
import type { SegmentArea } from '../validator/semantic-shots.ts';
import type { SegmentFailure } from './categories.ts';
import type { CompiledSegment, LiveAction } from './compile.ts';
import { EngineError } from './errors.ts';
import type { MeasuringLog } from './execution-log.ts';
import { issueAction } from './presentation.ts';
import type { PresentationIo } from './presentation.ts';

export type { MeasuringLog } from './execution-log.ts';

type Size = { readonly width: number; readonly height: number };

export interface MeasureIo {
  readonly presentation: PresentationIo;
  /** Polls the host as the content's loop does. */
  readonly waitUntilSample: (sample: number) => Promise<void>;
  /** Throws StopRequested. */
  readonly checkStop: () => void;
  readonly sampleRate: number;
  readonly frameRate: number;
}

export interface MeasuredArea extends SegmentArea {
  /** The moments whose frames are read: the middle of each stretch. */
  readonly darkSample: number;
  readonly lightSample: number;
}

export type MeasureOutcome =
  | { readonly ok: true; readonly range: SampleRange; readonly areas: readonly MeasuredArea[]; readonly log: MeasuringLog }
  | { readonly ok: false; readonly failure: SegmentFailure };

/** How long one operation may take, as an initial step's. */
const STEP_LIMIT_MS = 5000;
/** How many frames each picture is held after its operation has ended. */
const HELD_FRAMES = 8;
/**
 * The middle of the sixth: the screen shows a change up to about three frames after the operation's end, so the frames
 * 4 to 8 of a stretch are safe.
 */
const READ_AT_FRAMES = 5.5;

/** The plugin refused or failed an operation. */
class StepFailed extends Error {
  readonly refused: ContractError;

  constructor(refused: ContractError) {
    super(refused.message);
    this.refused = refused;
  }
}

/** The index `j` of `/segments/<i>/actions/<j>`. */
const actionIndexOf = ({ path }: LiveAction): number => Number(path.slice(path.lastIndexOf('/') + 1));

/** An action of the measuring's own. It has no place in the file, so its path is the segment's. */
const ownAction = (seg: CompiledSegment, what: Pick<LiveAction, 'type' | 'timingClass' | 'pageId' | 'pageTabs' | 'presentation'>):
LiveAction => ({ path: `/segments/${String(seg.index)}`, atMs: 0, sample: 0, ...what });

/** The reset, then the segment's entry page and panels. */
function entryActions(seg: CompiledSegment): readonly LiveAction[] {
  const { page, panels = [] } = seg.entry;
  const timingClass = 'must_complete';
  return [
    ownAction(seg, { type: 'presentation', timingClass, presentation: { action: 'reset_presentation_state' } }),
    ...(page === undefined ? []
      : [ownAction(seg, { type: 'select_page', timingClass, pageId: page.pageId, pageTabs: page.tabs })]),
    // The validator refuses a panel of the entry that does not allow the action (`action_not_supported`).
    ...panels.map(({ elementId, expanded }) => ownAction(seg, { type: 'presentation', timingClass,
      presentation: { action: expanded ? 'expand' : 'collapse', elementId } })),
  ];
}

/**
 * Shows every needed element dark and then light, from `afterSample` on. The layout actions run up to the last state that
 * an area names, so the last clearing is the last operation.
 */
export async function measureElements(
  io: MeasureIo, seg: CompiledSegment, areas: readonly SegmentArea[], afterSample: number,
): Promise<MeasureOutcome> {
  const presentationIo = io.presentation;
  const { clock, index } = presentationIo;
  const states = [
    { actions: entryActions(seg), areas: areas.filter((a) => a.afterAction === null) },
    ...seg.liveActions.filter((a) => isLayoutAction({ type: a.type, ...a.presentation }, index)).map((action) =>
      ({ actions: [action], areas: areas.filter((a) => a.afterAction === actionIndexOf(action)) })),
  ];
  const ordered = states.flatMap((state) => state.areas);
  if (ordered.length !== areas.length) {
    throw new EngineError('invariant', `an area of the segment ${seg.id} names an action that is no layout action of it`);
  }

  /** Follows `action` to its end; the sample at which it completed. */
  const complete = async (action: LiveAction): Promise<number> => {
    io.checkStop();
    const end = await issueAction(presentationIo, action, STEP_LIMIT_MS).ended;
    io.checkStop(); // a stop cancels what runs, and that is no failure of the plugin
    switch (end.kind) {
      case 'completed': return end.completionSample;
      case 'host_error': throw end.error;
      case 'failed': {
        const { contractError, message } = end.failure;
        throw new StepFailed({ code: 'action_execution_failed', ...contractError, message });
      }
    }
  };
  /** Shows the element in `style` for the held frames; the moment whose frame is read. */
  const show = async (elementId: string, style: string): Promise<number> => {
    const shownAt = await complete(ownAction(seg, { type: 'presentation', timingClass: 'concurrent',
      presentation: { action: 'highlight', elementId, arguments: { style } } }));
    const samplesPerFrame = io.sampleRate / io.frameRate;
    await io.waitUntilSample(Math.ceil(shownAt + HELD_FRAMES * samplesPerFrame));
    return Math.round(shownAt + READ_AT_FRAMES * samplesPerFrame);
  };

  io.checkStop();
  await io.waitUntilSample(afterSample);
  io.checkStop();
  const startSample = await presentationIo.sampleNow();
  let endSample = startSample;
  let fixedMs = 0;
  const measured: MeasuredArea[] = [];
  const times: MeasuringLog['areas'][number][] = [];
  try {
    for (const state of states) {
      if (measured.length === ordered.length) break;
      const stateMs = clock.now();
      for (const action of state.actions) await complete(action);
      fixedMs += clock.now() - stateMs;
      for (const area of state.areas) {
        const { elementId, afterAction } = area;
        const areaMs = clock.now();
        const darkSample = await show(elementId, 'measure_dark');
        const lightSample = await show(elementId, 'measure_light');
        endSample = await complete(ownAction(seg, { type: 'presentation', timingClass: 'concurrent',
          presentation: { action: 'clear_highlight', elementId } }));
        measured.push({ ...area, darkSample, lightSample });
        times.push({ elementId, afterAction, ms: clock.now() - areaMs });
      }
    }
  } catch (error) {
    const next = ordered[measured.length];
    if (!(error instanceof StepFailed) || next === undefined) throw error;
    return { ok: false, failure: areaFailure(seg, next, { refused: error.refused }) };
  }
  return { ok: true, range: { startSample, endSample }, areas: measured, log: { fixedMs, areas: times } };
}

/** "shot 2: ", "shots 2 and 4: ", "shots 1, 2 and 4: "; nothing without a shot. The numbers are those of `/shots/<i>`. */
function shotsText(shotIndexes: readonly number[]): string {
  const last = shotIndexes.at(-1);
  if (last === undefined) return '';
  const others = shotIndexes.slice(0, -1);
  return others.length === 0 ? `shot ${String(last)}: ` : `shots ${others.join(', ')} and ${String(last)}: `;
}

/** The failure of FR-028 for one area: at the area's first shot, with the element and all its shots in the message. */
export function areaFailure(
  seg: CompiledSegment, area: SegmentArea, what: { readonly refused: ContractError } | { readonly unusable: string },
): SegmentFailure {
  const { elementId, shotIndexes } = area;
  const [first] = shotIndexes;
  const why = 'refused' in what ? what.refused.message : what.unusable;
  const at = {
    path: first === undefined ? `/segments/${String(seg.index)}` : `/shots/${String(first)}`,
    message: `${shotsText(shotIndexes)}the place of ${elementId} could not be measured (${why})`,
  };
  if ('unusable' in what) return { category: 'capture_failed', reason: 'element_not_measured', ...at };
  const { code, reason } = what.refused;
  return { category: 'action_failed', ...at, contractError: { code, ...(reason === undefined ? {} : { reason }) },
    presentation: { action: 'highlight', elementId } };
}

/** Reads the frames of the finished recording, in one pass, and judges them. */
export async function readAreas(
  source: FrameSource, video: string, size: Size, measured: readonly MeasuredArea[], frameOf: (sample: number) => number,
): Promise<ElementAreas['areas'] | { readonly failed: MeasuredArea; readonly why: string }> {
  const wanted = new Set(measured.flatMap((m) => [frameOf(m.darkSample), frameOf(m.lightSample)]));
  const kept = new Map<number, Uint8Array>();
  let i = 0;
  for await (const frame of source.frames(video, size)) {
    if (wanted.has(i)) kept.set(i, frame);
    i += 1;
  }
  const areas: ElementAreas['areas'][number][] = [];
  for (const m of measured) {
    const dark = kept.get(frameOf(m.darkSample));
    const light = kept.get(frameOf(m.lightSample));
    if (dark === undefined || light === undefined) return { failed: m, why: 'frame_missing' };
    const result = findArea(dark, light, size);
    if (!result.found) return { failed: m, why: result.why };
    areas.push({ elementId: m.elementId, afterAction: m.afterAction, ...result.area });
  }
  return areas;
}
