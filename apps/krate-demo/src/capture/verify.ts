// The take's verifications (specs/krate-demo-phase9/plan.md section 3.10, PD8; FR-036, FR-040 to FR-050): pure
// functions over the take's facts, plus the two decode passes that produce the frame facts.
//
// PD8 pass 1 (`summariseFrames`, every frame, streaming): the slate finder (PD7 step 1, step 2 when flagged), the
// uniform flag (every Y within ±2 of the frame mean, FR-041 (c)) and the consecutive difference count (pixels with
// |ΔY| > 2 against the previous frame, FR-048). Pass 2 (`measureUiChanges`, only with visible changes): per visible
// change, the largest difference of a frame in [t, t + uiResponseMs] against the last frame before t. Neither pass
// holds more than two luma frames at a time: pass 1 the previous frame, pass 2 one reference frame, beside the frame
// being read.
//
// Video time is a frame's presentation timestamp (FR-037), never its index ÷ frameRate. Comparisons of times allow
// `TIME_EPSILON_MS` (1 ns, a million times below Matroska's 1 ms timestamp step, PD9) so that a value computed through
// floating point lands on the bar it equals: no bar is widened by more than that.
//
// A check whose input is missing (a slate not found, a WAV not read, a stream not probed) is listed `pass: false`,
// `category: null`, `measured: {}` and "not run: <cause>" (plan 3.12 "detected failure"); the check that owns the
// missing input carries the category, so each category comes from one clause (FR-053).

import type { EditorInfo, HostSessionOutcome } from '../host/types.ts';
import { FIXED_BARS } from './configuration.ts';
import type { ResolvedConfiguration } from './configuration.ts';
import { CaptureRefusal } from './errors.ts';
import type { StreamFacts } from './seams.ts';
import { classifySlate, findSlate } from './slate.ts';
import type { SlateHit } from './slate.ts';
import type { CheckName, FailureCategory, RecordAudio, RecordLatency, RecordMarker, RecordSlate, SampleRange,
  TakeContent } from './types.ts';
import type { WavAnalysis } from './wav.ts';
import type { WindowMeasurement } from './win32-query.ts';

/** PD8 pass 1, one per piped frame. */
export interface FrameSummary {
  /** `findSlate(..., 'locate')`: PD7 step 1, and step 2 when the frame is flagged. */
  readonly slate: SlateHit;
  /** Every Y within ±`uniformTolerance` of the frame's mean (FR-041 (c)). */
  readonly uniform: boolean;
  /** Pixels whose Y differs by more than `changeTolerance` from the previous frame (FR-048); null for frame 0. */
  readonly diff: number | null;
}

/** The host's `slate.drawn` report of one slate, as the controller acted on it (PD3, A-10). */
export interface SlateReport {
  readonly slateId: number;
  readonly scheduledSample: number;
  /** The nominal-clock sample at which the slate was on screen; null when `ok` is false. */
  readonly drawnSample: number | null;
  readonly removedSample: number | null;
  readonly ok: boolean;
  /** The reason of an `ok: false` report, verbatim; null when `ok`. */
  readonly reason: string | null;
}

/** What the recorder did (FR-012, FR-013, FR-045), on the controller's clock. */
export interface RecorderFacts {
  /** Spawn to the first report with `frame > 0`; null when none came within `startTimeoutMs`. */
  readonly startDelayMs: number | null;
  /** The clock's time at that report; null without one. */
  readonly firstFrameAtMs: number | null;
  /** The clock's time at which `q` was written; null when the take never quit the recorder. */
  readonly quitAtMs: number | null;
  /** The clock's time at its exit: FFmpeg records until it reads `q`, up to one `-stats_period` later. */
  readonly exitAtMs: number | null;
  /** Node's exit code; null when the process ended by a signal or never exited. */
  readonly exitCode: number | null;
  readonly progressEnded: boolean;
  readonly killed: boolean;
  /** The last progress report's `frame` and `drop_frames`. */
  readonly frames: number;
  readonly dropFrames: number;
}

/** The host WAV, read and measured by wav.ts, and what the process configuration says it must be (FR-042). */
export interface AudioFacts {
  readonly wav: { readonly ok: true; readonly analysis: WavAnalysis } | { readonly ok: false; readonly reason: string };
  /** The host's `StopSummary.frames`: the blocks processed times the block size. */
  readonly expectedFrames: number;
  readonly expectedSampleRate: number;
  readonly expectedChannels: number;
}

/** The editor window at start and finish (FR-023, FR-047). Measurements hold screen positions: memory only (DS9). */
export interface WindowFacts {
  /** `window.info` at start step 4. */
  readonly start: EditorInfo;
  /** `window.info` at finish step 2; null when the host no longer answered. */
  readonly finish: EditorInfo | null;
  /** An `editor.closed` arrived during the take. */
  readonly editorClosed: boolean;
  /** Measurement 1 of 2 (start step 5) and 2 of 2 (finish step 2; null when it did not run). */
  readonly startMeasurement: WindowMeasurement;
  readonly finishMeasurement: WindowMeasurement | null;
}

