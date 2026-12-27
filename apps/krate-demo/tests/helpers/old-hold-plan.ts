// A KEPT COPY, not to be corrected or shortened: `planLiveHolds` and `judgeSegments` as they were before the narration
// wait, from src/narration/holds.ts and fit.ts at fd80da752b9dcdaea664595a4652da3d19719210
// (specs/krate-demo-phase22/plan.md section 7.1; tasks.md T026). SC-008 compares today's functions with them: for a
// segment without a narration wait nothing may differ. Only the two names changed, also in their errors. The constants,
// the limits and the types are today's, so a changed limit is no difference in the arithmetic.

import { FREEZE_HOLD_MAX_MS, LIVE_HOLD_MAX_MS, NARRATION_GAP_MS, VOICE_FIRST } from '../../src/narration/constants.ts';
import type { JudgedSegment, SegmentLog } from '../../src/narration/fit.ts';
import type {
  FileTimingReason, FreezeHold, PlannedSegment, SegmentFacts, VoiceTimings,
} from '../../src/narration/index.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { HoldPointRef, SegmentHold } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileSegment } from '../../src/validator/types.ts';

/** What a narration needs: its length and, except after the last one, the pause. */
const neededTime = (voiceMs: number, isLast: boolean): number => voiceMs + (isLast ? 0 : NARRATION_GAP_MS);
/** What the file gives it: the content and, except after the last segment, the gap before the next one. */
const roomTime = (isLast: boolean, contentMs: number, gapMs: number): number => contentMs + (isLast ? 0 : gapMs);

/** 1e-6 ms keeps a value that is whole in exact arithmetic from being rounded up by floating point (PD4). */
function deficitMs(voiceMs: number, isLast: boolean, contentMs: number, gapMs: number): number {
  return Math.max(0, Math.ceil(neededTime(voiceMs, isLast) - roomTime(isLast, contentMs, gapMs) - 1e-6));
}

/** In time order, the remainder from the end back. */
function splitHold(deficitMs: number, points: number): readonly number[] {
  const each = Math.floor(deficitMs / points);
  const remainder = deficitMs % points;
  return Array.from({ length: points }, (_, i) => (i >= points - remainder ? each + 1 : each));
}

/**
 * The live rule of DS8 over every segment of the file, in file order. `misfit.limitMs` is the bound that was passed: for
 * `live_bound` what the segment's hold points can add together, else the longest segment or timeline.
 */
