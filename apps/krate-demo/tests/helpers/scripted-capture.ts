// The engine tests' capture fake (specs/krate-demo-phase10/plan.md section 7.1 row `scripted-capture.ts`; tasks.md
// T019): a `CaptureController` whose takes end as a script says, one script entry per `start` call. It drives the host
// loop through `take.host` as the real controller does (`process.configure` and `process.start` in `start`,
// src/capture/controller.ts `#startSteps`; `schedule.clear`, `transport.panic` and then `process.stop` in `finish` and
// when a failure ends a take whose loop runs, without the clear when an abort does, `#cleanup`), writes a stub video and
// WAV at `take.paths`, and writes every record it returns at
// `take.paths.record` through `writeCaptureRecord`, so each one passes the capture-record schema. Records are built on
// the Phase 9 valid fixtures (contracts/capture/fixtures/valid/) with the take's id, outcome, category, failures,
// checks, files, content, markers and the preflight warnings set. No recorder, no tool and no window is involved.
// A content's `measuring` (specs/krate-demo-phase23/plan.md section 3.6) is in `calls` only, as no record holds it.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';

import { CaptureRefusal, CaptureTakeFailed } from '../../src/capture/errors.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { writeCaptureRecord } from '../../src/capture/record.ts';
import type { CaptureEvent, CaptureRecord, CaptureStatus, CheckName, FailureCategory, PreflightResult, RecordCheck,
  RecordFile, TakeContent, TakeRequest, TakeStarted, TakeState } from '../../src/capture/types.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { FakeVideo } from './fake-presentation.ts';

/** How one take (one `start` call) goes. */
export interface AttemptScript {
  /**
   * The take fails: `start` rejects `CaptureTakeFailed`, or `finish` resolves a failed record (default: completed).
   * `recording`: the take ends by itself `afterMs` (default 1000) after `start` resolved, as the real controller's
   * `#fail` does: the state is `failed`, the loop stopped, nothing thrown; `finish` or `abort` returns the record. With
   * `afterMs: 'editor.closed'` it ends in the turn of that notification, as the real controller's `#onHostEvent` ends it.
   */
  readonly fail?: { readonly at: 'start' | 'recording' | 'finish'; readonly category: FailureCategory;
    readonly afterMs?: number | 'editor.closed' };
  /** `start` settles no earlier than this many clock milliseconds after the call (default 0). */
  readonly startDelayMs?: number;
  /** Runs inside `start`, just before it resolves (or rejects with a scripted start failure). */
  readonly onStart?: (take: TakeRequest) => void | Promise<void>;
  /** Runs inside `finish`, after the record is written and before `finish` resolves. */
  readonly onFinish?: (record: CaptureRecord) => void | Promise<void>;
  /**
   * Writes the take's WAV instead of the stub text; the file facts are taken from what it wrote. Not called for a take
   * without a content range (aborted, or failed before `finish`).
   */
  readonly writeWav?: (file: string, take: { readonly sampleRate: number; readonly contentStartSample: number;
    readonly contentEndSample: number }) => void;
}

export interface CaptureScript {
  /** One entry per `start` call, in order; a call past the end is a completed take. */
  readonly attempts?: readonly AttemptScript[];
  /** What `preflight` returns (default: ok, every tool found). */
  readonly preflight?: PreflightResult;
  /** The default preflight carries the `notifications_not_suppressed` warning, and so does every record. */
  readonly notificationsNotSuppressed?: boolean;
}

/** One call on the fake, in call order, with the clock time it was made. */
export type ScriptedCall =
  | { readonly method: 'preflight'; readonly atMs: number; readonly env: NodeJS.ProcessEnv }
  | { readonly method: 'start'; readonly atMs: number; readonly take: TakeRequest }
  | { readonly method: 'finish'; readonly atMs: number; readonly content: TakeContent }
  | { readonly method: 'abort'; readonly atMs: number; readonly reason: string };

export interface ScriptedCapture extends CaptureController {
  readonly calls: readonly ScriptedCall[];
  /** Every record returned or carried by a rejection, in order. */
  readonly records: readonly CaptureRecord[];
}