/** Everything the checks read. Constructed by the controller only (tasks.md T033). */
export interface TakeFacts {
  readonly configuration: ResolvedConfiguration;
  /** The take's slate token: a slate of another token is "not this take's slate" (FR-035). */
  readonly token: number;
  readonly sampleRate: number;
  /** The content's start and end samples (FR-003, FR-004). */
  readonly content: SampleRange;
  readonly audibleIntervals: TakeContent['audibleIntervals'];
  /** Set when the run configuration's audibleWindowMs is 0 and the segment has a note: it must be heard once (Phase 18 FR-024). */
  readonly soundExpected?: true;
  readonly visibleChanges: TakeContent['visibleChanges'];
  /** The time after the content in which elements were measured (specs/krate-demo-phase23/spec.md FR-025). */
  readonly measuring?: SampleRange;
  /** The host's reports; null for a slate never uploaded. */
  readonly slates: { readonly preRoll: SlateReport | null; readonly postRoll: SlateReport | null };
  /** Pass 1, one per frame the `FrameSource` yielded (its count is the pipe count, FR-037). */
  readonly frames: readonly FrameSummary[];
  /** ffprobe's `best_effort_timestamp_time` per frame, in ms (PD9). */
  readonly frameTimesMs: readonly number[];
  /** ffprobe's stream facts, or why it could not read them. */
  readonly stream: { readonly ok: true; readonly facts: StreamFacts } | { readonly ok: false; readonly error: string };
  readonly recorder: RecorderFacts;
  /** Phase 5's session outcome when the host session ended during the take; null while it is still open. */
  readonly hostOutcome: HostSessionOutcome | null;
  readonly audio: AudioFacts;
  readonly window: WindowFacts;
}

/** Pass 2's reading of one visible change (FR-048). */
export interface UiChange {
  readonly sample: number;
  readonly label?: string;
  /** The change's video time (sample ÷ rate + the pre-roll offset); null without a pre-roll offset. */
  readonly videoMs: number | null;
  /** The last frame before `videoMs`; null when there is none. */
  readonly referenceFrame: number | null;
  /** Frames with video time in [videoMs, videoMs + uiResponseMs]. */
  readonly framesInWindow: number;
  /** The largest difference of those frames against the reference; null when either is missing. */
  readonly maxDiff: number | null;
}

/** PD8 pass 2. */
export interface UiPass {
  readonly changes: readonly UiChange[];
}

/** One slate in the video: consecutive frames showing the take's token (FR-035). */
export interface SlateRun {
  readonly firstFrame: number;
  readonly lastFrame: number;
  readonly consecutiveFrames: number;
  readonly firstFrameMs: number;
  readonly lastFrameMs: number;
  /** The first frame's finder hit: its position (take log only, DS9) and size. */
  readonly hit: SlateHit;
}

export interface CheckResult { readonly name: CheckName; readonly pass: boolean; readonly category: FailureCategory | null;
  readonly measured: Record<string, unknown>; readonly bar: Record<string, unknown>; readonly message: string }

/** 1 ns: see the header. */
const TIME_EPSILON_MS = 1e-6;
/** FFmpeg's default `-stats_period`, the most a first-frame report can lag the first frame (FR-041 (b)). */
const STATS_PERIOD_MS = 500;
/** The screen may show the measuring's last picture this much after its end (specs/krate-demo-phase23/spec.md FR-025). */
const MEASURING_SCREEN_MS = 100;
/** FR-046: every sample's magnitude below full scale. */
const FULL_SCALE = 1;

type Size = { readonly width: number; readonly height: number };

function frameError(index: number, length: number, size: Size): Error {
  return new Error(`frame ${String(index)} holds ${String(length)} bytes, not ${String(size.width)} x ` +
    String(size.height));
}

/** Pixels whose luminance differs by more than the change tolerance. */
function changedPixels(a: Uint8Array, b: Uint8Array): number {
  const tolerance = FIXED_BARS.changeTolerance;
  let n = 0;
  for (let i = 0; i < a.length; i += 1) {
    const d = (a[i] ?? 0) - (b[i] ?? 0);
    if (d > tolerance || d < -tolerance) n += 1;
  }
  return n;
}

/** Every Y within ±uniformTolerance of the frame's mean. */
function isUniform(luma: Uint8Array): boolean {
  let min = 255;
  let max = 0;
  let sum = 0;
  for (const y of luma) {
    if (y < min) min = y;
    if (y > max) max = y;
    sum += y;
  }
  const mean = sum / luma.length;
  return max - mean <= FIXED_BARS.uniformTolerance && mean - min <= FIXED_BARS.uniformTolerance;
}

/** PD8 pass 1 over the decoded Y planes, in order. Holds the previous frame only. */
export async function summariseFrames(frames: AsyncIterable<Uint8Array>, size: Size): Promise<FrameSummary[]> {
  const area = size.width * size.height;
  const summaries: FrameSummary[] = [];
  let previous: Uint8Array | null = null;
  for await (const luma of frames) {
    if (luma.length !== area) throw frameError(summaries.length, luma.length, size);
    summaries.push({
      slate: findSlate(luma, size.width, size.height, 'locate'),
      uniform: isUniform(luma),
      diff: previous === null ? null : changedPixels(previous, luma),
    });
    previous = luma;
  }
  return summaries;
}

