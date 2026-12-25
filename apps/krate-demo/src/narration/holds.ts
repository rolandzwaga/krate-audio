// The hold arithmetic, pure (specs/krate-demo-phase14/plan.md section 3.7; spec DS6, DS8, FR-032, FR-047). Signatures
// frozen by tasks.md T002.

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

/** In time order, the remainder from the end back. */
export function splitHold(deficitMs: number, points: number): readonly number[] {
  const each = Math.floor(deficitMs / points);
  const remainder = deficitMs % points;
  return Array.from({ length: points }, (_, i) => (i >= points - remainder ? each + 1 : each));
}

/**
 * The live rule of DS8 over every segment of the file, in file order. `misfit.limitMs` is the bound that was passed: for
 * `live_bound` what the segment's hold points can add together, else the longest segment or timeline.
 */
export function planLiveHolds(segments: readonly SegmentFacts[], voices: VoiceTimings,
  options?: { readonly voiceFirst?: boolean }): readonly PlannedSegment[] {
  const voiceFirst = options?.voiceFirst ?? VOICE_FIRST;
  const last = segments.at(-1);
  const fileEndMs = last === undefined ? 0 : last.startTimeMs + last.contentMs;
  let acceptedMs = 0;

  return segments.map((segment, i): PlannedSegment => {
    const { id: segmentId, startTimeMs, contentMs } = segment;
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
    const deficit = deficitMs(durationMs, isLast, contentMs, gapMs);
    if (!voiceFirst && deficit <= freezePoints(holdPoints).length * FREEZE_HOLD_MAX_MS) {
      return fileTiming('voice_first_off');
    }

    const misfit = (limit: 'live_bound' | 'segment_limit' | 'timeline_limit', limitMs: number): PlannedSegment => ({
      ...fileTiming(limit),
      misfit: { neededMs: neededTime(durationMs, isLast), roomMs: roomTime(isLast, contentMs, gapMs), limitMs, limit },
    });
    const liveBoundMs = holdPoints.length * LIVE_HOLD_MAX_MS;
    if (deficit > liveBoundMs) return misfit('live_bound', liveBoundMs);
    if (contentMs + deficit > LIMITS.segmentDurationMsMax) return misfit('segment_limit', LIMITS.segmentDurationMsMax);
    if (fileEndMs + acceptedMs + deficit > LIMITS.runDurationMsMax) {
      return misfit('timeline_limit', LIMITS.runDurationMsMax);
    }

    acceptedMs += deficit;
    const split = splitHold(deficit, holdPoints.length);
    // `compile` takes positive holds only (FR-021); a deficit below the number of points leaves some without time.
    const holds = holdPoints
      .map((p, k): SegmentHold => ({ actionIndex: p.actionIndex, holdMs: split[k] ?? 0 }))
      .filter((h) => h.holdMs > 0);
    return { segmentId, timing: { ...current, source: 'voice', holds } };
  });
}

/** The markers, then the end. */
export function freezePoints(holdPoints: readonly HoldPointRef[]): readonly { readonly marker: string | null }[] {
  return [...holdPoints.filter((p) => p.marker !== null).map((p) => ({ marker: p.marker })), { marker: null }];
}

/** FR-032's fallback: every wait's end, every marker and the segment's end; points at one moment count once. */
export function assumedHoldPoints(segment: DemoFileSegment): readonly HoldPointRef[] {
  const byMoment = new Map<number, HoldPointRef>(); // filled in time order
  let cursorMs = 0;
  segment.actions.forEach((action, actionIndex) => {
    if (action.type === 'wait') {
      cursorMs += action.durationMs;
      byMoment.set(cursorMs, { actionIndex, marker: null });
    } else if (action.type === 'capture_marker' && (byMoment.get(cursorMs)?.marker ?? null) === null) {
      byMoment.set(cursorMs, { actionIndex, marker: action.marker });
    }
  });
  byMoment.delete(cursorMs); // the segment's end stands for every point at its moment
  return [...byMoment.values(), { actionIndex: null, marker: null }];
}