function template(name: string): CaptureRecord {
  const url = new URL(`../../contracts/capture/fixtures/valid/${name}.json`, import.meta.url);
  return JSON.parse(fs.readFileSync(url, 'utf8')) as CaptureRecord;
}

const COMPLETED = template('completed');
const NOT_STARTED = template('failed-before-start');

/** What every record of the fake says of its video: the rate of its frames and their offset from the samples. */
export const SCRIPTED_VIDEO: FakeVideo = {
  frameRate: COMPLETED.configuration.frameRate, offsetMs: COMPLETED.latency?.preRollOffsetMs ?? 0,
};

/** Content starts this long after the loop: the default pre-roll lead, hold and settle (500 ms each, FR-021). */
const CONTENT_LEAD_MS = 1500;

const NOTIFICATIONS_WARNING = {
  name: 'notifications_not_suppressed',
  message: 'notifications are not suppressed (QUNS_ACCEPTS_NOTIFICATIONS): a toast may appear in the recording',
} as const;

function checkOf(base: CaptureRecord, name: CheckName): RecordCheck {
  const found = base.checks.find((c) => c.name === name);
  if (found === undefined) throw new Error(`scripted-capture: the template lists no check ${name}`);
  return found;
}

/** The checks of a take that failed at `at`: the earlier ones passed, `at` failed, the later ones not run. */
function failedChecks(at: CheckName, category: FailureCategory, message: string): RecordCheck[] {
  const order = COMPLETED.checks.map((c) => c.name);
  const index = order.indexOf(at);
  return order.map((name, i): RecordCheck => {
    if (i < index) return checkOf(COMPLETED, name);
    if (i === index) return { name, pass: false, category, message, measured: {}, bar: {} };
    return { ...checkOf(NOT_STARTED, name), message: `not run: ${category}` };
  });
}

/** The facts of `file` as it is on disk. */
function factsOf(file: string): RecordFile {
  const data = fs.readFileSync(file);
  return { path: file, bytes: data.length, sha256: createHash('sha256').update(data).digest('hex') };
}

function fileFacts(file: string, bytes: string): RecordFile {
  fs.writeFileSync(file, bytes);
  return factsOf(file);
}

interface Take {
  readonly request: TakeRequest;
  readonly script: AttemptScript;
  state: TakeState;
  loopRunning: boolean;
  sampleRate: number;
  contentStart: number | null;
  /** Set when the take ended; `finish` and `abort` after it return this. */
  completion: Promise<CaptureRecord> | null;
  /** Set when the take ended by itself mid-recording: the loop stop it started. */
  ownEnd: Promise<void> | null;
  /** Wakes a `start` waiting out `startDelayMs` when an abort ends the take. */
  wake: (() => void) | null;
}

