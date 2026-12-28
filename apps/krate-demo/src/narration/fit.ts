// The final narration timeline (specs/krate-demo-phase14/plan.md section 3.12 "Fit" and "segmentResult"; spec FR-027 to
// FR-033, FR-048). Computed from the demo file, the execution logs and the voice assets every time and never stored; the
// validation report is not read. `judgeSegments` and `layOut` are pure. The narration wait:
// specs/krate-demo-phase22/plan.md section 3.3; spec FR-015.

import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import type { CaptureRecord } from '../capture/types.ts';
import { readExecutionLog } from '../engine/execution-log.ts';
import type { ActionRecord } from '../engine/execution-log.ts';
import { expectedPath } from '../project/kinds.ts';
import type { DemoFile, DemoFileSegment } from '../validator/types.ts';
import { FREEZE_HOLD_MAX_MS } from './constants.ts';
import { NarrationError } from './errors.ts';
import {
  assumedHoldPoints, deficitMs, fileNarrationWait, freezePoints, planLiveHolds, pointsUpTo, splitHold, waitDeficitMs,
} from './holds.ts';
import type {
  FitGap, FitSegment, FreezeHold, NarrationFit, NarrationProject, NarrationTiming, SegmentFacts, SegmentFitResult, VoiceTiming,
  VoiceTimings,
} from './index.ts';
import { voiceStates } from './voice-asset.ts';

/** What the fit reads of a segment's execution log. */
export interface SegmentLog {
  readonly capture: Pick<CaptureRecord, 'content' | 'markers' | 'audio'> | null;
  /** Read only for a segment with a narration wait. */
  readonly actions?: readonly Pick<ActionRecord, 'path' | 'sample'>[];
  readonly narrationTiming?: NarrationTiming;
}

/** One segment of the file with its result (DS8), before the timeline is laid out. */
export type JudgedSegment = {
  readonly segment: DemoFileSegment;
  readonly voice: VoiceTiming;
  /** The time the file leaves before the next segment; 0 for the last one (FR-048). */
  readonly gapMs: number;
  /** What the narration needs beyond its room; 0 when it fits by itself, has no voice or has no recording. */
  readonly missingMs: number;
} & (
  | { readonly result: 'not_recorded' }
  | { readonly result: FitSegment['result']; readonly contentMs: number; readonly holds: readonly FreezeHold[] }
);

/** The segment's length in the file: only `wait` takes time. */
const fileContentMs = (segment: DemoFileSegment): number =>
  segment.actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), 0);

/** The index of an action in its segment: `/segments/<i>/actions/<j>`. */
const actionIndexOf = (actionPath: string): number => Number(actionPath.split('/')[4]);

/**
 * When a wait that is not the last action ended, in samples from the content's start: the planned moment of the action
 * after it, live holds included. `sample` counts from there already, and a live action that was issued late has its own
 * moment in `started`. The action is found by its index, because its path holds a segment index too.
 */
function recordedWaitEnd(segmentId: string, log: SegmentLog, waitIndex: number): number {
  const next = log.actions?.find((a) => actionIndexOf(a.path) === waitIndex + 1);
  if (next === undefined) {
    throw new Error(`the execution log of segment ${segmentId} has no action ${String(waitIndex + 1)}`);
  }
  return next.sample;
}

interface RecordedContent {
  readonly contentMs: number;
  /** The recorded end of the segment's narration wait; absent without one. */
  readonly waitEndMs?: number;
  readonly points: readonly Omit<FreezeHold, 'holdMs'>[];
}

/**
 * The recorded content's length and the places where its picture may freeze, in time order (FR-028). A marker is found by
 * its own ID, never by its path, which holds a segment index. One recorded at the content's end counts as the end. With a
 * narration wait that end is the wait's own, and nothing after it is a freeze point; the content's end when the wait is
 * the last action.
 */
