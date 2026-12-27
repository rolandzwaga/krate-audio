// Measuring where elements are in the recorded picture (specs/krate-demo-phase23/plan.md section 3.6; FR-024 to FR-030):
// after the content of a segment each needed element is filled dark and then light, and the frames of the finished
// recording give its rectangle. The host is reached only through the functions of presentation.ts.

import type { ElementAreas } from '../assembly/areas.ts';
import type { FrameSource } from '../capture/seams.ts';
import type { SampleRange } from '../capture/types.ts';
import type { ContractError } from '../host/presentation-types.ts';
import type { SegmentArea } from '../validator/semantic-shots.ts';
import type { SegmentFailure } from './categories.ts';
import type { CompiledSegment } from './compile.ts';
import type { MeasuringLog } from './execution-log.ts';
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

/** Shows every needed element dark and then light, from `afterSample` on. */
export const measureElements: (
  io: MeasureIo, seg: CompiledSegment, areas: readonly SegmentArea[], afterSample: number,
) => Promise<MeasureOutcome> = () => {
  throw new Error('not implemented yet (T041)');
};

/** The failure of FR-028 for one area: at the area's first shot, with the element and all its shots in the message. */
export const areaFailure: (
  seg: CompiledSegment, area: SegmentArea, what: { readonly refused: ContractError } | { readonly unusable: string },
) => SegmentFailure = () => {
  throw new Error('not implemented yet (T041)');
};

/** Reads the frames of the finished recording and judges them. */
export const readAreas: (
  source: FrameSource, video: string, size: Size, measured: readonly MeasuredArea[], frameOf: (sample: number) => number,
) => Promise<ElementAreas['areas'] | { readonly failed: MeasuredArea; readonly why: string }> = () => {
  throw new Error('not implemented yet (T041)');
};