export function oldPlanLiveHolds(segments: readonly SegmentFacts[], voices: VoiceTimings,
  options?: { readonly voiceFirst?: boolean }): readonly PlannedSegment[] {
  const voiceFirst = options?.voiceFirst ?? VOICE_FIRST;
  const last = segments.at(-1);
  const fileEndMs = last === undefined ? 0 : last.startTimeMs + last.contentMs;
  let acceptedMs = 0;

  return segments.map((segment, i): PlannedSegment => {
    const { id: segmentId, startTimeMs, contentMs } = segment;
    const voice = voices.get(segmentId);
    if (voice === undefined) throw new Error(`oldPlanLiveHolds: no voice timing for segment ${segmentId}`);
    const holdPoints = segment.holdPoints.map((p): HoldPointRef => ({ actionIndex: p.actionIndex, marker: p.marker }));
    const base = { narrationSegmentId: voice.narrationSegmentId, voiceState: voice.state, holdPoints };
    if (voice.state !== 'current') {
      return { segmentId, timing: { ...base, source: 'file', reason: 'no_current_voice', holds: [] } };
    }
    const { sha256, durationMs } = voice;
    if (sha256 === undefined || durationMs === undefined) {
      throw new Error(`oldPlanLiveHolds: the current voice of segment ${segmentId} has no hash or no duration`);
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
function freezePoints(holdPoints: readonly HoldPointRef[]): readonly { readonly marker: string | null }[] {
  return [...holdPoints.filter((p) => p.marker !== null).map((p) => ({ marker: p.marker })), { marker: null }];
}

/** FR-032's fallback: every wait's end, every marker and the segment's end; points at one moment count once. */
function assumedHoldPoints(segment: DemoFileSegment): readonly HoldPointRef[] {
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

/** The segment's length in the file: only `wait` takes time. */
const fileContentMs = (segment: DemoFileSegment): number =>
  segment.actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), 0);

/**
 * The recorded content's length and the places where its picture may freeze, in time order (FR-028). A marker is found by
 * its own ID, never by its path, which holds a segment index. One recorded at the content's end counts as the end.
 */
function recordedContent(segmentId: string, log: SegmentLog):
  { readonly contentMs: number; readonly points: readonly Pick<FreezeHold, 'marker' | 'atContentMs'>[] } {
  const { content, audio, markers } = log.capture ?? {};
  if (content == null || audio == null || markers === undefined) {
    throw new Error(`the execution log of segment ${segmentId} has no recorded content`);
  }
  const msOf = (sample: number): number => ((sample - content.startSample) * 1000) / audio.sampleRate;
  const bySample = new Map<number, string | null>();
  for (const { marker } of freezePoints(log.narrationTiming?.holdPoints ?? [])) {
    if (marker === null) continue;
    const sample = markers.find((m) => m.marker === marker)?.sample;
    if (sample === undefined) throw new Error(`the capture record of segment ${segmentId} has no marker ${marker}`);
    if (!bySample.has(sample)) bySample.set(sample, marker);
  }
  bySample.set(content.endSample, null); // in place of a marker there
  return {
    contentMs: msOf(content.endSample),
    points: [...bySample].sort(([a], [b]) => a - b).map(([sample, marker]) => ({ marker, atContentMs: msOf(sample) })),
  };
}

/** Every segment of the file, in file order. `logs` holds the current execution logs only, by segment ID. */
export function oldJudgeSegments(demo: DemoFile, voices: VoiceTimings, logs: ReadonlyMap<string, SegmentLog>,
  voiceFirst: boolean): readonly JudgedSegment[] {
  // The live rule over the whole file, also for a segment without a recording: `timeline_limit` depends on the earlier
  // ones (PD15).
  const planned = oldPlanLiveHolds(demo.segments.map((s) => ({
    id: s.id, startTimeMs: s.startTimeMs, contentMs: fileContentMs(s),
    holdPoints: logs.get(s.id)?.narrationTiming?.holdPoints ?? assumedHoldPoints(s),
  })), voices, { voiceFirst });

  return demo.segments.map((segment, i): JudgedSegment => {
    const voice = voices.get(segment.id);
    if (voice === undefined) throw new Error(`no voice timing for segment ${segment.id}`);
    const next = demo.segments[i + 1];
    const gapMs = next === undefined ? 0 : next.startTimeMs - (segment.startTimeMs + fileContentMs(segment));
    const base = { segment, voice, gapMs, missingMs: 0 };

    const log = logs.get(segment.id);
    if (log === undefined) return { ...base, result: 'not_recorded' };
    const { contentMs, points } = recordedContent(segment.id, log);
    if (voice.state !== 'current' || voice.durationMs === undefined) {
      return { ...base, result: 'no_voice', contentMs, holds: [] };
    }

    const missingMs = deficitMs(voice.durationMs, next === undefined, contentMs, gapMs);
    const split = splitHold(missingMs, points.length);
    const holds = points.map((p, k): FreezeHold => ({ ...p, holdMs: split[k] ?? 0 })).filter((h) => h.holdMs > 0);
    const fits = missingMs <= points.length * FREEZE_HOLD_MAX_MS;
    const result = fits ? 'fits' : planned[i]?.misfit === undefined ? 'needs_rerecording' : 'does_not_fit';
    return { ...base, missingMs, result, contentMs, holds };
  });
}