function recordedContent(segmentId: string, log: SegmentLog, wait: SegmentFacts['narrationWait']): RecordedContent {
  const { content, audio, markers } = log.capture ?? {};
  if (content == null || audio == null || markers === undefined) {
    throw new Error(`the execution log of segment ${segmentId} has no recorded content`);
  }
  const msOf = (sample: number): number => ((sample - content.startSample) * 1000) / audio.sampleRate;
  const isInside = wait !== undefined && !wait.isLastAction;
  const lastSample = isInside ? content.startSample + recordedWaitEnd(segmentId, log, wait.actionIndex) : content.endSample;
  const bySample = new Map<number, string | null>();
  for (const { marker } of freezePoints(pointsUpTo(wait, log.narrationTiming?.holdPoints ?? []))) {
    if (marker === null) continue;
    const sample = markers.find((m) => m.marker === marker)?.sample;
    if (sample === undefined) throw new Error(`the capture record of segment ${segmentId} has no marker ${marker}`);
    if (isInside && sample > lastSample) continue; // it waited for a live action that ended after the wait
    if (!bySample.has(sample)) bySample.set(sample, marker);
  }
  bySample.set(lastSample, null); // in place of a marker there
  return {
    contentMs: msOf(content.endSample),
    ...(wait === undefined ? {} : { waitEndMs: msOf(lastSample) }),
    points: [...bySample].sort(([a], [b]) => a - b).map(([sample, marker]) => ({
      marker, atContentMs: msOf(sample), ...(isInside && marker === null ? { place: 'narration_wait' } : {}),
    })),
  };
}

/** Every segment of the file, in file order. `logs` holds the current execution logs only, by segment ID. */
export function judgeSegments(demo: DemoFile, voices: VoiceTimings, logs: ReadonlyMap<string, SegmentLog>,
  voiceFirst: boolean): readonly JudgedSegment[] {
  // The live rule over the whole file, also for a segment without a recording: `timeline_limit` depends on the earlier
  // ones (PD15).
  const waits = demo.segments.map(fileNarrationWait);
  const planned = planLiveHolds(demo.segments.map((s, i): SegmentFacts => ({
    id: s.id, startTimeMs: s.startTimeMs, contentMs: fileContentMs(s),
    holdPoints: logs.get(s.id)?.narrationTiming?.holdPoints ?? assumedHoldPoints(s),
    ...(waits[i] === undefined ? {} : { narrationWait: waits[i] }),
  })), voices, { voiceFirst });

  return demo.segments.map((segment, i): JudgedSegment => {
    const voice = voices.get(segment.id);
    if (voice === undefined) throw new Error(`no voice timing for segment ${segment.id}`);
    const next = demo.segments[i + 1];
    const gapMs = next === undefined ? 0 : next.startTimeMs - (segment.startTimeMs + fileContentMs(segment));
    const base = { segment, voice, gapMs, missingMs: 0 };

    const log = logs.get(segment.id);
    if (log === undefined) return { ...base, result: 'not_recorded' };
    const { contentMs, waitEndMs, points } = recordedContent(segment.id, log, waits[i]);
    if (voice.state !== 'current' || voice.durationMs === undefined) {
      return { ...base, result: 'no_voice', contentMs, holds: [] };
    }

    const missingMs = waitEndMs === undefined ? deficitMs(voice.durationMs, next === undefined, contentMs, gapMs)
      : waitDeficitMs(voice.durationMs, waitEndMs);
    const split = splitHold(missingMs, points.length);
    const holds = points.map((p, k): FreezeHold => ({ ...p, holdMs: split[k] ?? 0 })).filter((h) => h.holdMs > 0);
    const fits = missingMs <= points.length * FREEZE_HOLD_MAX_MS;
    const result = fits ? 'fits' : planned[i]?.misfit === undefined ? 'needs_rerecording' : 'does_not_fit';
    return { ...base, missingMs, result, contentMs, holds };
  });
}