function shows(f: TakeFacts, index: number): boolean {
  const hit = f.frames[index]?.slate;
  return hit !== undefined && hit.found && hit.token === f.token;
}

function timeOf(f: TakeFacts, index: number): number {
  const t = f.frameTimesMs[index];
  if (t === undefined) throw new Error(`no timestamp for frame ${String(index)}`);
  return t;
}

/**
 * The slates in the video (FR-035): the runs of consecutive frames showing the take's token. The pre-roll slate is the
 * first run; the post-roll slate is the last run when there are two or more (a run broken by an unreadable frame
 * leaves the pre-roll's later part neither slate). Frames without a timestamp end the search (FR-037 is
 * `verifyReadable`'s).
 */
export function slateRuns(f: TakeFacts): { readonly preRoll: SlateRun | null; readonly postRoll: SlateRun | null } {
  const count = Math.min(f.frames.length, f.frameTimesMs.length);
  const runs: SlateRun[] = [];
  for (let i = 0; i < count; i += 1) {
    if (!shows(f, i)) continue;
    let last = i;
    while (last + 1 < count && shows(f, last + 1)) last += 1;
    const hit = f.frames[i]?.slate ?? { found: false };
    runs.push({ firstFrame: i, lastFrame: last, consecutiveFrames: last - i + 1, firstFrameMs: timeOf(f, i),
      lastFrameMs: timeOf(f, last), hit });
    i = last;
  }
  const first = runs[0] ?? null;
  const final = runs.length >= 2 ? (runs.at(-1) ?? null) : null;
  return { preRoll: first, postRoll: final };
}

/** FR-036: tVideo(first slate frame) − drawnSample ÷ sampleRate × 1000; null without either. */
function offsetMs(f: TakeFacts, run: SlateRun | null, report: SlateReport | null): number | null {
  if (run === null || report === null || report.drawnSample === null) return null;
  return run.firstFrameMs - (report.drawnSample * 1000) / f.sampleRate;
}

function preRollOffset(f: TakeFacts): number | null {
  return offsetMs(f, slateRuns(f).preRoll, f.slates.preRoll);
}

/** A sample's video time through the pre-roll offset (FR-050). */
function videoMsOf(f: TakeFacts, sample: number, preOffset: number): number {
  return (sample * 1000) / f.sampleRate + preOffset;
}