export function scriptedCapture(script: CaptureScript, options: { readonly clock: Clock }): ScriptedCapture {
  const { clock } = options;
  const calls: ScriptedCall[] = [];
  const records: CaptureRecord[] = [];
  const listeners = new Set<(event: CaptureEvent) => void>();
  let current: Take | null = null;
  let last: Take | null = null;
  let attempts = 0;

  const preflightResult: PreflightResult = script.preflight ?? {
    ok: true, ffmpeg: COMPLETED.tools.ffmpeg.path, ffprobe: COMPLETED.tools.ffprobe.path,
    ffmpegVersion: COMPLETED.tools.ffmpeg.version, ffprobeVersion: COMPLETED.tools.ffprobe.version,
    notificationState: script.notificationsNotSuppressed === true ? 'QUNS_ACCEPTS_NOTIFICATIONS' : 'QUNS_QUIET_TIME',
    warnings: script.notificationsNotSuppressed === true ? [NOTIFICATIONS_WARNING] : [],
  };

  const setState = (t: Take, state: TakeState): void => {
    t.state = state;
    const event: CaptureEvent = { type: 'state', state, atMs: clock.now() };
    for (const listener of listeners) listener(event);
    fs.appendFileSync(t.request.paths.log, `${JSON.stringify({ t: event.atMs, type: 'state', to: state })}\n`, 'utf8');
  };

  /** Stops a running loop: `schedule.clear` (not on an abort) and `transport.panic` in one turn, then `process.stop`. */
  const stopLoop = async (t: Take, aborted = false): Promise<void> => {
    if (!t.loopRunning) return;
    t.loopRunning = false;
    await Promise.all([...(aborted ? [] : [t.request.host.clearSchedule()]), t.request.host.panic()]);
    await t.request.host.stop();
  };

  /** Writes the record, ends the take, and returns the record. */
  const end = (t: Take, content: TakeContent | null, failed: { at: CheckName; category: FailureCategory;
    message: string } | null, withMedia: boolean): CaptureRecord => {
    const r = t.request;
    const base = failed === null || withMedia ? COMPLETED : NOT_STARTED;
    const start = t.contentStart;
    const wavFacts = (): RecordFile => {
      const { writeWav } = t.script;
      if (writeWav === undefined || content === null || start === null) {
        return fileFacts(r.paths.wav, `scripted capture audio ${r.takeId}\n`);
      }
      writeWav(r.paths.wav, { sampleRate: t.sampleRate, contentStartSample: start,
        contentEndSample: content.contentEndSample });
      return factsOf(r.paths.wav);
    };
    const files = withMedia
      ? { video: fileFacts(r.paths.video, `scripted capture video ${r.takeId}\n`), wav: wavFacts(), log: r.paths.log }
      : { video: null, wav: null, log: r.paths.log };
    const record: CaptureRecord = {
      ...base,
      takeId: r.takeId,
      outcome: failed === null ? 'completed' : 'failed',
      category: failed?.category ?? null,
      failures: failed === null ? [] : [{ check: failed.at, category: failed.category, message: failed.message }],
      warnings: preflightResult.ok ? preflightResult.warnings : [],
      notificationState: preflightResult.ok ? preflightResult.notificationState : 'unknown',
      files,
      content: content === null || start === null ? null
        : { startSample: start, endSample: content.contentEndSample },
      markers: content === null ? [] : content.markers.map((m) => {
        const videoMs = (m.sample * 1000) / t.sampleRate;
        return { path: m.path, marker: m.marker, sample: m.sample, videoMs,
          frameIndex: Math.floor((videoMs * base.configuration.frameRate) / 1000) };
      }),
      checks: failed === null ? COMPLETED.checks : failedChecks(failed.at, failed.category, failed.message),
    };
    writeCaptureRecord(r.paths.record, record);
    records.push(record);
    setState(t, failed === null ? 'completed' : 'failed');
    if (current === t) current = null;
    return record;
  };

  /** An abort ended the take while `start` awaited a host call or its delay: `start` rejects with that record. */
  const throwIfAborted = async (t: Take): Promise<void> => {
    const ended = t.completion;
    if (ended !== null) throw new CaptureTakeFailed(await ended);
  };

  const startTake = async (t: Take, dueMs: number): Promise<TakeStarted> => {
    const r = t.request;
    const fail = t.script.fail;
    if (fail?.at === 'start') {
      await t.script.onStart?.(r);
      const at: CheckName = fail.category === 'recorder_unavailable' ? 'preflight' : 'start';
      const record = end(t, null, { at, category: fail.category, message: `scripted start failure: ${fail.category}` },
        false);
      t.completion = Promise.resolve(record);
      throw new CaptureTakeFailed(record);
    }
    const effective = await r.host.configure(r.process);
    await throwIfAborted(t);
    if (effective.sampleRate === undefined || effective.blockSize === undefined) {
      throw new Error('scripted-capture: process.configure answered without sampleRate or blockSize');
    }
    t.sampleRate = effective.sampleRate;
    t.loopRunning = true;
    await r.host.start(r.paths.wav);
    await throwIfAborted(t);
    const waitMs = dueMs - clock.now();
    if (waitMs > 0) {
      await new Promise<void>((resolve) => {
        const timer = clock.setTimeout(resolve, waitMs);
        t.wake = () => {
          clock.clearTimeout(timer);
          resolve();
        };
      });
      t.wake = null;
    }
    await throwIfAborted(t);
    const stats = await r.host.stats();
    await throwIfAborted(t);
    const loop = stats.lastBlock === null ? 0 : Number(stats.lastBlock.projectTimeSamples) + effective.blockSize;
    t.contentStart = loop + Math.round((CONTENT_LEAD_MS * t.sampleRate) / 1000);
    setState(t, 'recording');
    await t.script.onStart?.(r);
    if (fail?.at === 'recording') {
      const endsItself = (): void => {
        if (t.completion !== null || t.state !== 'recording') return;
        t.ownEnd = stopLoop(t);
        setState(t, 'failed');
      };
      if (fail.afterMs === 'editor.closed') {
        r.host.onEvent((event) => {
          if (event.method === 'editor.closed') endsItself();
        });
      } else {
        clock.setTimeout(endsItself, fail.afterMs ?? 1000);
      }
    }
    return { takeId: r.takeId, contentStartSample: t.contentStart, sampleRate: t.sampleRate,
      blockSize: effective.blockSize };
  };

  const finishTake = async (t: Take, content: TakeContent): Promise<CaptureRecord> => {
    setState(t, 'finishing');
    await stopLoop(t);
    const fail = t.script.fail;
    const record = end(t, content, fail === undefined ? null
      : { at: 'recording', category: fail.category, message: `scripted finish failure: ${fail.category}` }, true);
    await t.script.onFinish?.(record);
    return record;
  };

  const abortTake = async (t: Take, reason: string): Promise<CaptureRecord> => {
    const at: CheckName = t.state === 'starting' ? 'start' : 'recording';
    const hadLoop = t.loopRunning;
    await stopLoop(t, true);
    return end(t, null, { at, category: 'aborted', message: `aborted: ${reason}` }, at === 'recording' && hadLoop);
  };

  /** The record of a take that ended by itself (`fail.at: 'recording'`), whoever asks for it. */
  const ownEndRecord = async (t: Take, ended: Promise<void>): Promise<CaptureRecord> => {
    await ended;
    const category = t.script.fail?.category ?? 'recorder_exited';
    return end(t, null, { at: 'recording', category, message: `scripted recording failure: ${category}` }, false);
  };

  const status = (): CaptureStatus => ({ state: (current ?? last)?.state ?? 'idle', frames: 0, dropFrames: 0,
    dupFrames: 0, errors: [] });

  return {
    component: 'capture',
    calls,
    records,
    preflight(env) {
      calls.push({ method: 'preflight', atMs: clock.now(), env });
      return Promise.resolve(preflightResult);
    },
    async start(take) {
      calls.push({ method: 'start', atMs: clock.now(), take });
      if (current !== null) {
        throw new CaptureRefusal('take_in_progress', `take ${current.request.takeId} is in progress (state ` +
          `${current.state}); one take at a time`, { takeId: current.request.takeId });
      }
      const t: Take = { request: take, script: script.attempts?.[attempts] ?? {}, state: 'idle', loopRunning: false,
        sampleRate: 0, contentStart: null, completion: null, ownEnd: null, wake: null };
      attempts += 1;
      current = t;
      last = t;
      setState(t, 'starting');
      return startTake(t, clock.now() + (t.script.startDelayMs ?? 0));
    },
    async finish(content) {
      calls.push({ method: 'finish', atMs: clock.now(), content });
      const t = current;
      if (t === null) throw new CaptureRefusal('no_take', 'no take is in progress');
      if (t.completion !== null) return t.completion;
      if (t.ownEnd !== null) {
        t.completion = ownEndRecord(t, t.ownEnd);
        return t.completion;
      }
      if (t.state !== 'recording') {
        throw new CaptureRefusal('take_in_progress', `take ${t.request.takeId} has not started (state ${t.state}): ` +
          'finish follows the resolution of start', { takeId: t.request.takeId });
      }
      t.completion = finishTake(t, content);
      return t.completion;
    },
    async abort(reason) {
      calls.push({ method: 'abort', atMs: clock.now(), reason });
      const t = current;
      if (t === null) throw new CaptureRefusal('no_take', `no take is in progress: abort (${reason}) has nothing to end`);
      if (t.completion !== null) return t.completion;
      t.completion = t.ownEnd === null ? abortTake(t, reason) : ownEndRecord(t, t.ownEnd);
      t.wake?.();
      return t.completion;
    },
    status,
    onEvent(listener) {
      listeners.add(listener);
      return () => {
        listeners.delete(listener);
      };
    },
  };
}