/** The timeline of a file whose segments are all recorded; else `not_recorded` with their IDs as its data (FR-033). */
export function layOut(demo: DemoFile, judged: readonly JudgedSegment[]): NarrationFit {
  const recorded = judged.filter((j) => j.result !== 'not_recorded');
  if (recorded.length < judged.length) {
    const ids = judged.filter((j) => j.result === 'not_recorded').map((j) => j.segment.id);
    throw new NarrationError('not_recorded', `no current recording of: ${ids.join(', ')}`, ids);
  }

  const items: (FitSegment | FitGap)[] = [];
  let startMs = demo.segments[0]?.startTimeMs ?? 0;
  for (const { segment, voice, gapMs, missingMs, result, contentMs, holds } of recorded) {
    const endMs = holds.reduce((ms, h) => ms + h.holdMs, startMs + contentMs);
    const nextStartMs = endMs + gapMs; // for the last segment the timeline's end
    const { narrationSegmentId } = segment;
    items.push({
      kind: 'segment', segmentId: segment.id, startMs, contentMs, holds,
      narration: result !== 'no_voice' && voice.durationMs !== undefined
        ? { narrationSegmentId, source: 'voice', startMs, endMs: startMs + voice.durationMs,
          voicePath: expectedPath('voice-audio', narrationSegmentId) }
        : { narrationSegmentId, source: 'estimate', startMs,
          endMs: Math.min(startMs + estimateOf(demo, narrationSegmentId), nextStartMs), voicePath: null },
      voiceState: voice.state, result, missingMs,
    });
    if (gapMs > 0) items.push({ kind: 'gap', afterSegmentId: segment.id, startMs: endMs, lengthMs: gapMs });
    startMs = nextStartMs;
  }
  return { items, durationMs: startMs };
}

function estimateOf(demo: DemoFile, narrationSegmentId: string): number {
  const entry = demo.narration.find((n) => n.id === narrationSegmentId);
  // The validator links every segment to its entry (DS12), so this is a defect, not a user finding.
  if (entry === undefined) throw new Error(`demo.json has no narration entry ${narrationSegmentId}`);
  return entry.estimatedDurationMs;
}

/**
 * `judgeSegments` on the project's current logs and voices; `voices` are read when the caller has none. A log that
 * cannot be read is an error, or with `unreadableLog` 'not_recorded' a segment without a recording.
 */
export async function judgeProject(project: NarrationProject, voiceFirst: boolean, voices?: VoiceTimings,
  unreadableLog: 'throw' | 'not_recorded' = 'throw'): Promise<readonly JudgedSegment[]> {
  const { pm, demo } = project;
  const status = project.status ?? await pm.status();
  const logs = new Map<string, SegmentLog>();
  for (const { id } of demo.segments) {
    if (status.lines.find((l) => l.kind === 'execution-log' && l.key === id)?.state !== 'current') continue;
    try {
      logs.set(id, readExecutionLog(await fsp.readFile(path.join(pm.projectDir, expectedPath('execution-log', id)), 'utf8')));
    } catch (error) {
      if (unreadableLog === 'throw') throw error;
    }
  }
  return judgeSegments(demo, voices ?? await voiceStates({ ...project, status }), logs, voiceFirst);
}

export async function fitNarration(project: NarrationProject, voiceFirst: boolean): Promise<NarrationFit> {
  return layOut(project.demo, await judgeProject(project, voiceFirst));
}

/**
 * One segment's result, `not_recorded` instead of a refusal; `voices` are read when the caller has none. `run --resume`
 * asks this, and it records a segment with an unreadable log again (FR-025), so such a log stops nothing here.
 */
export async function segmentResult(project: NarrationProject, segmentId: string, voices: VoiceTimings | undefined,
  voiceFirst: boolean): Promise<SegmentFitResult> {
  const judged = (await judgeProject(project, voiceFirst, voices, 'not_recorded'))
    .find((j) => j.segment.id === segmentId);
  if (judged === undefined) throw new Error(`demo.json has no segment ${segmentId}`);
  return judged.result;
}
