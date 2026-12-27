// The hold arithmetic, pure (specs/krate-demo-phase14/plan.md section 3.7; spec DS6, DS8, FR-032, FR-047). Signatures
// frozen by tasks.md T002. The narration wait: specs/krate-demo-phase22/plan.md section 3.3; spec FR-013.

import { LIMITS } from '../validator/limits.ts';
import type { HoldPointRef, SegmentHold } from '../validator/timeline.ts';
import type { DemoFileSegment } from '../validator/types.ts';
import { FREEZE_HOLD_MAX_MS, LIVE_HOLD_MAX_MS, NARRATION_GAP_MS, VOICE_FIRST } from './constants.ts';
import type { FileTimingReason, PlannedSegment, SegmentFacts, VoiceTimings } from './index.ts';

/** What a narration needs: its length and, except after the last one, the pause. */
const neededTime = (voiceMs: number, isLast: boolean): number => voiceMs + (isLast ? 0 : NARRATION_GAP_MS);
/** What the file gives it: the content and, except after the last segment, the gap before the next one. */
const roomTime = (isLast: boolean, contentMs: number, gapMs: number): number => contentMs + (isLast ? 0 : gapMs);

/** 1e-6 ms keeps a value that is whole in exact arithmetic from being rounded up by floating point (PD4). */
export function deficitMs(voiceMs: number, isLast: boolean, contentMs: number, gapMs: number): number {
  return Math.max(0, Math.ceil(neededTime(voiceMs, isLast) - roomTime(isLast, contentMs, gapMs) - 1e-6));
}

/**
 * The time missing before the end of a narration wait. The room is the time up to that end, so no gap counts, and the
 * pause counts for the last segment too.
 */
export function waitDeficitMs(voiceMs: number, waitEndMs: number): number {
  return deficitMs(voiceMs, false, waitEndMs, 0);
}

/** The points at which that time may be added: all when the wait is the last action, else those at or before its end. */
export function pointsUpTo(wait: SegmentFacts['narrationWait'], points: readonly HoldPointRef[]): readonly HoldPointRef[] {
  if (wait === undefined || wait.isLastAction) return points;
  return points.filter((p) => p.actionIndex !== null && p.actionIndex <= wait.actionIndex);
}

/** In time order, the remainder from the end back. */
export function splitHold(deficitMs: number, points: number): readonly number[] {
  const each = Math.floor(deficitMs / points);
  const remainder = deficitMs % points;
  return Array.from({ length: points }, (_, i) => (i >= points - remainder ? each + 1 : each));
}

/**
 * The live rule of DS8 over every segment of the file, in file order. `misfit.limitMs` is the bound that was passed: for
 * `live_bound` what the segment's hold points can add together, else the longest segment or timeline. In a segment with a
 * narration wait the time is missing before that wait's end, and only the points up to it can add it;
 * `timing.holdPoints` lists all of them, because the fit reads the markers from it.
 */
