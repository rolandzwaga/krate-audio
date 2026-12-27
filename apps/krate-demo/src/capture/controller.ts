// The capture controller (specs/krate-demo-phase9/plan.md section 3.12; FR-001 to FR-006, FR-024, FR-054, FR-055; PD4,
// PD11, PD12; amendments A-10, A-11): one take at a time over an open host session. `start` runs plan 3.12's twelve
// steps, `finish` its four, a failure detected while recording ends the take at once (recorder killed, panic, loop
// stopped) and the next `finish` or `abort` returns its record.
//
// PD4: caller mistakes are refusals (`CaptureRefusal`), thrown before any state changes and before any file is written;
// every take-ending failure of FR-053's list is a record, written to the take's record path (`start` rejects with
// `CaptureTakeFailed` carrying it, `finish` and `abort` resolve with it). The take log is held in memory until start
// step 5 has passed or a record is written, so the step-5 refusal `window_title_ambiguous` leaves no file behind.
//
// PD11: every process is reached through the seams (FR-016); this file imports no process module. PD12: while a take is
// live the host is polled with `stats()` every `hostPollMs`; a rejection naming a dead host is `host_failed`, and the
// session outcome is then read with `host.abort()`, which on an ended session only returns the stored outcome
// (`src/host/adapter.ts`, `abort`).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';

import type { Clock } from '../host/clock.ts';
import { HostAdapterError } from '../host/errors.ts';
import type { HostAdapter } from '../host/index.ts';
import { msToSamples } from '../host/transitions.ts';
import type { EditorInfo, HostCapabilities, HostEvent, HostOutcome, ProcessConfiguration, SlateDrawn, StopSummary }
  from '../host/types.ts';
import { FIXED_BARS, resolveConfiguration, settleTooShort } from './configuration.ts';
import type { ResolvedConfiguration } from './configuration.ts';
import { CaptureRefusal, CaptureTakeFailed } from './errors.ts';
import { FfmpegRecording, checkRecorder, locateTools, recordedArgs, recorderArgs } from './ffmpeg-recorder.ts';
import type { RecorderRegion } from './ffmpeg-recorder.ts';
import type { CaptureController } from './index.ts';
import { TakeLog, writeCaptureRecord } from './record.ts';
import { editorRegion } from './region.ts';
import { productionSeams } from './seams.ts';
import type { CaptureSeams, StreamFacts, ToolResult } from './seams.ts';
import { SLATE_FORMAT } from './slate.ts';
import type { CaptureEvent, CaptureRecord, CaptureStatus, CheckName, FailureCategory, NotificationState, PreflightResult,
  RecordFile, RecordTools, RecordWarning, SampleRange, TakeContent, TakeRequest, TakeStarted, TakeState } from './types.ts';
import { mapMarkers, measureUiChanges, recordAudio, recordLatency, recordSlates, slateRuns, summariseFrames,
  verifyAudio, verifyCompleted, verifyDuration, verifyLatency, verifyNotClipped, verifyReadable, verifySource,
  verifyStarted, verifyUiUpdates, verifyWindowKept } from './verify.ts';
import type { AudioFacts, CheckResult, FrameSummary, RecorderFacts, SlateReport, TakeFacts, UiPass } from './verify.ts';
import { analyseWav, readWav } from './wav.ts';
import { listOutputs, measureWindow, notificationState } from './win32-query.ts';
import type { WindowMeasurement } from './win32-query.ts';

/** FR-053's check order: a record's `category` is its first failing check's in this order. */
const CHECK_ORDER: readonly CheckName[] = ['preflight', 'start', 'recording', 'started', 'source', 'audio', 'completed',
  'readable', 'duration', 'latency', 'not_clipped', 'window_kept', 'ui_updates'];
/** PD12: the names every call on an ended session rejects with (`src/host/adapter.ts`, `endErrorOf`). */
const DEAD_HOST: ReadonlySet<string> = new Set(['host_crashed', 'host_hung', 'host_aborted', 'host_protocol_violation']);
/** Start step 11 and finish step 1: the slack added to a slate's `slate.drawn` wait (plan 3.12). */
const SLATE_WAIT_EXTRA_MS = 2000;
const TAKE_ID = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
/** The demo host's process defaults (`apps/krate-demo/host/src/process_config.h:20-27`), for a record written before
 *  `configure` answered. */
const HOST_DEFAULTS = { pacing: 'realtime', sampleRate: 48000, blockSize: 256, channels: 'stereo' } as const;
/** A tool path or version not known when the record is written (the schema needs a non-empty string). */
const UNAVAILABLE = 'unavailable';
const NO_EDITOR: EditorInfo = { open: false, visible: false, width: 0, height: 0, contentScale: 1,
  contentScaleSupported: false, canResize: false, offeredMonitorScale: null };
const NOT_MEASURED: WindowMeasurement = { found: false, matches: 0 };

/** Wakes every await of a take whose failure was detected, so its sequence stops where it is. */
class TakeEnded extends Error {
  constructor() {
    super('the take ended');
    this.name = 'TakeEnded';
  }
}

function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function isHostError(error: unknown, name: string): error is HostAdapterError {
  return error instanceof HostAdapterError && error.name_ === name;
}

function isDeadHost(error: unknown): error is HostAdapterError {
  return error instanceof HostAdapterError && DEAD_HOST.has(error.name_);
}

function passed(name: CheckName, message: string): CheckResult {
  return { name, pass: true, category: null, measured: {}, bar: {}, message };
}

/**
 * The take log of plan 3.11, held in memory until `commit()`: each line keeps the clock time of its call, so a line
 * written late carries the time it happened.
 */
class PendingLog {
  readonly #clock: Clock;
  readonly #log: TakeLog;
  #stamp: number | null = null;
  #pending: { readonly t: number; readonly write: (log: TakeLog) => void }[] | null = [];

  constructor(file: string, clock: Clock) {
    this.#clock = clock;
    const stamped: Clock = {
      now: () => this.#stamp ?? clock.now(),
      setTimeout: (fn, ms) => clock.setTimeout(fn, ms),
      clearTimeout: (h) => {
        clock.clearTimeout(h);
      },
      setInterval: (fn, ms) => clock.setInterval(fn, ms),
      clearInterval: (h) => {
        clock.clearInterval(h);
      },
    };
    this.#log = new TakeLog(file, stamped);
  }