/** The last frame whose video time is at or before `ms` (binary search, so a gap is handled); -1 when none. */
function lastFrameAtOrBefore(times: readonly number[], ms: number): number {
  let lo = 0;
  let hi = times.length - 1;
  let found = -1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if ((times[mid] ?? Number.MAX_VALUE) <= ms + TIME_EPSILON_MS) {
      found = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return found;
}

/** The last frame strictly before `ms`; -1 when none. */
function lastFrameBefore(times: readonly number[], ms: number): number {
  return lastFrameAtOrBefore(times, ms - 2 * TIME_EPSILON_MS);
}

function recordSlate(f: TakeFacts, run: SlateRun | null, report: SlateReport | null): RecordSlate | null {
  if (report === null) return null;
  return {
    slateId: report.slateId,
    scheduledSample: report.scheduledSample,
    drawnSample: report.drawnSample,
    removedSample: report.removedSample,
    firstFrame: run?.firstFrame ?? null,
    firstFrameMs: run?.firstFrameMs ?? null,
    lastFrame: run?.lastFrame ?? null,
    lastFrameMs: run?.lastFrameMs ?? null,
    consecutiveFrames: run?.consecutiveFrames ?? 0,
    offsetMs: offsetMs(f, run, report),
    size: run?.hit.size === undefined ? null : { width: run.hit.size.width, height: run.hit.size.height },
    hostReason: report.ok ? null : report.reason,
  };
}

/** The record's `slates` (FR-051): sizes and frames, never a position (DS9). */
export function recordSlates(f: TakeFacts): { readonly preRoll: RecordSlate | null; readonly postRoll: RecordSlate | null } {
  const runs = slateRuns(f);
  return { preRoll: recordSlate(f, runs.preRoll, f.slates.preRoll),
    postRoll: recordSlate(f, runs.postRoll, f.slates.postRoll) };
}

/** The record's `latency` (FR-036); null unless both offsets exist. */
export function recordLatency(f: TakeFacts): RecordLatency | null {
  const runs = slateRuns(f);
  const pre = offsetMs(f, runs.preRoll, f.slates.preRoll);
  const post = offsetMs(f, runs.postRoll, f.slates.postRoll);
  if (pre === null || post === null) return null;
  return { preRollOffsetMs: pre, postRollOffsetMs: post, residualMs: post - pre };
}

/** The record's `audio` (FR-042, FR-051): the WAV's measured peak per channel and RMS; null when it was not read. */
export function recordAudio(f: TakeFacts): RecordAudio | null {
  if (!f.audio.wav.ok) return null;
  const a = f.audio.wav.analysis;
  return { peak: [...a.peak], rmsDbfs: a.rmsDbfs, frames: a.frames, sampleRate: a.sampleRate, channels: a.channels };
}

/** Pass 2's plan for one change: where its reference and window are, by frame index. */
interface ChangeWindow {
  readonly index: number;
  readonly reference: number;
  readonly first: number;
  readonly last: number;
}

/**
 * PD8 pass 2 (FR-048): for each visible change at video time t (its sample through the pre-roll offset), the largest
 * difference of a frame in [t, t + uiResponseMs] against the last frame before t. One decode holds one reference
 * frame; changes whose reference-to-window stretches overlap with another reference go to a further decode, so no
 * decode holds more than two frames (PD8). `openFrames` yields the Y planes again from the start on each call.
 */
export async function measureUiChanges(f: TakeFacts, openFrames: () => AsyncIterable<Uint8Array>): Promise<UiPass> {
  const preOffset = preRollOffset(f);
  const times = f.frameTimesMs;
  const responseMs = f.configuration.uiResponseMs;
  // FR-048 correction 2026-12-19: the pre-roll offset aligns only to ±1 frame, so the reference is the last frame
  // before t − one frame period; a change shown in a frame stamped just before t is then still measured.
  const framePeriodMs = 1000 / f.configuration.frameRate;
  const results: UiChange[] = f.visibleChanges.map((change) => {
    const videoMs = preOffset === null ? null : videoMsOf(f, change.sample, preOffset);
    const reference = videoMs === null ? -1 : lastFrameBefore(times, videoMs - framePeriodMs);
    const framesInWindow = videoMs === null ? 0
      : lastFrameAtOrBefore(times, videoMs + responseMs) - (reference + 1) + 1;
    return { sample: change.sample, ...(change.label === undefined ? {} : { label: change.label }), videoMs,
      referenceFrame: reference < 0 ? null : reference, framesInWindow: Math.max(framesInWindow, 0), maxDiff: null };
  });

  const windows: ChangeWindow[] = [];
  results.forEach((r, index) => {
    if (r.referenceFrame === null || r.framesInWindow === 0) return;
    windows.push({ index, reference: r.referenceFrame, first: r.referenceFrame + 1,
      last: r.referenceFrame + r.framesInWindow });
  });
  windows.sort((a, b) => a.reference - b.reference);

  // Greedy, in reference order: a decode takes a change that shares its latest reference, or whose reference frame
  // comes at or after the end of every window of that reference (the frame is compared first, then kept).
  const decodes: { windows: ChangeWindow[]; reference: number; end: number }[] = [];
  for (const w of windows) {
    const decode = decodes.find((d) => d.reference === w.reference || w.reference >= d.end);
    if (decode === undefined) {
      decodes.push({ windows: [w], reference: w.reference, end: w.last });
    } else {
      decode.end = decode.reference === w.reference ? Math.max(decode.end, w.last) : w.last;
      decode.reference = w.reference;
      decode.windows.push(w);
    }
  }

  const maxDiff = new Map<number, number>();
  const size = f.configuration.videoSize;
  const area = size.width * size.height;
  for (const decode of decodes) {
    const references = new Set(decode.windows.map((w) => w.reference));
    let reference: Uint8Array | null = null;
    let referenceIndex = -1;
    let index = 0;
    for await (const luma of openFrames()) {
      if (luma.length !== area) throw frameError(index, luma.length, size);
      if (reference !== null) {
        for (const w of decode.windows) {
          if (w.reference !== referenceIndex || index < w.first || index > w.last) continue;
          maxDiff.set(w.index, Math.max(maxDiff.get(w.index) ?? 0, changedPixels(reference, luma)));
        }
      }
      if (references.has(index)) {
        reference = luma;
        referenceIndex = index;
      }
      index += 1;
      if (index > decode.end) break;
    }
  }
  return { changes: results.map((r, i) => ({ ...r, maxDiff: maxDiff.get(i) ?? null })) };
}

function notRun(name: CheckName, bar: Record<string, unknown>, cause: string): CheckResult {
  return { name, pass: false, category: null, measured: {}, bar, message: `not run: ${cause}` };
}

function result(name: CheckName, category: FailureCategory | null, measured: Record<string, unknown>,
  bar: Record<string, unknown>, message: string): CheckResult {
  return { name, pass: category === null, category, measured, bar, message };
}

function fmt(ms: number): string {
  return String(Math.round(ms * 1000) / 1000);
}

/** FR-040: the first frame arrived within `startTimeoutMs`; the start delay is recorded. */
export function verifyStarted(f: TakeFacts): CheckResult {
  const timeout = f.configuration.startTimeoutMs;
  const delay = f.recorder.startDelayMs;
  const bar = { startTimeoutMs: timeout };
  if (delay === null || delay > timeout) {
    const seen = delay === null ? 'no first frame' : `first frame after ${fmt(delay)} ms`;
    return result('started', 'recorder_start_timeout', { startDelayMs: delay }, bar,
      `${seen} within ${String(timeout)} ms`);
  }
  return result('started', null, { startDelayMs: delay }, bar, `first frame after ${fmt(delay)} ms`);
}

/** Whether a frame shows the measuring, whose fill may cover the whole editor (specs/krate-demo-phase23/spec.md SC-007). */
function showsMeasuring(f: TakeFacts, index: number, preOffset: number | null): boolean {
  if (f.measuring === undefined || preOffset === null) return false;
  const ms = timeOf(f, index);
  return ms >= videoMsOf(f, f.measuring.startSample, preOffset) - TIME_EPSILON_MS &&
    ms <= videoMsOf(f, f.measuring.endSample, preOffset) + MEASURING_SCREEN_MS + TIME_EPSILON_MS;
}

/**
 * FR-041: (a) each slate shows the take's token in at least ⌊holdMs × frameRate ÷ 1000⌋ − 2 consecutive frames
 * (`slate_not_found`); (b) the pre-roll slate's first frame lies within slateLeadMs + 500 + slateMarginMs of the file's
 * frame 0 (`slate_late`); (c) no frame between the pre-roll slate's last frame and the post-roll slate's first frame
 * is uniform (`content_uniform`), the measuring's frames left out. The capability and visibility clauses are start's
 * (steps 3 and 6).
 */
export function verifySource(f: TakeFacts): CheckResult {
  const c = f.configuration;
  const holdFrames = Math.floor((c.holdMs * c.frameRate) / 1000);
  const minConsecutive = Math.max(holdFrames - 2, 0);
  const firstWithinMs = c.slateLeadMs + STATS_PERIOD_MS + c.slateMarginMs;
  const bar = { minConsecutive, firstWithinMs };
  const { preRoll, postRoll } = slateRuns(f);
  const preConsecutive = preRoll?.consecutiveFrames ?? 0;
  const postConsecutive = postRoll?.consecutiveFrames ?? 0;
  const preFirstMs = preRoll === null ? null : preRoll.firstFrameMs - timeOf(f, 0);
  let uniformFrames: number | null = null;
  if (preRoll !== null && postRoll !== null) {
    uniformFrames = 0;
    const preOffset = offsetMs(f, preRoll, f.slates.preRoll);
    for (let i = preRoll.lastFrame + 1; i < postRoll.firstFrame; i += 1) {
      if (f.frames[i]?.uniform === true && !showsMeasuring(f, i, preOffset)) uniformFrames += 1;
    }
  }
  const measured = { preConsecutive, postConsecutive, preFirstMs, uniformFrames };

  if (preRoll === null || postRoll === null || preConsecutive < minConsecutive || postConsecutive < minConsecutive) {
    const which = preRoll === null ? 'the pre-roll slate (no frame shows the take\'s token)'
      : postRoll === null ? 'the post-roll slate (one run of the take\'s token only)'
        : `the take's token in ${String(minConsecutive)} consecutive frames (pre-roll ${String(preConsecutive)}, ` +
          `post-roll ${String(postConsecutive)})`;
    return result('source', 'slate_not_found', measured, bar, `not found: ${which}`);
  }
  if (preFirstMs !== null && preFirstMs > firstWithinMs + TIME_EPSILON_MS) {
    return result('source', 'slate_late', measured, bar,
      `the pre-roll slate's first frame is ${fmt(preFirstMs)} ms after frame 0, more than ${String(firstWithinMs)} ms`);
  }
  if (uniformFrames !== null && uniformFrames > 0) {
    return result('source', 'content_uniform', measured, bar,
      `${String(uniformFrames)} uniform frame(s) between the slates`);
  }
  return result('source', null, measured, bar,
    `both slates found (${String(preConsecutive)} and ${String(postConsecutive)} frames); no uniform frame between them`);
}

/**
 * FR-042: the WAV was read; its frame count is the blocks processed times the block size; its rate and channel count
 * are the process configuration's; every sample is finite. With a non-empty `audibleIntervals`: at least one 50 ms
 * window inside the content above `audioFloorDbfs`, and every window wholly inside each interval above it. With an
 * empty one and `soundExpected`: the one content window only (specs/krate-demo-phase18/spec.md FR-024). With neither the
 * structure is the whole check (ruling 2026-12-18). Any miss: `audio_invalid`.
 */
export function verifyAudio(f: TakeFacts): CheckResult {
  const bar = { floorDbfs: f.configuration.audioFloorDbfs };
  const expectedFrames = f.audio.expectedFrames;
  if (!f.audio.wav.ok) {
    return result('audio', 'audio_invalid', { frames: null, expectedFrames, sampleRate: null, channels: null,
      finite: null, quietWindows: 0 }, bar, `the WAV is not readable: ${f.audio.wav.reason}`);
  }
  const a = f.audio.wav.analysis;
  const audible = f.audibleIntervals.length > 0 || f.soundExpected === true;
  const quietWindows = audible ? a.intervalWindows.reduce((n, ws) => n + ws.filter((w) => !w.aboveFloor).length, 0) : 0;
  const measured = { frames: a.frames, expectedFrames, sampleRate: a.sampleRate, channels: a.channels,
    finite: a.finite, quietWindows };
  const misses: string[] = [];
  if (a.frames !== expectedFrames) {
    misses.push(`${String(a.frames)} frames, expected ${String(expectedFrames)}`);
  }
  if (a.sampleRate !== f.audio.expectedSampleRate) {
    misses.push(`${String(a.sampleRate)} Hz, expected ${String(f.audio.expectedSampleRate)}`);
  }
  if (a.channels !== f.audio.expectedChannels) {
    misses.push(`${String(a.channels)} channels, expected ${String(f.audio.expectedChannels)}`);
  }
  if (!a.finite) misses.push(`${String(a.nonFiniteSamples)} non-finite sample(s)`);
  if (audible) {
    if (!a.contentWindows.some((w) => w.aboveFloor)) {
      misses.push(`no 50 ms window inside the content above ${String(a.floorDbfs)} dBFS`);
    }
    if (quietWindows > 0) {
      misses.push(`${String(quietWindows)} window(s) inside an audible interval at or below ${String(a.floorDbfs)} dBFS`);
    }
  }
  if (misses.length > 0) return result('audio', 'audio_invalid', measured, bar, misses.join('; '));
  return result('audio', null, measured, bar, `${String(a.frames)} frames at ${String(a.sampleRate)} Hz, ` +
    `${String(a.channels)} channels, every sample finite${audible ? ', audible where expected' : ''}`);
}

/**
 * FR-043: FFmpeg ended with `progress=end` and exit code 0 after `q`, unkilled (`recorder_killed` when killed after the
 * quit grace, else `recorder_exited`), and the host session is still open (`host_failed`). FR-043's "no detected
 * failure during the take" is the `recording` check's (FR-014's categories, FR-053).
 */
export function verifyCompleted(f: TakeFacts): CheckResult {
  const r = f.recorder;
  const measured = { exitCode: r.exitCode, progressEnded: r.progressEnded, killed: r.killed, hostOutcome: f.hostOutcome };
  if (r.killed) return result('completed', 'recorder_killed', measured, {}, 'FFmpeg was killed after the quit grace');
  if (r.exitCode !== 0 || !r.progressEnded) {
    return result('completed', 'recorder_exited', measured, {},
      `FFmpeg ended with exit code ${String(r.exitCode)}${r.progressEnded ? '' : ' and no progress=end'}`);
  }
  if (f.hostOutcome !== null) {
    return result('completed', 'host_failed', measured, {}, `the host session ended during the take (${f.hostOutcome})`);
  }
  return result('completed', null, measured, {}, 'exit code 0 after progress=end');
}

/**
 * FR-044 and FR-037: ffprobe read one video stream, h264 yuv444p of the configured size at `<frameRate>/1`, and its counted
 * frames equal the recorder's last report, the decode pipe's count and the timestamp count (`output_unreadable`); the
 * dropped ratio drop ÷ (frames + drop) is at most 0.1 % (`frames_dropped`).
 */
export function verifyReadable(f: TakeFacts): CheckResult {
  const c = f.configuration;
  const bar = { width: c.videoSize.width, height: c.videoSize.height, frameRate: c.frameRate,
    maxDropRatio: FIXED_BARS.maxDropRatio };
  const total = f.recorder.frames + f.recorder.dropFrames;
  const dropRatio = total === 0 ? 0 : f.recorder.dropFrames / total;
  if (!f.stream.ok) {
    return result('readable', 'output_unreadable', { codec: null, pixFmt: null, width: null, height: null,
      frameRate: null, frames: null, dropRatio }, bar, `ffprobe could not read the video: ${f.stream.error}`);
  }
  const s = f.stream.facts;
  const measured = { codec: s.codecName, pixFmt: s.pixFmt, width: s.width, height: s.height,
    frameRate: /^[0-9]+\/[0-9]+$/.test(s.avgFrameRate) ? s.avgFrameRate : null, frames: s.nbReadFrames, dropRatio };
  const misses: string[] = [];
  if (s.videoStreams !== 1) misses.push(`${String(s.videoStreams)} video streams, expected one`);
  if (s.codecName !== 'h264') misses.push(`codec ${s.codecName}, expected h264`);
  if (s.pixFmt !== 'yuv444p') misses.push(`pixel format ${s.pixFmt}, expected yuv444p`);
  if (s.width !== c.videoSize.width || s.height !== c.videoSize.height) {
    misses.push(`size ${String(s.width)} x ${String(s.height)}, expected ${String(c.videoSize.width)} x ` +
      String(c.videoSize.height));
  }
  if (s.avgFrameRate !== `${String(c.frameRate)}/1`) {
    misses.push(`frame rate ${s.avgFrameRate}, expected ${String(c.frameRate)}/1`);
  }
  const counts = { nb_read_frames: s.nbReadFrames, recorder: f.recorder.frames, pipe: f.frames.length,
    timestamps: f.frameTimesMs.length };
  if (new Set(Object.values(counts)).size !== 1) {
    misses.push(`frame counts differ: ${Object.entries(counts).map(([k, v]) => `${k} ${String(v)}`).join(', ')}`);
  }
  if (misses.length > 0) return result('readable', 'output_unreadable', measured, bar, misses.join('; '));
  if (dropRatio > FIXED_BARS.maxDropRatio) {
    return result('readable', 'frames_dropped', measured, bar,
      `${String(f.recorder.dropFrames)} of ${String(total)} frames dropped, more than ${String(FIXED_BARS.maxDropRatio)}`);
  }
  return result('readable', null, measured, bar, `${s.codecName} ${s.pixFmt} ${String(s.width)} x ${String(s.height)} ` +
    `at ${s.avgFrameRate}, ${String(s.nbReadFrames)} frames`);
}

/**
 * FR-045: lo = (quitAtMs − firstFrameAtMs) × frameRate ÷ 1000 × (1 − tolerance), hi = (exitAtMs − firstFrameAtMs +
 * startDelayMs) × frameRate ÷ 1000 × (1 + tolerance) (A-13: spawn to exit); the counted frames lie in [lo, hi], else `duration_implausible`.
 */
export function verifyDuration(f: TakeFacts): CheckResult {
  const tolerance = FIXED_BARS.durationTolerance;
  const bar = { tolerance };
  const r = f.recorder;
  if (r.firstFrameAtMs === null || r.quitAtMs === null || r.exitAtMs === null || r.startDelayMs === null) {
    return notRun('duration', bar, 'the recorder has no first frame or was never quit');
  }
  if (!f.stream.ok) return notRun('duration', bar, 'output_unreadable (no counted frames)');
  const frames = f.stream.facts.nbReadFrames;
  const elapsed = r.quitAtMs - r.firstFrameAtMs;
  const fr = f.configuration.frameRate;
  const lo = ((elapsed * fr) / 1000) * (1 - tolerance);
  const hi = (((r.exitAtMs - r.firstFrameAtMs + r.startDelayMs) * fr) / 1000) * (1 + tolerance);
  const measured = { frames, lo, hi };
  const range = `[${fmt(lo)}, ${fmt(hi)}]`;
  if (frames < lo || frames > hi) {
    return result('duration', 'duration_implausible', measured, bar, `${String(frames)} frames outside ${range}`);
  }
  return result('duration', null, measured, bar, `${String(frames)} frames within ${range}`);
}

/** FR-036: |post-roll offset − pre-roll offset| ≤ one frame period, else `latency_drift`. */
export function verifyLatency(f: TakeFacts): CheckResult {
  const maxMs = (FIXED_BARS.residualFramePeriods * 1000) / f.configuration.frameRate;
  const bar = { maxMs };
  const latency = recordLatency(f);
  if (latency === null) return notRun('latency', bar, 'a slate was not found or has no drawn sample');
  const residualMs = latency.residualMs;
  if (Math.abs(residualMs) > maxMs + TIME_EPSILON_MS) {
    return result('latency', 'latency_drift', { residualMs }, bar,
      `residual ${fmt(residualMs)} ms beyond one frame period (${fmt(maxMs)} ms)`);
  }
  return result('latency', null, { residualMs }, bar, `residual ${fmt(residualMs)} ms within one frame period`);
}

/** FR-046: every channel's absolute peak below full scale, else `audio_clipped`. */
export function verifyNotClipped(f: TakeFacts): CheckResult {
  const bar = { below: FULL_SCALE };
  if (!f.audio.wav.ok) return notRun('not_clipped', bar, 'audio_invalid (the WAV is not readable)');
  const peak = Math.max(0, ...f.audio.wav.analysis.peak);
  if (peak >= FULL_SCALE) return result('not_clipped', 'audio_clipped', { peak }, bar, `peak ${String(peak)} at full scale`);
  return result('not_clipped', null, { peak }, bar, `peak ${String(peak)} below full scale`);
}

/**
 * FR-047 and FR-035: `window_closed` on an `editor.closed`, on the finish `window.info` not open or not visible, or on
 * no window found at the finish measurement; `window_resized` when the finish `window.info`'s size or scale or the
 * finish measurement's size differs from start's, or a slate has another size; `window_moved` when the finish
 * measurement's position differs or a slate sits elsewhere (the pre-roll slate at (0, 0) covering the frame, the
 * post-roll slate where the pre-roll slate was). Evidence: sizes and flags, never a position.
 */
export function verifyWindowKept(f: TakeFacts): CheckResult {
  const w = f.window;
  const sizeStart = { width: w.start.width, height: w.start.height };
  const sizeFinish = w.finish === null ? null : { width: w.finish.width, height: w.finish.height };
  const a = w.startMeasurement.client;
  const b = w.finishMeasurement?.client;
  const movedBetween = a === undefined || b === undefined ? null : a.x !== b.x || a.y !== b.y;
  const resizedBetween = a !== undefined && b !== undefined && (a.w !== b.w || a.h !== b.h);

  const { preRoll, postRoll } = slateRuns(f);
  const size = f.configuration.videoSize;
  let slateFault: 'window_moved' | 'window_resized' | null = null;
  let slateMoved: boolean | null = null;
  const located = (run: SlateRun | null): run is SlateRun =>
    run !== null && run.hit.position !== undefined && run.hit.size !== undefined;
  if (preRoll !== null) {
    // A slate decoded but not located (an impure hit no fit could place) cannot be where it belongs.
    if (!located(preRoll) || (postRoll !== null && !located(postRoll))) {
      slateFault = 'window_moved';
    } else {
      slateFault = classifySlate(preRoll.hit, postRoll?.hit ?? null, size.width, size.height);
    }
    slateMoved = slateFault !== null;
  }
  const measured = { sizeStart, sizeFinish, visibleFinish: w.finish?.visible ?? null, movedBetween, slateMoved };

  if (w.editorClosed) return result('window_kept', 'window_closed', measured, {}, 'the editor closed during the take');
  if (w.finish !== null && (!w.finish.open || !w.finish.visible)) {
    return result('window_kept', 'window_closed', measured, {},
      `the editor was ${w.finish.open ? 'not visible' : 'not open'} at finish`);
  }
  if (w.finishMeasurement !== null && !w.finishMeasurement.found) {
    return result('window_kept', 'window_closed', measured, {}, 'no window with the editor\'s title at finish');
  }
  if (w.finish !== null && (w.finish.width !== w.start.width || w.finish.height !== w.start.height ||
    w.finish.contentScale !== w.start.contentScale)) {
    return result('window_kept', 'window_resized', measured, {},
      `the editor was ${String(w.start.width)} x ${String(w.start.height)} at scale ${String(w.start.contentScale)} ` +
      `at start, ${String(w.finish.width)} x ${String(w.finish.height)} at scale ${String(w.finish.contentScale)} at finish`);
  }
  if (resizedBetween) {
    return result('window_kept', 'window_resized', measured, {}, 'the client rectangle changed size between start and finish');
  }
  if (slateFault === 'window_resized') {
    return result('window_kept', 'window_resized', measured, {}, 'a slate was found at another size than the frame\'s');
  }
  if (movedBetween === true) {
    return result('window_kept', 'window_moved', measured, {}, 'the client rectangle moved between start and finish');
  }
  if (slateFault === 'window_moved') {
    return result('window_kept', 'window_moved', measured, {}, 'a slate was found away from the editor\'s rectangle');
  }
  return result('window_kept', null, measured, {},
    `editor open, visible and ${String(w.start.width)} x ${String(w.start.height)} at start and finish`);
}

/**
 * FR-048: F is the first frame after the pre-roll slate that no longer shows the token; the noise threshold is the
 * largest pass-1 difference over the pairs (j − 1, j) with j − 1 ≥ F + 1 and tVideo(j) before the content start
 * (fewer than `minSettlePairs` pairs: `settle_too_short`); each visible change needs a frame in its window that differs
 * from its reference by more than the threshold (`ui_not_updating`).
 */
export function verifyUiUpdates(f: TakeFacts, pass2: UiPass): CheckResult {
  const c = f.configuration;
  const bar = { minPairs: c.minSettlePairs, responseMs: c.uiResponseMs };
  const preRoll = slateRuns(f).preRoll;
  const preOffset = preRollOffset(f);
  if (preRoll === null || preOffset === null) return notRun('ui_updates', bar, 'no pre-roll offset');
  const firstAfter = preRoll.lastFrame + 1; // F
  // FR-048 correction 2026-12-19: the settle pairs end one frame period before the content start (±1 frame alignment).
  const settleEndMs = videoMsOf(f, f.content.startSample, preOffset) - 1000 / c.frameRate;
  let pairs = 0;
  let threshold: number | null = null;
  for (let j = firstAfter + 2; j < f.frames.length && j < f.frameTimesMs.length; j += 1) {
    if (timeOf(f, j) >= settleEndMs - TIME_EPSILON_MS) break;
    const diff = f.frames[j]?.diff ?? 0;
    pairs += 1;
    threshold = Math.max(threshold ?? 0, diff);
  }
  const seen = pass2.changes.filter((ch) => ch.maxDiff !== null && threshold !== null && ch.maxDiff > threshold).length;
  const missed = pass2.changes.length - seen;
  const measured = { threshold, pairs, seen, missed };
  if (pairs < c.minSettlePairs) {
    return result('ui_updates', 'settle_too_short', measured, bar,
      `${String(pairs)} settle pairs before the content, fewer than ${String(c.minSettlePairs)}`);
  }
  if (missed > 0) {
    const labels = pass2.changes.filter((ch) => !(ch.maxDiff !== null && threshold !== null && ch.maxDiff > threshold))
      .map((ch) => ch.label ?? `sample ${String(ch.sample)}`);
    return result('ui_updates', 'ui_not_updating', measured, bar,
      `${String(missed)} of ${String(pass2.changes.length)} visible change(s) not seen above threshold ` +
      `${String(threshold)}: ${labels.join(', ')}`);
  }
  return result('ui_updates', null, measured, bar, `threshold ${String(threshold)} over ${String(pairs)} settle pairs; ` +
    `${String(seen)} of ${String(pass2.changes.length)} visible changes seen`);
}

/**
 * FR-050: each marker's video time (sample ÷ rate × 1000 + the pre-roll offset) and the last frame at or before it. A
 * marker outside [content start, content end] is refused `outside_content`. A take without a pre-roll offset has no
 * video timeline: no marker is mapped (the take is failed by `source` or `latency`).
 */
export function mapMarkers(f: TakeFacts, markers: TakeContent['markers']): RecordMarker[] {
  for (const m of markers) {
    if (m.sample < f.content.startSample || m.sample > f.content.endSample) {
      throw new CaptureRefusal('outside_content', `marker ${m.marker} at ${m.path} (sample ${String(m.sample)}) lies ` +
        `outside the content [${String(f.content.startSample)}, ${String(f.content.endSample)}]`,
      { path: m.path, marker: m.marker, sample: m.sample });
    }
  }
  const preOffset = preRollOffset(f);
  if (preOffset === null) return [];
  return markers.map((m) => {
    const videoMs = videoMsOf(f, m.sample, preOffset);
    return { path: m.path, marker: m.marker, sample: m.sample, videoMs,
      frameIndex: Math.max(lastFrameAtOrBefore(f.frameTimesMs, videoMs), 0) };
  });
}