export function planLiveHolds(segments: readonly SegmentFacts[], voices: VoiceTimings,
  options?: { readonly voiceFirst?: boolean }): readonly PlannedSegment[] {
  const voiceFirst = options?.voiceFirst ?? VOICE_FIRST;
  const last = segments.at(-1);
  const fileEndMs = last === undefined ? 0 : last.startTimeMs + last.contentMs;
  let acceptedMs = 0;

  return segments.map((segment, i): PlannedSegment => {
    const { id: segmentId, startTimeMs, contentMs, narrationWait } = segment;
    const voice = voices.get(segmentId);
    if (voice === undefined) throw new Error(`planLiveHolds: no voice timing for segment ${segmentId}`);
    const holdPoints = segment.holdPoints.map((p): HoldPointRef => ({ actionIndex: p.actionIndex, marker: p.marker }));
    const base = { narrationSegmentId: voice.narrationSegmentId, voiceState: voice.state, holdPoints };
    if (voice.state !== 'current') {
      return { segmentId, timing: { ...base, source: 'file', reason: 'no_current_voice', holds: [] } };
    }
    const { sha256, durationMs } = voice;
    if (sha256 === undefined || durationMs === undefined) {
      throw new Error(`planLiveHolds: the current voice of segment ${segmentId} has no hash or no duration`);
    }
    const current = { ...base, voiceSha256: sha256, voiceDurationMs: durationMs };
    const fileTiming = (reason: FileTimingReason): PlannedSegment =>
      ({ segmentId, timing: { ...current, source: 'file', reason, holds: [] } });

    const next = segments[i + 1];
    const isLast = next === undefined;
    const gapMs = isLast ? 0 : next.startTimeMs - (startTimeMs + contentMs);
    const neededMs = neededTime(durationMs, narrationWait === undefined && isLast);
    const roomMs = narrationWait === undefined ? roomTime(isLast, contentMs, gapMs) : narrationWait.endMs;
    const deficit = narrationWait === undefined ? deficitMs(durationMs, isLast, contentMs, gapMs)
      : waitDeficitMs(durationMs, narrationWait.endMs);
    const points = pointsUpTo(narrationWait, holdPoints);
    if (!voiceFirst && deficit <= freezePoints(points).length * FREEZE_HOLD_MAX_MS) {
      return fileTiming('voice_first_off');
    }

    const misfit = (limit: 'live_bound' | 'segment_limit' | 'timeline_limit', limitMs: number): PlannedSegment =>
      ({ ...fileTiming(limit), misfit: { neededMs, roomMs, limitMs, limit } });
    const liveBoundMs = points.length * LIVE_HOLD_MAX_MS;
    if (deficit > liveBoundMs) return misfit('live_bound', liveBoundMs);
    if (contentMs + deficit > LIMITS.segmentDurationMsMax) return misfit('segment_limit', LIMITS.segmentDurationMsMax);
    if (fileEndMs + acceptedMs + deficit > LIMITS.runDurationMsMax) {
      return misfit('timeline_limit', LIMITS.runDurationMsMax);
    }

    acceptedMs += deficit;
    const split = splitHold(deficit, points.length);
    // `compile` takes positive holds only (FR-021); a deficit below the number of points leaves some without time.
    const holds = points
      .map((p, k): SegmentHold => ({ actionIndex: p.actionIndex, holdMs: split[k] ?? 0 }))
      .filter((h) => h.holdMs > 0);
    return { segmentId, timing: { ...current, source: 'voice', holds } };
  });
}

/** The markers, then the end; for the points up to a narration wait the last one stands for that wait. */
export function freezePoints(holdPoints: readonly HoldPointRef[]): readonly { readonly marker: string | null }[] {
  return [...holdPoints.filter((p) => p.marker !== null).map((p) => ({ marker: p.marker })), { marker: null }];
}

/** `SegmentFacts.narrationWait` from the file alone: `narrationWaitOf` (src/validator/timeline.ts) without a catalog. */
export function fileNarrationWait(segment: DemoFileSegment): SegmentFacts['narrationWait'] {
  let cursorMs = 0;
  for (const [actionIndex, action] of segment.actions.entries()) {
    if (action.type !== 'wait') continue;
    cursorMs += action.durationMs;
    if (action.untilNarrationEnds === true) {
      return { actionIndex, endMs: cursorMs, isLastAction: actionIndex === segment.actions.length - 1 };
    }
  }
  return undefined;
}

/**
 * FR-032's fallback: every wait's end, every marker and the segment's end; points at one moment count once. The first
 * narration wait keeps its own point, as in `liveHoldPoints` (src/validator/timeline.ts).
 */
export function assumedHoldPoints(segment: DemoFileSegment): readonly HoldPointRef[] {
  const own = fileNarrationWait(segment);
  const byMoment = new Map<number, HoldPointRef>(); // filled in time order
  let cursorMs = 0;
  segment.actions.forEach((action, actionIndex) => {
    if (action.type === 'wait') {
      cursorMs += action.durationMs;
      byMoment.set(cursorMs, { actionIndex, marker: null });
    } else if (action.type === 'capture_marker') {
      const there = byMoment.get(cursorMs);
      if (there === undefined || (there.marker === null && there.actionIndex !== own?.actionIndex)) {
        byMoment.set(cursorMs, { actionIndex, marker: action.marker });
      }
    }
  });
  // The segment's end stands for every point at its moment, but not for a narration wait with actions after it.
  if (own === undefined || own.isLastAction || own.endMs !== cursorMs) byMoment.delete(cursorMs);
  return [...byMoment.values(), { actionIndex: null, marker: null }];
}