  write(line: (log: TakeLog) => void): void {
    if (this.#pending === null) line(this.#log);
    else this.#pending.push({ t: this.#clock.now(), write: line });
  }

  commit(): void {
    const pending = this.#pending;
    if (pending === null) return;
    this.#pending = null;
    for (const entry of pending) {
      this.#stamp = entry.t;
      entry.write(this.#log);
    }
    this.#stamp = null;
  }
}

type QuitFacts = Awaited<ReturnType<FfmpegRecording['quit']>>;

interface Take {
  readonly request: TakeRequest;
  readonly host: HostAdapter;
  readonly config: ResolvedConfiguration;
  readonly token: number;
  readonly log: PendingLog;
  state: TakeState;
  /** The checks decided before verification: `preflight`, `start`, `recording` (FR-053). */
  readonly checks: Map<CheckName, CheckResult>;
  readonly errors: { category: FailureCategory; message: string }[];
  /** The first detected failure; later ones are not the take's (PD4). */
  failure: { readonly check: CheckName; readonly category: FailureCategory; readonly message: string } | null;
  /** No failure is detected any more: the take is being verified or was abandoned. */
  closed: boolean;
  warnings: RecordWarning[];
  notificationState: NotificationState;
  tools: RecordTools;
  located: { readonly ffmpeg: string; readonly ffprobe: string } | null;
  capabilities: HostCapabilities | null;
  effective: ProcessConfiguration | null;
  startInfo: EditorInfo | null;
  startMeasurement: WindowMeasurement | null;
  region: RecorderRegion | null;
  recording: FfmpegRecording | null;
  firstFrame: { readonly startDelayMs: number; readonly atMs: number } | null;
  quit: QuitFacts | null;
  loopRequested: boolean;
  loopStopped: boolean;
  slates: { preRoll: SlateReport | null; postRoll: SlateReport | null };
  readonly uploaded: Set<number>;
  readonly drawn: Map<number, SlateDrawn>;
  readonly slateWaiters: Map<number, (drawn: SlateDrawn) => void>;
  readonly timers: Set<unknown>;
  contentStart: number | null;
  hostOutcome: HostOutcome | null;
  readonly ended: PromiseWithResolvers<never>;
  readonly inFlight: Set<Promise<unknown>>;
  cleanup: Promise<void> | null;
  completion: Promise<CaptureRecord> | null;
  unsubscribe: (() => void) | null;
  poll: unknown;
  polling: boolean;
  loggedReports: number;
}

function refusePath(member: string, value: string, why: string): CaptureRefusal {
  return new CaptureRefusal('invalid_path', `paths.${member} = ${JSON.stringify(value)} ${why}`, { member });
}

/** PD4 `invalid_path`: four absolute local file paths, each in an existing folder, no two the same. */
function checkPaths(paths: TakeRequest['paths']): void {
  const seen = new Map<string, string>();
  for (const member of ['video', 'wav', 'record', 'log'] as const) {
    const value: unknown = paths[member];
    if (typeof value !== 'string' || value === '') {
      throw new CaptureRefusal('invalid_path', `paths.${member} must be a non-empty string`, { member });
    }
    if (!path.isAbsolute(value) || /^[\\/]{2}/.test(value) || value.includes('\0')) {
      throw refusePath(member, value, 'is not an absolute local file path');
    }
    const dir = fs.statSync(path.dirname(value), { throwIfNoEntry: false });
    if (dir?.isDirectory() !== true) throw refusePath(member, value, 'is not in an existing folder');
    if (fs.statSync(value, { throwIfNoEntry: false })?.isDirectory() === true) {
      throw refusePath(member, value, 'names a folder, not a file');
    }
    const key = path.resolve(value).toLowerCase();
    const other = seen.get(key);
    if (other !== undefined) throw refusePath(member, value, `is the same file as paths.${other}`);
    seen.set(key, member);
  }
}

function refuseOutside(what: string, sample: number, start: number, end: number, data: unknown): CaptureRefusal {
  return new CaptureRefusal('outside_content', `${what} (sample ${String(sample)}) lies outside the content ` +
    `[${String(start)}, ${String(end)}]`, data);
}

/** FR-004, FR-050: every audible interval, visible change and marker lies inside [content start, content end]; the
 *  measuring starts at or after the content end (specs/krate-demo-phase23/spec.md FR-025). */
function checkContent(content: TakeContent, start: number): void {
  const end = content.contentEndSample;
  if (!Number.isSafeInteger(end) || end < start) {
    throw new CaptureRefusal('outside_content', `contentEndSample ${String(end)} is not a sample at or after the ` +
      `content start ${String(start)}`, { contentEndSample: end });
  }
  const inside = (s: number): boolean => Number.isFinite(s) && s >= start && s <= end;
  for (const interval of content.audibleIntervals) {
    for (const s of [interval.startSample, interval.endSample]) {
      if (!inside(s) || interval.endSample < interval.startSample) {
        throw refuseOutside(`audible interval [${String(interval.startSample)}, ${String(interval.endSample)}]`, s,
          start, end, { audibleInterval: interval });
      }
    }
  }
  for (const change of content.visibleChanges) {
    if (!inside(change.sample)) {
      throw refuseOutside(`visible change ${change.label ?? ''}`.trim(), change.sample, start, end,
        { visibleChange: change });
    }
  }
  for (const m of content.markers) {
    if (!inside(m.sample)) {
      throw refuseOutside(`marker ${m.marker} at ${m.path}`, m.sample, start, end,
        { path: m.path, marker: m.marker, sample: m.sample });
    }
  }
  const measuring = content.measuring;
  if (measuring === undefined) return;
  const { startSample, endSample } = measuring;
  if (!Number.isSafeInteger(startSample) || !Number.isSafeInteger(endSample) || startSample < end ||
    endSample < startSample) {
    throw new CaptureRefusal('outside_content', `the measuring [${String(startSample)}, ${String(endSample)}] is not a ` +
      `range of samples at or after the content end ${String(end)}`, { measuring });
  }
}

/** FR-051's file facts: size and a SHA-256 read as a stream; null when there is no such file. */
async function fileFacts(file: string): Promise<RecordFile | null> {
  const stat = await fs.promises.stat(file).catch(() => null);
  if (stat?.isFile() !== true) return null;
  const hash = createHash('sha256');
  for await (const chunk of fs.createReadStream(file)) hash.update(chunk as Buffer);
  return { path: file, bytes: stat.size, sha256: hash.digest('hex') };
}

/** Why the notification query gave no state (amendment A-10): its error, or its exit status and stderr. */
function queryFailure(result: ToolResult | undefined): string {
  if (result === undefined) return 'no answer';
  const stderr = result.stderr.trim();
  const why = result.error ?? (result.status === 0 ? 'no state 1 to 7 in its answer' : `exit status ${String(result.status)}`);
  return stderr === '' ? why : `${why}: ${stderr}`;
}

class Controller implements CaptureController {
  readonly component = 'capture';
  readonly #seams: CaptureSeams;
  readonly #listeners = new Set<(event: CaptureEvent) => void>();
  #take: Take | null = null;
  #last: Take | null = null;

  constructor(seams: CaptureSeams) {
    this.#seams = seams;
  }

  preflight(env: NodeJS.ProcessEnv): Promise<PreflightResult> {
    return this.#preflight(env, null);
  }

  async start(take: TakeRequest): Promise<TakeStarted> {
    if (this.#take !== null) {
      throw new CaptureRefusal('take_in_progress', `take ${this.#take.request.takeId} is in progress (state ` +
        `${this.#take.state}); one take at a time (FR-002)`, { takeId: this.#take.request.takeId });
    }
    const config = resolveConfiguration(take.configuration);
    if (!TAKE_ID.test(take.takeId)) {
      throw new CaptureRefusal('invalid_configuration', `takeId ${JSON.stringify(take.takeId)} must match ` +
        TAKE_ID.source, { member: 'takeId' });
    }
    checkPaths(take.paths);

    const t = this.#newTake(take, config);
    const previous = this.#last;
    this.#take = t;
    this.#last = t;
    this.#setState(t, 'starting');
    try {
      return await this.#startSteps(t);
    } catch (error) {
      if (error instanceof CaptureRefusal) {
        // Step 5's `window_title_ambiguous`: nothing has started and the log was never written.
        this.#take = null;
        this.#last = previous;
        t.state = 'idle';
        this.#emit({ type: 'state', state: 'idle', atMs: this.#seams.clock.now() });
        throw error;
      }
      throw new CaptureTakeFailed(await this.#afterError(t, error, 'start'));
    }
  }

  async finish(content: TakeContent): Promise<CaptureRecord> {
    const t = this.#take;
    if (t === null) throw new CaptureRefusal('no_take', 'no take is in progress');
    if (t.completion !== null) return t.completion;
    if (t.failure !== null) return this.#complete(t);
    if (t.state !== 'recording' || t.contentStart === null) {
      throw new CaptureRefusal('take_in_progress', `take ${t.request.takeId} has not started (state ${t.state}): ` +
        'finish follows the resolution of start', { takeId: t.request.takeId });
    }
    checkContent(content, t.contentStart);
    this.#setState(t, 'finishing');
    let completion: Promise<CaptureRecord>;
    try {
      const c = t.config;
      const rate = this.#sampleRate(t);
      // Step 1: the post-roll slate at FR-021's place, or later when finish comes late (A-11). With a measuring, which
      // ends at or after the content, the settle time counts from its end (specs/krate-demo-phase23/spec.md FR-025).
      const lastSample = content.measuring?.endSample ?? content.contentEndSample;
      const post = await this.#placeSlate(t, 2, (loop) => Math.max(lastSample + msToSamples(c.settleMs, rate),
        loop + msToSamples(c.slateLeadMs, rate)), 'recording');
      const waitMs = ((post.at - post.loop) * 1000) / rate + c.holdMs + c.slateMarginMs + SLATE_WAIT_EXTRA_MS;
      await this.#awaitSlate(t, 2, post.at, waitMs, 'recording');
      // Step 2: recorder, clear and panic, stop, the finish snapshot and measurement 2 of 2.
      this.#stopPoll(t);
      const recording = t.recording;
      if (recording !== null) t.quit = await this.#guard(t, recording.quit());
      await this.#host(t, this.#releaseAll(t));
      const summary = await this.#host(t, t.host.stop());
      t.loopStopped = true;
      const finishInfo = await this.#host(t, t.host.presentation.info());
      const finishMeasurement = await this.#host(t, measureWindow(this.#seams.runTool, t.request.env,
        t.request.editorTitle));
      t.log.write((log) => {
        log.window('finish', finishMeasurement);
      });
      t.closed = true;
      completion = this.#verify(t, content, summary, finishInfo, finishMeasurement);
      t.completion = completion;
    } catch (error) {
      return this.#afterError(t, error, 'recording');
    }
    return completion;
  }

  async abort(reason: string): Promise<CaptureRecord> {
    const t = this.#take;
    if (t === null) {
      throw new CaptureRefusal('no_take', `no take is in progress: abort (${reason}) has nothing to end`);
    }
    if (t.completion !== null) return t.completion;
    this.#fail(t, t.state === 'starting' ? 'start' : 'recording', 'aborted', `aborted: ${reason}`);
    return this.#complete(t);
  }

  status(): CaptureStatus {
    const t = this.#take ?? this.#last;
    if (t === null) return { state: 'idle', frames: 0, dropFrames: 0, dupFrames: 0, errors: [] };
    const s = t.recording?.status();
    return { state: t.state, frames: s?.frames ?? 0, dropFrames: s?.dropFrames ?? 0, dupFrames: s?.dupFrames ?? 0,
      errors: [...t.errors] };
  }

  onEvent(listener: (event: CaptureEvent) => void): () => void {
    this.#listeners.add(listener);
    return () => {
      this.#listeners.delete(listener);
    };
  }

  // ---- Start (plan 3.12 steps 1 to 12) --------------------------------------------------------------------------------

  async #startSteps(t: Take): Promise<TakeStarted> {
    const { request: r, config: c, host } = t;
    // 1. Preflight (FR-010, FR-025).
    const preflight = await this.#preflight(r.env, t);
    if (!preflight.ok) throw this.#failure(t, 'preflight', preflight.category, preflight.message);
    t.warnings = [...preflight.warnings];
    t.checks.set('preflight', passed('preflight', 'ffmpeg and ffprobe found; ddagrab lists every required option'));

    // 2. FR-020's settle bound and FR-006's requested pacing.
    if (settleTooShort(c)) {
      const frames = Math.floor((c.settleMs * c.frameRate) / 1000);
      throw this.#failure(t, 'start', 'settle_too_short', `settleMs ${String(c.settleMs)} holds ${String(frames)} ` +
        `frames at ${String(c.frameRate)} fps, fewer than minSettlePairs + 2 = ${String(c.minSettlePairs + 2)}`);
    }
    if (r.process.pacing !== 'realtime') {
      throw this.#failure(t, 'start', 'host_not_realtime', `the process configuration asks for pacing ` +
        `${r.process.pacing ?? '(none)'}; a take records in realtime only (FR-006)`);
    }

    // 3. The slate capability (FR-041).
    const capabilities = await this.#host(t, host.capabilities());
    t.capabilities = capabilities;
    if (capabilities.slate?.version !== SLATE_FORMAT) {
      throw this.#failure(t, 'start', 'slate_unsupported', `the host (version ${capabilities.hostVersion}) has no ` +
        `slate capability of format ${String(SLATE_FORMAT)}`);
    }

    // 4. The editor at start (FR-047's start snapshot) and its content scale (A-10).
    let info = await this.#host(t, host.presentation.info());
    if (!info.open) throw this.#failure(t, 'start', 'window_closed', 'editor not open at start (window.info open: false)');
    if (info.contentScale !== c.contentScale) {
      try {
        await this.#host(t, host.presentation.setContentScale(c.contentScale));
      } catch (error) {
        if (!isHostError(error, 'unsupported')) throw error;
        throw this.#failure(t, 'start', 'size_mismatch', `the host cannot set content scale ` +
          `${String(c.contentScale)} (unsupported: ${error.message}), so the editor cannot give the configured ` +
          `${String(c.videoSize.width)} x ${String(c.videoSize.height)} region`);
      }
      info = await this.#host(t, host.presentation.info());
    }
    t.startInfo = info;

    // 5. Measurement 1 of 2 (FR-023) and the region (FR-022, FR-026, DS11).
    const measurement = await this.#host(t, measureWindow(this.#seams.runTool, r.env, r.editorTitle));
    if (measurement.matches > 1) {
      throw new CaptureRefusal('window_title_ambiguous', `${String(measurement.matches)} top-level windows carry the ` +
        `title ${JSON.stringify(r.editorTitle)}`, { title: r.editorTitle, matches: measurement.matches });
    }
    t.startMeasurement = measurement;
    t.log.commit();
    t.log.write((log) => {
      log.window('start', measurement);
    });
    const region = editorRegion(measurement);
    if (!region.ok) {
      if (region.category === 'window_off_output') {
        const outputs = await this.#host(t, listOutputs(this.#seams.runTool, r.env));
        t.log.write((log) => {
          log.outputs(outputs);
        });
      }
      throw this.#failure(t, 'start', region.category, region.category === 'window_closed'
        ? `no window titled ${JSON.stringify(r.editorTitle)} was found at start (measurement 1 of 2)`
        : region.message);
    }
    const { width, height } = region.region;
    if (width !== c.videoSize.width || height !== c.videoSize.height) {
      throw this.#failure(t, 'start', 'size_mismatch', `the editor's client area gives a ${String(width)} x ` +
        `${String(height)} region (rounded down to even); videoSize is ${String(c.videoSize.width)} x ` +
        String(c.videoSize.height));
    }
    t.region = region.region;

    // 6. Visibility (FR-024).
    const focus = await this.#host(t, host.presentation.focus());
    if (!focus.visible) {
      throw this.#failure(t, 'start', 'window_not_visible', 'window.focus answered visible: false');
    }

    // 7. The process configuration, realtime only (FR-006).
    const effective = await this.#host(t, host.configure(r.process));
    t.effective = effective;
    if (effective.pacing !== 'realtime') {
      throw this.#failure(t, 'start', 'host_not_realtime', `the host applied pacing ${String(effective.pacing)} to a ` +
        'realtime request (FR-006)');
    }
    t.checks.set('start', passed('start', `editor window ${String(width)} x ${String(height)} on output ` +
      `${String(region.region.outputIdx)}; slate capability ${String(SLATE_FORMAT)}`));

    // 8. The loop (DS2), the host poll (PD12) and the host's notifications.
    t.unsubscribe = host.onEvent((event) => {
      this.#onHostEvent(t, event);
    });
    t.loopRequested = true;
    await this.#host(t, host.start(r.paths.wav));
    this.#setState(t, 'recording');
    t.poll = this.#seams.clock.setInterval(() => {
      this.#pollHost(t);
    }, c.hostPollMs);

    // 9. The recorder and its first frame (FR-011, FR-012).
    const located = this.#located(t);
    const args = recorderArgs(region.region, c.frameRate, r.paths.video);
    t.log.write((log) => {
      log.tool(located.ffmpeg, args);
    });
    const recording = new FfmpegRecording(this.#seams.launchRecorder, this.#seams.clock, located.ffmpeg, args, r.env,
      { startTimeoutMs: c.startTimeoutMs, quitGraceMs: c.quitGraceMs, stallMs: c.stallMs,
        maxDropRatio: FIXED_BARS.maxDropRatio },
      (category, message) => {
        this.#fail(t, category === 'recorder_start_timeout' ? 'started' : 'recording', category, message);
      });
    t.recording = recording;
    t.firstFrame = await this.#guard(t, recording.firstFrame);

    // 10 to 12. The pre-roll slate, its slate.drawn, and the content's first sample.
    const rate = this.#sampleRate(t);
    const pre = await this.#placeSlate(t, 1, (loop) => loop + msToSamples(c.slateLeadMs, rate), 'start');
    const drawn = await this.#awaitSlate(t, 1, pre.at, c.slateLeadMs + c.holdMs + c.slateMarginMs +
      SLATE_WAIT_EXTRA_MS, 'start');
    // FR-021 A-12: on a whole second of the sample clock, so every take starts its content at the same sample and
    // renders the same audio (block-rate parameter work and free-running plugin state both depend on it).
    t.contentStart = Math.ceil((drawn.removedSample + msToSamples(c.settleMs, rate)) / rate) * rate;
    return { takeId: r.takeId, contentStartSample: t.contentStart, sampleRate: rate, blockSize: this.#blockSize(t) };
  }

  /** Step 1 (FR-010, FR-011, FR-025): tools, `ddagrab` options, versions, then the notification rule of A-10. */
  async #preflight(env: NodeJS.ProcessEnv, t: Take | null): Promise<PreflightResult> {
    const located = locateTools(env, (p) => fs.existsSync(p));
    if ('missing' in located) return { ok: false, category: 'recorder_unavailable', message: located.missing };
    if (t !== null) {
      t.located = located;
      t.tools = { ffmpeg: { path: located.ffmpeg, version: UNAVAILABLE },
        ffprobe: { path: located.ffprobe, version: UNAVAILABLE } };
    }
    const run = this.#seams.runTool;
    const checked = await checkRecorder(run, located.ffmpeg, located.ffprobe, env);
    if (!checked.ok) return { ok: false, category: 'recorder_unavailable', message: checked.message };
    if (t !== null) {
      t.tools = { ffmpeg: { path: located.ffmpeg, version: checked.ffmpegVersion },
        ffprobe: { path: located.ffprobe, version: checked.ffprobeVersion } };
    }
    const query: { result?: ToolResult } = {};
    const state = await notificationState(async (exe, args, options) => {
      const result = await run(exe, args, options);
      query.result = result;
      return result;
    }, env);
    if (t !== null) t.notificationState = state;
    const warnings: RecordWarning[] = [];
    if (state === 'QUNS_ACCEPTS_NOTIFICATIONS' || state === 'unknown') {
      const message = state === 'unknown'
        ? `the notification state query failed (${queryFailure(query.result)}): notifications cannot be shown to be ` +
          'suppressed (state unknown)'
        : 'notifications are not suppressed (QUNS_ACCEPTS_NOTIFICATIONS): a toast may appear in the recording';
      warnings.push({ name: 'notifications_not_suppressed', message });
    }
    return { ok: true, ffmpeg: located.ffmpeg, ffprobe: located.ffprobe, ffmpegVersion: checked.ffmpegVersion,
      ffprobeVersion: checked.ffprobeVersion, notificationState: state, warnings };
  }

  /** Start step 10 and finish step 1: one upload, retried once with fresh stats on `ScheduleInPast` (A-10). */
  async #placeSlate(t: Take, slateId: number, place: (loopSample: number) => number, check: CheckName):
    Promise<{ readonly loop: number; readonly at: number }> {
    let refused: HostAdapterError | null = null;
    for (let attempt = 0; attempt < 2; attempt += 1) {
      const stats = await this.#host(t, t.host.stats());
      const loop = stats.lastBlock === null ? 0 : Number(stats.lastBlock.projectTimeSamples) + this.#blockSize(t);
      const at = place(loop);
      t.uploaded.add(slateId);
      try {
        await this.#host(t, t.host.uploadSchedule([{ kind: 'slate', slateId, token: t.token, holdMs: t.config.holdMs }],
          { atSample: at }));
        return { loop, at };
      } catch (error) {
        t.uploaded.delete(slateId);
        if (!isHostError(error, 'schedule_in_past')) throw error;
        refused = error;
      }
    }
    const data = refused?.data;
    const loopSample = typeof data === 'object' && data !== null && 'loopSample' in data ? String(data.loopSample) : '?';
    throw this.#failure(t, check, 'slate_not_found', `slate ${String(slateId)} was refused twice with ScheduleInPast ` +
      `(${refused?.name_ ?? 'schedule_in_past'}, loopSample ${loopSample}): ${refused?.message ?? ''}`);
  }

  /** Start step 11 and finish step 1: the slate's `slate.drawn`, mapped as A-10 lists. */
  async #awaitSlate(t: Take, slateId: number, at: number, timeoutMs: number, check: CheckName):
    Promise<{ readonly drawnSample: number; readonly removedSample: number }> {
    const drawn = await this.#guard(t, this.#slateDrawn(t, slateId, timeoutMs));
    const report: SlateReport = drawn?.ok === true
      ? { slateId, scheduledSample: Number(drawn.scheduledSample), drawnSample: Number(drawn.drawnSample),
        removedSample: Number(drawn.removedSample), ok: true, reason: null }
      : { slateId, scheduledSample: drawn === null ? at : Number(drawn.scheduledSample), drawnSample: null,
        removedSample: null, ok: false, reason: drawn?.reason ?? null };
    if (slateId === 1) t.slates.preRoll = report;
    else t.slates.postRoll = report;
    if (drawn === null) {
      throw this.#failure(t, check, 'slate_not_found', `no slate.drawn for slate ${String(slateId)} within ` +
        `${String(Math.round(timeoutMs))} ms`);
    }
    if (!drawn.ok) {
      throw this.#failure(t, check, drawn.reason === 'editor_closed' ? 'window_closed' : 'slate_not_found',
        `the host did not draw slate ${String(slateId)}: ${drawn.reason}`);
    }
    return { drawnSample: Number(drawn.drawnSample), removedSample: Number(drawn.removedSample) };
  }

  #slateDrawn(t: Take, slateId: number, timeoutMs: number): Promise<SlateDrawn | null> {
    const already = t.drawn.get(slateId);
    if (already !== undefined) return Promise.resolve(already);
    return new Promise((resolve) => {
      const clock = this.#seams.clock;
      const timer = clock.setTimeout(() => {
        t.timers.delete(timer);
        t.slateWaiters.delete(slateId);
        resolve(null);
      }, timeoutMs);
      t.timers.add(timer);
      t.slateWaiters.set(slateId, (drawn) => {
        clock.clearTimeout(timer);
        t.timers.delete(timer);
        t.slateWaiters.delete(slateId);
        resolve(drawn);
      });
    });
  }

  #onHostEvent(t: Take, event: HostEvent): void {
    if (event.method === 'slate.drawn') {
      const id = event.params.slateId;
      if (!t.uploaded.has(id) || t.drawn.has(id)) return;
      t.drawn.set(id, event.params);
      t.log.write((log) => {
        log.hostEvent(event);
      });
      t.slateWaiters.get(id)?.(event.params);
    } else if (event.method === 'editor.closed') {
      if (t.failure !== null || t.closed) return;
      t.log.write((log) => {
        log.hostEvent(event);
      });
      this.#fail(t, t.state === 'starting' ? 'start' : 'recording', 'window_closed',
        `the editor closed during the take (byUser: ${String(event.params.byUser)})`);
    }
  }

  /** PD12: `stats()` every `hostPollMs`; a dead host is `host_failed`. Also logs and reports new progress. */
  #pollHost(t: Take): void {
    this.#logProgress(t);
    if (t.polling || t.failure !== null || t.closed) return;
    t.polling = true;
    this.#host(t, t.host.stats()).then(() => {
      t.polling = false;
    }, (error: unknown) => {
      t.polling = false;
      if (isDeadHost(error)) this.#fail(t, 'recording', 'host_failed', `the host ended during the take: ${error.message}`);
    });
  }

  #logProgress(t: Take): void {
    const recording = t.recording;
    if (recording === null || recording.reports.length === t.loggedReports) return;
    for (const report of recording.reports.slice(t.loggedReports)) {
      t.log.write((log) => {
        log.progress(report);
      });
    }
    t.loggedReports = recording.reports.length;
    const s = recording.status();
    this.#emit({ type: 'progress', frames: s.frames, dropFrames: s.dropFrames, dupFrames: s.dupFrames });
  }

  #stopPoll(t: Take): void {
    if (t.poll !== null) this.#seams.clock.clearInterval(t.poll);
    t.poll = null;
  }

  // ---- Failure (plan 3.12 "Detected failure") -------------------------------------------------------------------------

  /** The first detected failure ends the take at once: state `failed`, recorder killed, poll stopped, then clear,
   *  panic and stop when the host answers (FR-055). Later failures are ignored. */
  #fail(t: Take, check: CheckName, category: FailureCategory, message: string): void {
    if (t.failure !== null || t.closed) return;
    t.failure = { check, category, message };
    t.errors.push({ category, message });
    if (check !== 'started') t.checks.set(check, { name: check, pass: false, category, measured: {}, bar: {}, message });
    this.#emit({ type: 'failure', category, message });
    this.#setState(t, 'failed');
    t.recording?.kill();
    this.#stopPoll(t);
    t.ended.reject(new TakeEnded());
    t.cleanup = this.#cleanup(t, category);
  }

  /** `#fail`, as the error a start step throws. */
  #failure(t: Take, check: CheckName, category: FailureCategory, message: string): TakeEnded {
    this.#fail(t, check, category, message);
    return new TakeEnded();
  }

  /**
   * What precedes a stop of the loop that the controller decides on (specs/krate-demo-phase10/spec.md FR-042 steps 1 and
   * 2, SC-004): the schedule cleared, so that no item left in it sounds after the panic, then every note released; both
   * sent in this turn, in this order. Whoever calls `abort` has cleared the schedule before it.
   */
  async #releaseAll(t: Take): Promise<void> {
    await Promise.all([t.host.clearSchedule(), t.host.panic()]);
  }

  async #cleanup(t: Take, category: FailureCategory | null): Promise<void> {
    await Promise.allSettled([...t.inFlight]);
    try {
      if (category === 'host_failed') {
        t.hostOutcome = await t.host.abort('capture: host ended');
      } else if (t.loopRequested && !t.loopStopped) {
        try {
          await (category === 'aborted' ? t.host.panic() : this.#releaseAll(t));
          await t.host.stop();
          t.loopStopped = true;
        } catch (error) {
          if (isDeadHost(error)) t.hostOutcome = await t.host.abort('capture: host ended');
        }
      }
    } finally {
      if (t.recording !== null) t.quit = await t.recording.quit();
    }
  }

  /** A start or finish step threw: a take-ending failure completes the record; anything else abandons the take. */
  async #afterError(t: Take, error: unknown, check: CheckName): Promise<CaptureRecord> {
    if (!(error instanceof TakeEnded) && t.failure === null) {
      if (isDeadHost(error)) {
        this.#fail(t, check, 'host_failed', `the host ended during the take: ${error.message}`);
      } else if (isHostError(error, 'editor_unavailable')) {
        this.#fail(t, check, 'window_closed', `the editor is not available: ${error.message}`);
      } else {
        return this.#abandon(t, error);
      }
    }
    return this.#complete(t);
  }

  /** An error outside FR-053's list (a host refusal the plan does not name): the take ends without a record, its
   *  recorder and loop stopped, and the error goes to the caller. */
  async #abandon(t: Take, error: unknown): Promise<never> {
    t.closed = true;
    t.recording?.kill();
    this.#stopPoll(t);
    t.ended.reject(new TakeEnded());
    await this.#cleanup(t, null).catch(() => undefined);
    this.#release(t);
    if (t.state !== 'failed') this.#setState(t, 'failed');
    t.log.commit();
    throw error;
  }

  #complete(t: Take): Promise<CaptureRecord> {
    t.completion ??= this.#completeFailed(t);
    return t.completion;
  }

  /** The record of a take that ended on a detected failure: the checks that could not run are listed "not run". */
  async #completeFailed(t: Take): Promise<CaptureRecord> {
    await (t.cleanup ?? Promise.resolve());
    t.closed = true;
    const cause = t.failure?.category ?? 'aborted';
    const f = this.#facts(t, null);
    const checks = CHECK_ORDER.map((name): CheckResult => {
      const decided = t.checks.get(name);
      if (decided !== undefined) return decided;
      if (name === 'started' && t.recording !== null && (t.firstFrame !== null || cause === 'recorder_start_timeout')) {
        return verifyStarted(f);
      }
      return this.#notRun(name, f, cause);
    });
    return this.#write(t, checks, null, f, [], null);
  }

  // ---- Finish steps 3 and 4: verification and the record -------------------------------------------------------------

  async #verify(t: Take, content: TakeContent, summary: StopSummary, finishInfo: EditorInfo,
    finishMeasurement: WindowMeasurement): Promise<CaptureRecord> {
    const { request: r, config: c } = t;
    const located = this.#located(t);
    const video = r.paths.video;
    const size = c.videoSize;
    const probe = this.#seams.mediaProbe(located.ffprobe);
    const source = this.#seams.frameSource(located.ffmpeg);

    // PD8 pass 1 and PD9's stream facts and timestamps.
    let facts: StreamFacts | null = null;
    let factsError = '';
    try {
      facts = await probe.streamFacts(video);
    } catch (error) {
      factsError = messageOf(error);
    }
    let times: readonly number[];
    let frames: FrameSummary[];
    let unreadable: string | null = null;
    try {
      times = await probe.frameTimesMs(video);
      frames = await summariseFrames(source.frames(video, size), size);
    } catch (error) {
      unreadable = messageOf(error);
      times = [];
      frames = [];
    }
    const stream: TakeFacts['stream'] = unreadable !== null ? { ok: false, error: unreadable }
      : facts === null ? { ok: false, error: factsError } : { ok: true, facts };

    const range: SampleRange = { startSample: t.contentStart ?? 0, endSample: content.contentEndSample };
    const wav = await readWav(r.paths.wav);
    const audio: AudioFacts = {
      wav: wav.ok ? { ok: true, analysis: analyseWav(wav.wav, c, range, content.audibleIntervals) }
        : { ok: false, reason: wav.reason },
      expectedFrames: summary.frames,
      expectedSampleRate: this.#sampleRate(t),
      expectedChannels: this.#channels(t) === 'mono' ? 1 : 2,
    };
    const f: TakeFacts = {
      ...this.#facts(t, { range, content, frames, times, stream, audio }),
      window: { start: t.startInfo ?? NO_EDITOR, finish: finishInfo, editorClosed: false,
        startMeasurement: t.startMeasurement ?? NOT_MEASURED, finishMeasurement },
    };

    // PD8 pass 2, only with visible changes.
    let pass2: UiPass | string = { changes: [] };
    if (unreadable !== null) {
      pass2 = `output_unreadable (${unreadable})`;
    } else if (content.visibleChanges.length > 0) {
      try {
        pass2 = await measureUiChanges(f, () => source.frames(video, size));
      } catch (error) {
        pass2 = `output_unreadable (${messageOf(error)})`;
      }
    }

    const checks: CheckResult[] = [
      t.checks.get('preflight') ?? this.#notRun('preflight', f, 'preflight'),
      t.checks.get('start') ?? this.#notRun('start', f, 'start'),
      passed('recording', 'no failure detected while recording'),
      verifyStarted(f),
      unreadable === null ? verifySource(f) : this.#notRun('source', f, 'output_unreadable'),
      verifyAudio(f),
      verifyCompleted(f),
      verifyReadable(f),
      verifyDuration(f),
      verifyLatency(f),
      verifyNotClipped(f),
      verifyWindowKept(f),
      typeof pass2 === 'string' ? this.#notRun('ui_updates', f, pass2) : verifyUiUpdates(f, pass2),
    ];
    const runs = slateRuns(f);
    for (const [slateId, run] of [[1, runs.preRoll], [2, runs.postRoll]] as const) {
      const position = run?.hit.position;
      const hitSize = run?.hit.size;
      if (position !== undefined && hitSize !== undefined) {
        t.log.write((log) => {
          log.slatePosition(slateId, position, hitSize);
        });
      }
    }
    return this.#write(t, checks, range, f, mapMarkers(f, content.markers), recordAudio(f));
  }

  /** The take's facts; `measured` is null on a take that ended before finish verified it (nothing was read). */
  #facts(t: Take, measured: { readonly range: SampleRange; readonly content: TakeContent;
    readonly frames: readonly FrameSummary[]; readonly times: readonly number[]; readonly stream: TakeFacts['stream'];
    readonly audio: AudioFacts } | null): TakeFacts {
    const recorder: RecorderFacts = {
      startDelayMs: t.firstFrame?.startDelayMs ?? null,
      firstFrameAtMs: t.firstFrame?.atMs ?? null,
      quitAtMs: t.quit?.quitAtMs ?? null,
      exitAtMs: t.quit?.exitAtMs ?? null,
      exitCode: t.quit?.exitCode ?? null,
      progressEnded: t.quit?.progressEnded ?? false,
      killed: t.quit?.killed ?? false,
      frames: t.recording?.status().frames ?? 0,
      dropFrames: t.recording?.status().dropFrames ?? 0,
    };
    return {
      configuration: t.config,
      token: t.token,
      sampleRate: this.#sampleRate(t),
      content: measured?.range ?? { startSample: 0, endSample: 0 },
      audibleIntervals: measured?.content.audibleIntervals ?? [],
      ...(measured?.content.soundExpected === true ? { soundExpected: true } : {}),
      visibleChanges: measured?.content.visibleChanges ?? [],
      ...(measured?.content.measuring === undefined ? {} : { measuring: measured.content.measuring }),
      slates: { preRoll: t.slates.preRoll, postRoll: t.slates.postRoll },
      frames: measured?.frames ?? [],
      frameTimesMs: measured?.times ?? [],
      stream: measured?.stream ?? { ok: false, error: 'not probed' },
      recorder,
      hostOutcome: t.hostOutcome?.outcome ?? null,
      audio: measured?.audio ?? { wav: { ok: false, reason: 'not read' }, expectedFrames: 0,
        expectedSampleRate: this.#sampleRate(t), expectedChannels: this.#channels(t) === 'mono' ? 1 : 2 },
      window: { start: t.startInfo ?? NO_EDITOR, finish: null, editorClosed: false,
        startMeasurement: t.startMeasurement ?? NOT_MEASURED, finishMeasurement: null },
    };
  }

  /** A check that could not run: `pass: false`, no category, empty `measured`, its bar (plan 3.12). */
  #notRun(name: CheckName, f: TakeFacts, cause: string): CheckResult {
    let bar: Record<string, unknown> = {};
    switch (name) {
      case 'started': bar = verifyStarted(f).bar; break;
      case 'source': bar = verifySource(f).bar; break;
      case 'audio': bar = verifyAudio(f).bar; break;
      case 'readable': bar = verifyReadable(f).bar; break;
      case 'duration': bar = verifyDuration(f).bar; break;
      case 'latency': bar = verifyLatency(f).bar; break;
      case 'not_clipped': bar = verifyNotClipped(f).bar; break;
      case 'ui_updates': bar = verifyUiUpdates(f, { changes: [] }).bar; break;
      default: break;
    }
    return { name, pass: false, category: null, measured: {}, bar, message: `not run: ${cause}` };
  }

  /** Step 4: the file hashes, the record (FR-051, FR-053), the log's last lines, and the state. */
  async #write(t: Take, checks: readonly CheckResult[], content: SampleRange | null, f: TakeFacts,
    markers: CaptureRecord['markers'], audio: CaptureRecord['audio']): Promise<CaptureRecord> {
    const { request: r, config: c } = t;
    this.#logProgress(t);
    const failures = checks.flatMap((check) => (!check.pass && check.category !== null
      ? [{ check: check.name, category: check.category, message: check.message }] : []));
    const status = t.recording?.status() ?? { frames: 0, dropFrames: 0, dupFrames: 0, reports: 0 };
    const [video, wav] = [await fileFacts(r.paths.video), await fileFacts(r.paths.wav)];
    const record: CaptureRecord = {
      schemaVersion: 1,
      takeId: r.takeId,
      outcome: failures.length === 0 ? 'completed' : 'failed',
      category: failures[0]?.category ?? null,
      failures,
      warnings: t.warnings,
      configuration: c,
      bars: {
        maxDropRatio: FIXED_BARS.maxDropRatio,
        durationTolerance: FIXED_BARS.durationTolerance,
        residualMs: (FIXED_BARS.residualFramePeriods * 1000) / c.frameRate,
        rmsWindowMs: FIXED_BARS.rmsWindowMs,
        uniformTolerance: FIXED_BARS.uniformTolerance,
        changeTolerance: FIXED_BARS.changeTolerance,
        purity: FIXED_BARS.purity,
      },
      tools: t.tools,
      recorder: {
        args: t.recording !== null && t.region !== null ? recordedArgs(t.region, c.frameRate, r.paths.video) : [],
        startDelayMs: t.firstFrame?.startDelayMs ?? 0,
        exitCode: t.quit?.exitCode ?? null,
        killed: t.quit?.killed ?? false,
        progressEnded: t.quit?.progressEnded ?? false,
        frames: status.frames,
        dropFrames: status.dropFrames,
        dupFrames: status.dupFrames,
        reports: status.reports,
      },
      host: {
        pacing: t.effective?.pacing ?? r.process.pacing ?? HOST_DEFAULTS.pacing,
        sampleRate: this.#sampleRate(t),
        blockSize: this.#blockSize(t),
        channels: this.#channels(t),
        hostVersion: t.capabilities?.hostVersion ?? 'unknown',
        slateVersion: t.capabilities?.slate?.version ?? SLATE_FORMAT,
        sessionRecord: t.hostOutcome?.recordPath ?? null,
      },
      files: { video, wav, log: r.paths.log },
      content,
      slates: recordSlates(f),
      latency: content === null ? null : recordLatency(f),
      markers,
      checks: checks.map((check) => ({ name: check.name, pass: check.pass, category: check.category,
        message: check.message, measured: check.measured, bar: check.bar })),
      audio,
      notificationState: t.notificationState,
      outputIdx: t.region?.outputIdx ?? null,
    };
    try {
      const to: TakeState = record.outcome === 'completed' ? 'completed' : 'failed';
      if (t.state !== to) this.#setState(t, to);
      t.log.commit();
      t.log.write((log) => {
        log.stderrTail(t.recording?.stderrTail ?? '');
      });
      writeCaptureRecord(r.paths.record, record);
    } finally {
      this.#release(t);
    }
    return record;
  }

  /** The take is over: no host notification, timer or poll of it is left, and a new take may start. */
  #release(t: Take): void {
    t.unsubscribe?.();
    t.unsubscribe = null;
    this.#stopPoll(t);
    for (const timer of t.timers) this.#seams.clock.clearTimeout(timer);
    t.timers.clear();
    t.slateWaiters.clear();
    if (this.#take === t) this.#take = null;
  }

  // ---- Small helpers ---------------------------------------------------------------------------------------------------

  #newTake(request: TakeRequest, config: ResolvedConfiguration): Take {
    const ended = Promise.withResolvers<never>();
    ended.promise.catch(() => undefined); // awaited only through #guard
    return {
      request, host: request.host, config, token: this.#seams.token(),
      log: new PendingLog(request.paths.log, this.#seams.clock), state: 'idle', checks: new Map(), errors: [],
      failure: null, closed: false, warnings: [], notificationState: 'unknown',
      tools: { ffmpeg: { path: 'ffmpeg.exe', version: UNAVAILABLE }, ffprobe: { path: 'ffprobe.exe', version: UNAVAILABLE } },
      located: null, capabilities: null, effective: null, startInfo: null, startMeasurement: null, region: null,
      recording: null, firstFrame: null, quit: null, loopRequested: false, loopStopped: false,
      slates: { preRoll: null, postRoll: null }, uploaded: new Set(), drawn: new Map(), slateWaiters: new Map(),
      timers: new Set(), contentStart: null, hostOutcome: null, ended, inFlight: new Set(), cleanup: null,
      completion: null, unsubscribe: null, poll: null, polling: false, loggedReports: 0,
    };
  }

  #located(t: Take): { readonly ffmpeg: string; readonly ffprobe: string } {
    if (t.located === null) throw new Error('the take has no located tools: preflight did not pass');
    return t.located;
  }

  #sampleRate(t: Take): number {
    return t.effective?.sampleRate ?? t.request.process.sampleRate ?? HOST_DEFAULTS.sampleRate;
  }

  #blockSize(t: Take): number {
    return t.effective?.blockSize ?? t.request.process.blockSize ?? HOST_DEFAULTS.blockSize;
  }

  #channels(t: Take): 'stereo' | 'mono' {
    return t.effective?.channels ?? t.request.process.channels ?? HOST_DEFAULTS.channels;
  }

  /** Races `p` with the take's end, so a detected failure stops the sequence at its current await. */
  #guard<T>(t: Take, p: Promise<T>): Promise<T> {
    return Promise.race([p, t.ended.promise]);
  }

  /** `#guard` for a host or tool call: the cleanup waits for it before it panics and stops the loop. */
  #host<T>(t: Take, p: Promise<T>): Promise<T> {
    t.inFlight.add(p);
    const drop = (): void => {
      t.inFlight.delete(p);
    };
    p.then(drop, drop);
    return this.#guard(t, p);
  }

  #setState(t: Take, to: TakeState): void {
    const from = t.state;
    t.state = to;
    t.log.write((log) => {
      log.state(from, to);
    });
    this.#emit({ type: 'state', state: to, atMs: this.#seams.clock.now() });
  }

  #emit(event: CaptureEvent): void {
    for (const listener of this.#listeners) listener(event);
  }
}

export function createCaptureController(seams?: Partial<CaptureSeams>): CaptureController {
  return new Controller({ ...productionSeams, ...seams });
}
