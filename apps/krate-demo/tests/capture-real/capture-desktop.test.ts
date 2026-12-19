// Opt-in, lane C9 only, never a gate case: real takes of the real editor on the user's unlocked desktop with `ddagrab`
// (specs/krate-demo-phase9/tasks.md T050; plan.md section 7.3 row `capture-desktop.test.ts`, section 10 row C9,
// section 6 item 2; spec.md SC-011, SC-012, SC-016). Collected only by vitest.capture.config.ts and run only by
// specs/krate-demo-phase9/evidence/lane-c9-capture.mjs with KRATE_DEMO_CAPTURE_LANE=1 and the paths of lane B9's build
// tree; `requireCaptureLaneEnv` throws at collection otherwise (capture-lane-env.ts).
//
// The order (plan 7.3): first, per plugin, the size check (the editor at the take data's contentScale; `window.info`
// and the client size from `measureWindow`, each rounded down to even, must equal the plugin's `videoSize`, else
// `beforeAll` throws with the measured and configured sizes and no take runs); then SC-011's takes (`takesPerPlugin`
// per plugin, from specs/krate-demo-phase9/evidence/lane-c9-takes.json), each in its own host session opened with that
// plugin's `seeds`, with the independent audio-visual check (av-check.ts) on every fixture take; then SC-012's host-kill
// take and driver-kill take. Every host session adds one entry to `sessions.json` (SC-016 second clause): the take id,
// the session directory, whether its marker `.krate-demo-session` was present while the host ran, and the session
// record's seeds with their SHA-256 before and after.
//
// Output, under `<KRATE_DEMO_CAPTURE_OUT>/capture-desktop/` (lane-c9-takes.json `output`): `takes/<takeId>/` (video,
// WAV, capture record, take log, ffprobe JSON, av-check.json, the host's record and work folders), `size-checks.json`,
// `sessions.json`, `failure-takes.json`. A take log holds the FFmpeg offsets and the slate position (DS9): it stays
// there and is never committed. This file itself reads, stores and prints window sizes only, never a position, and
// sends no input: the only process actions are `taskkill /F` of the host (SC-012) and of the driver (FR-015).

import { spawn } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';
import { beforeAll, describe, expect, it } from 'vitest';

import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import type { StreamFacts } from '../../src/capture/seams.ts';
import type { CaptureRecord } from '../../src/capture/types.ts';
import { readWav } from '../../src/capture/wav.ts';
import { measureWindow } from '../../src/capture/win32-query.ts';
import { removeSessionDir } from '../../src/host/session-dir.ts';
import { msToSamples } from '../../src/host/transitions.ts';
import type { HostOutcome } from '../../src/host/types.ts';
import { audioStepSample, avDelta, videoChangeFrame } from './av-check.ts';
import type { AudioStep, AvDelta, VideoChange } from './av-check.ts';
import {
  lanePlugin,
  openLaneSession,
  readLaneTakes,
  requireCaptureLaneEnv,
  startLaneTake,
  type LanePlugin,
  type LaneSession,
  type StartedTake,
} from './capture-lane-env.ts';

if (process.platform !== 'win32') {
  throw new Error('capture-desktop.test.ts runs only on Windows (Krate Demo is a Windows application)');
}

const ENV = requireCaptureLaneEnv();
const TAKES = readLaneTakes();
const ROOT = path.join(ENV.outDir, 'capture-desktop');
/** Written when this file creates ROOT; a ROOT without it is never removed. */
const ROOT_MARKER = path.join(ROOT, '.krate-demo-c9-capture-desktop');
const DRIVER = fileURLToPath(new URL('./capture-lane-env.ts', import.meta.url));

/** SC-012: no FFmpeg may remain this long after the record (host kill) or the driver's kill. */
const ORPHAN_WINDOW_MS = 5000;
const POLL_MS = 250;
/** SC-012 host kill: the controller's host poll (`hostPollMs`, 500 ms by default) must notice within this. */
const HOST_FAILURE_WAIT_MS = 15_000;
/** The driver opens a host and starts a take before it reports `recording`. */
const DRIVER_RECORDING_MS = 120_000;
const SIZE_CHECK_TIMEOUT_MS = 180_000;
/** The FR-041 (b) stats period term (FFmpeg's default `-stats_period`, 500 ms, https://ffmpeg.org/ffmpeg.html). */
const STATS_PERIOD_MS = 500;
const MAX_DROP_RATIO = 0.001;

const env = (): NodeJS.ProcessEnv => ({ ...process.env });

function writeJson(file: string, value: unknown): void {
  fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
}

function even(n: number): number {
  return n - (n % 2);
}

// ---- sessions.json (SC-016 second clause) ---------------------------------------------------------------------------

interface SessionEntry {
  readonly takeId: string;
  readonly plugin: string;
  readonly sessionDir: string;
  readonly markerPresent: boolean;
  readonly sessionRecord: string | null;
  readonly outcome: string | null;
  /** null only for a killed driver's session of a plugin with seeds: no session record was written. */
  readonly seeds: readonly { readonly relativePath: string; readonly sha256Before: string; readonly sha256After: string }[]
    | null;
}

const sessions: SessionEntry[] = [];

function addSession(entry: SessionEntry): void {
  sessions.push(entry);
  writeJson(path.join(ROOT, 'sessions.json'), sessions);
}

/** Shuts the session down (a dead host's outcome is returned as is) and records its entry. */
async function closeSession(session: LaneSession, takeId: string, plugin: LanePlugin, markerPresent: boolean):
Promise<HostOutcome> {
  const outcome = await session.adapter.shutdown();
  addSession({ takeId, plugin: plugin.key, sessionDir: session.sessionDir, markerPresent,
    sessionRecord: outcome.recordPath, outcome: outcome.outcome, seeds: outcome.record.seeds });
  return outcome;
}

// ---- Processes ------------------------------------------------------------------------------------------------------

/** The image name of the process with `pid` (lower case), or null when none runs; a failed query throws. */
async function imageOf(pid: number): Promise<string | null> {
  const result = await productionSeams.runTool('tasklist', ['/FI', `PID eq ${String(pid)}`, '/FO', 'CSV', '/NH'],
    { env: env(), timeoutMs: 30_000 });
  if (result.status !== 0 || result.error !== undefined) {
    throw new Error(`tasklist failed (${result.error ?? `exit status ${String(result.status)}`}): ${result.stderr}`);
  }
  // CSV rows: "Image Name","PID","Session Name","Session#","Mem Usage"; no match prints an INFO line instead.
  for (const line of result.stdout.split(/\r?\n/)) {
    const m = /^"([^"]*)","(\d+)"/.exec(line);
    if (m?.[1] !== undefined && Number(m[2]) === pid) return m[1].toLowerCase();
  }
  return null;
}

async function taskkill(pid: number): Promise<void> {
  const result = await productionSeams.runTool('taskkill', ['/F', '/PID', String(pid)], { env: env(), timeoutMs: 30_000 });
  if (result.status !== 0) throw new Error(`taskkill /F /PID ${String(pid)} failed: ${result.error ?? result.stderr}`);
}

/** Polls until no process `image` runs under `pid`, at most `windowMs` from `since`; true when it was gone in time. */
async function goneWithin(pid: number, image: string, since: number, windowMs: number): Promise<boolean> {
  for (;;) {
    if ((await imageOf(pid)) !== image) return true;
    if (performance.now() - since > windowMs) return false;
    await sleep(POLL_MS);
  }
}

// ---- Setup: the output folder, the tools, the per-plugin size check ---------------------------------------------------

let tools: { ffmpeg: string; ffprobe: string } = { ffmpeg: '', ffprobe: '' };

function prepareRoot(): void {
  if (fs.existsSync(ROOT)) {
    if (!fs.existsSync(ROOT_MARKER)) {
      throw new Error(`${ROOT} exists and was not made by this file (no ${path.basename(ROOT_MARKER)}): remove it first`);
    }
    fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
  fs.mkdirSync(path.join(ROOT, 'takes'), { recursive: true });
  fs.writeFileSync(ROOT_MARKER, '');
}

interface SizeCheck {
  readonly plugin: string;
  readonly configured: { readonly width: number; readonly height: number };
  readonly contentScale: number;
  /** `window.info`'s size, rounded down to even. */
  readonly info: { readonly width: number; readonly height: number; readonly contentScale: number };
  /** The client size `measureWindow` read, rounded down to even; null when no single window had the title. */
  readonly client: { readonly width: number; readonly height: number } | null;
  readonly matches: number;
  readonly pass: boolean;
}

async function sizeCheck(plugin: LanePlugin): Promise<SizeCheck> {
  const takeId = `size-check-${plugin.key}`;
  const dir = path.join(ROOT, 'size-checks', plugin.key);
  fs.mkdirSync(dir, { recursive: true });
  const session = await openLaneSession(ENV, plugin, dir);
  let markerPresent = session.markerPresent();
  try {
    const title = `${plugin.editorTitlePrefix} ${takeId}`;
    const presentation = session.adapter.presentation;
    await presentation.openEditor(title);
    let info = await presentation.info();
    if (info.contentScale !== plugin.contentScale) {
      await presentation.setContentScale(plugin.contentScale);
      info = await presentation.info();
    }
    const m = await measureWindow(productionSeams.runTool, env(), title);
    markerPresent = markerPresent && session.markerPresent();
    const client = m.found && m.matches === 1 && m.client !== undefined
      ? { width: even(m.client.w), height: even(m.client.h) } : null;
    const infoSize = { width: even(info.width), height: even(info.height), contentScale: info.contentScale };
    const { width, height } = plugin.videoSize;
    return {
      plugin: plugin.key, configured: { width, height }, contentScale: plugin.contentScale, info: infoSize, client,
      matches: m.matches,
      pass: client !== null && infoSize.width === width && infoSize.height === height && client.width === width &&
        client.height === height && infoSize.contentScale === plugin.contentScale,
    };
  } finally {
    await closeSession(session, takeId, plugin, markerPresent);
  }
}

beforeAll(async () => {
  prepareRoot();
  const located = locateTools(env(), fs.existsSync);
  if ('missing' in located) throw new Error(located.missing);
  tools = located;
  const checks: SizeCheck[] = [];
  for (const plugin of TAKES.plugins) checks.push(await sizeCheck(plugin));
  writeJson(path.join(ROOT, 'size-checks.json'), checks);
  const failed = checks.filter((c) => !c.pass);
  if (failed.length > 0) {
    throw new Error(`size check failed, no take runs: ${failed.map((c) =>
      `${c.plugin}: configured ${String(c.configured.width)} x ${String(c.configured.height)} at scale ` +
      `${String(c.contentScale)}, window.info ${String(c.info.width)} x ${String(c.info.height)} at scale ` +
      `${String(c.info.contentScale)}, client ${c.client === null ? `none (${String(c.matches)} windows with the title)`
        : `${String(c.client.width)} x ${String(c.client.height)}`}`).join('; ')}`);
  }
}, SIZE_CHECK_TIMEOUT_MS);

// ---- SC-011's takes ----------------------------------------------------------------------------------------------------

/** The ffprobe facts of every SC-011 file, for the across-files check. */
const fileFacts: { readonly takeId: string; readonly plugin: LanePlugin; readonly facts: StreamFacts }[] = [];

function failureText(record: CaptureRecord): string {
  return `${String(record.category)}: ${record.failures.map((f) => `${f.check} ${f.category}: ${f.message}`).join('; ')}`;
}

/** The raw ffprobe JSON of the take (FR-044's command), kept for the lane's record. */
async function writeFfprobeJson(video: string, file: string): Promise<void> {
  const result = await productionSeams.runTool(tools.ffprobe, ['-v', 'error', '-show_streams', '-show_format',
    '-count_frames', '-of', 'json', video], { env: env(), timeoutMs: 120_000 });
  if (result.status !== 0) throw new Error(`ffprobe failed on ${video}: ${result.error ?? result.stderr}`);
  fs.writeFileSync(file, result.stdout);
}

interface AvCheckResult {
  readonly takeId: string;
  readonly stepSample: number;
  readonly sampleRate: number;
  readonly preRollOffsetMs: number;
  readonly threshold: number;
  readonly changeTolerance: number;
  readonly candidates: { readonly first: number; readonly last: number };
  readonly audio: AudioStep;
  readonly video: VideoChange;
  readonly delta: AvDelta | null;
}

/** SC-011's independent audio-visual check of one fixture take (av-check.ts). */
async function avCheck(plugin: LanePlugin, take: StartedTake, record: CaptureRecord, timesMs: readonly number[]):
Promise<AvCheckResult> {
  const step = plugin.avStep;
  if (step === null) throw new Error(`${plugin.key} has no avStep`);
  const rate = take.started.sampleRate;
  const at = (ms: number): number => take.started.contentStartSample + msToSamples(ms, rate);
  const read = await readWav(take.paths.wav);
  if (!read.ok) throw new Error(`the take's WAV is unreadable: ${read.reason}`);
  const audio = audioStepSample(read.wav, {
    before: { startSample: at(step.before.fromMs), endSample: at(step.before.toMs) },
    after: { startSample: at(step.after.fromMs), endSample: at(step.after.toMs) },
  });

  const preRollOffsetMs = record.latency?.preRollOffsetMs;
  if (preRollOffsetMs === undefined) throw new Error('the record has no pre-roll offset');
  const threshold = record.checks.find((c) => c.name === 'ui_updates')?.measured.threshold;
  if (typeof threshold !== 'number') throw new Error('the record\'s ui_updates check has no numeric threshold');
  const stepSample = at(step.atMs);
  const expectedMs = (stepSample * 1000) / rate + preRollOffsetMs;
  let first = timesMs.findIndex((t) => t >= expectedMs - TAKES.searchLeadMs);
  if (first < 1) first = 1;
  let last = timesMs.length - 1;
  while (last > first && (timesMs[last] ?? 0) > expectedMs + record.configuration.uiResponseMs) last -= 1;
  const video = await videoChangeFrame(
    productionSeams.frameSource(tools.ffmpeg).frames(take.paths.video, record.configuration.videoSize), timesMs,
    { size: record.configuration.videoSize, firstCandidate: first, lastCandidate: last, threshold,
      changeTolerance: record.bars.changeTolerance });
  const delta = audio.ok && video.ok
    ? avDelta({ audioSample: audio.sample, sampleRate: rate, videoMs: video.videoMs, preRollOffsetMs,
      frameRate: record.configuration.frameRate })
    : null;
  return { takeId: record.takeId, stepSample, sampleRate: rate, preRollOffsetMs, threshold,
    changeTolerance: record.bars.changeTolerance, candidates: { first, last }, audio, video, delta };
}

describe('capture-desktop (lane C9): real takes of the real editor', () => {
  for (const plugin of TAKES.plugins) {
    for (let n = 1; n <= TAKES.takesPerPlugin; n += 1) {
      const takeId = `c9-${plugin.key}-${String(n)}`;

      it(`SC-011: ${takeId}`, async () => {
        const takeDir = path.join(ROOT, 'takes', takeId);
        fs.mkdirSync(takeDir, { recursive: true });
        const session = await openLaneSession(ENV, plugin, takeDir);
        let markerPresent = session.markerPresent();
        let take: StartedTake;
        let record: CaptureRecord;
        let outcome: HostOutcome;
        try {
          take = await startLaneTake(TAKES, plugin, session, takeId, takeDir);
          record = await take.controller.finish(take.content);
          markerPresent = markerPresent && session.markerPresent();
        } finally {
          outcome = await closeSession(session, takeId, plugin, markerPresent);
        }

        // SC-016 second clause and plan section 6 item 2: the redirected directory, and no seed rewritten.
        expect(markerPresent).toBe(true);
        expect(outcome.outcome).toBe('stopped');
        for (const seed of outcome.record.seeds) expect(seed.sha256After, seed.relativePath).toBe(seed.sha256Before);

        // SC-011's bars, every take.
        expect(record.outcome, failureText(record)).toBe('completed');
        expect(record.checks.length).toBeGreaterThan(0);
        for (const check of record.checks) expect(check.pass, `${check.name}: ${check.message}`).toBe(true);

        const probe = productionSeams.mediaProbe(tools.ffprobe);
        const facts = await probe.streamFacts(take.paths.video);
        const times = await probe.frameTimesMs(take.paths.video);
        await writeFfprobeJson(take.paths.video, path.join(takeDir, 'ffprobe.json'));
        fileFacts.push({ takeId, plugin, facts });
        const c = record.configuration;
        expect(facts.width).toBe(plugin.videoSize.width);
        expect(facts.height).toBe(plugin.videoSize.height);
        expect(facts.avgFrameRate).toBe(`${String(TAKES.frameRate)}/1`);

        // FR-041 (b): the pre-roll slate's first frame in the first frames.
        const preRoll = record.slates.preRoll;
        expect(preRoll?.firstFrameMs).toBeTypeOf('number');
        expect((preRoll?.firstFrameMs ?? Infinity) - (times[0] ?? 0))
          .toBeLessThanOrEqual(c.slateLeadMs + STATS_PERIOD_MS + c.slateMarginMs);

        const r = record.recorder;
        expect(r.dropFrames / (r.frames + r.dropFrames)).toBeLessThanOrEqual(MAX_DROP_RATIO);
        expect(record.audio).not.toBeNull();
        for (const peak of record.audio?.peak ?? []) expect(peak).toBeLessThan(1);

        // FR-048: every visible change seen.
        const ui = record.checks.find((ch) => ch.name === 'ui_updates');
        expect(ui?.measured.missed).toBe(0);
        expect(ui?.measured.seen).toBe(plugin.content.visibleChanges.length);

        // FR-036: |residual| ≤ one frame period.
        expect(record.latency).not.toBeNull();
        expect(Math.abs(record.latency?.residualMs ?? Infinity)).toBeLessThanOrEqual(1000 / c.frameRate);

        if (plugin.avStep !== null) {
          const result = await avCheck(plugin, take, record, times);
          writeJson(path.join(takeDir, 'av-check.json'), result);
          if (!result.audio.ok) throw new Error(`AV check, audio: ${result.audio.reason}`);
          if (!result.video.ok) throw new Error(`AV check, video: ${result.video.reason}`);
          expect(result.delta?.pass, `Δ ${String(result.delta?.deltaMs)} ms outside [${String(result.delta?.lowerMs)}, ` +
            `${String(result.delta?.upperMs)}]`).toBe(true);
        }
      });
    }
  }

  it('SC-011: across the files, ffprobe reports one codec and pixel format, and each file its configured size and rate',
    () => {
      expect(fileFacts).toHaveLength(TAKES.plugins.length * TAKES.takesPerPlugin);
      expect(new Set(fileFacts.map((f) => f.facts.codecName))).toEqual(new Set(['h264']));
      expect(new Set(fileFacts.map((f) => f.facts.pixFmt))).toEqual(new Set(['yuv444p']));
      for (const { takeId, plugin, facts } of fileFacts) {
        expect({ takeId, width: facts.width, height: facts.height, rate: facts.avgFrameRate })
          .toEqual({ takeId, ...plugin.videoSize, rate: `${String(TAKES.frameRate)}/1` });
      }
    });

  // ---- SC-012 ---------------------------------------------------------------------------------------------------------

  const failureResults: Record<string, unknown>[] = [];
  const addFailureResult = (result: Record<string, unknown>): void => {
    failureResults.push(result);
    writeJson(path.join(ROOT, 'failure-takes.json'), failureResults);
  };

  for (const f of TAKES.failureTakes.filter((t) => t.kind === 'host_kill')) {
    it(`SC-012: ${f.takeId}, the host killed during the content`, async () => {
      const plugin = lanePlugin(TAKES, f.plugin);
      const takeDir = path.join(ROOT, 'takes', f.takeId);
      fs.mkdirSync(takeDir, { recursive: true });
      const session = await openLaneSession(ENV, plugin, takeDir);
      let markerPresent = session.markerPresent();
      let take: StartedTake;
      let record: CaptureRecord;
      let recordAt: number;
      let ffmpegPid: number | undefined;
      const hostPid = session.hostPid();
      try {
        take = await startLaneTake(TAKES, plugin, session, f.takeId, takeDir);
        ffmpegPid = take.ffmpegPid();
        markerPresent = markerPresent && session.markerPresent();
        if (hostPid === undefined || ffmpegPid === undefined) throw new Error('the host or FFmpeg has no PID');
        // Wait until the loop is killAfterMs into the content (the loop sample rule of plan 3.12 start step 10).
        const stats = await session.adapter.stats();
        const loop = stats.lastBlock === null ? 0 : Number(stats.lastBlock.projectTimeSamples) + TAKES.process.blockSize;
        const killSample = take.started.contentStartSample + msToSamples(f.killAfterMs, take.started.sampleRate);
        await sleep(Math.max(0, ((killSample - loop) * 1000) / take.started.sampleRate));
        expect(await imageOf(ffmpegPid)).toBe('ffmpeg.exe');
        await taskkill(hostPid);
        const since = performance.now();
        while (take.controller.status().state !== 'failed' && performance.now() - since < HOST_FAILURE_WAIT_MS) {
          await sleep(POLL_MS);
        }
        record = await take.controller.finish(take.content);
        recordAt = performance.now();
      } finally {
        await closeSession(session, f.takeId, plugin, markerPresent);
      }
      const ffmpegGone = await goneWithin(ffmpegPid, 'ffmpeg.exe', recordAt, ORPHAN_WINDOW_MS);
      if (!ffmpegGone) await taskkill(ffmpegPid);
      const sessionRecord = record.host.sessionRecord;
      addFailureResult({ takeId: f.takeId, kind: f.kind, outcome: record.outcome, category: record.category,
        hostPid, ffmpegPid, ffmpegGoneWithinMs: ffmpegGone ? ORPHAN_WINDOW_MS : null,
        takeLogExists: fs.existsSync(record.files.log), sessionRecordExists: sessionRecord !== null &&
          fs.existsSync(sessionRecord), videoKept: fs.existsSync(take.paths.video), wavKept: fs.existsSync(take.paths.wav) });

      expect(markerPresent).toBe(true);
      expect(record.outcome).toBe('failed');
      expect(record.category, failureText(record)).toBe('host_failed');
      expect(fs.existsSync(record.files.log)).toBe(true);
      expect(sessionRecord).not.toBeNull();
      expect(fs.existsSync(sessionRecord ?? '')).toBe(true);
      expect(ffmpegGone, `ffmpeg.exe PID ${String(ffmpegPid)} still runs ${String(ORPHAN_WINDOW_MS)} ms after the record`)
        .toBe(true);
      expect(fs.existsSync(take.paths.video)).toBe(true);
      expect(fs.existsSync(take.paths.wav)).toBe(true);
    });
  }

  for (const f of TAKES.failureTakes.filter((t) => t.kind === 'driver_kill')) {
    it(`SC-012: ${f.takeId}, the Node driver hard-killed mid-recording`, async () => {
      const plugin = lanePlugin(TAKES, f.plugin);
      const takeDir = path.join(ROOT, 'takes', f.takeId);
      fs.mkdirSync(takeDir, { recursive: true });
      // Not detached, as the orchestrator itself runs; the driver inherits the lane's variables.
      const driver = spawn(process.execPath, [DRIVER, '--driver', JSON.stringify({ takeId: f.takeId, takeDir,
        plugin: plugin.key })], { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });
      const driverPid = driver.pid;
      let out = '';
      let err = '';
      driver.stderr.setEncoding('utf8');
      driver.stderr.on('data', (text: string) => {
        err = (err + text).slice(-16_384);
      });
      const driverExited = new Promise<void>((resolve) => {
        driver.once('exit', () => {
          resolve();
        });
      });
      const field = (name: string): string | undefined => new RegExp(`^${name} (.+)$`, 'm').exec(out)?.[1]?.trim();
      let ffmpegPid: number | null = null;
      let hostPid: number | null = null;
      let ffmpegGone = false;
      let hostGone = false;
      try {
        expect(driverPid).toBeTypeOf('number');
        await new Promise<void>((resolve, reject) => {
          const timer = setTimeout(() => {
            reject(new Error(`no "recording" line within ${String(DRIVER_RECORDING_MS)} ms; stderr: ${err}`));
          }, DRIVER_RECORDING_MS);
          driver.stdout.setEncoding('utf8');
          driver.stdout.on('data', (text: string) => {
            out += text;
            if (/^recording$/m.test(out)) {
              clearTimeout(timer);
              resolve();
            }
          });
          void driverExited.then(() => {
            clearTimeout(timer);
            reject(new Error(`the driver exited before it recorded; stderr: ${err}`));
          });
        });
        ffmpegPid = Number(field('ffmpeg-pid'));
        hostPid = Number(field('host-pid'));
        expect(Number.isInteger(ffmpegPid) && Number.isInteger(hostPid)).toBe(true);
        // Non-vacuity: the PIDs the driver printed are a live FFmpeg and a live host before the kill.
        expect(await imageOf(ffmpegPid)).toBe('ffmpeg.exe');
        const hostImage = path.basename(ENV.hostExe).toLowerCase();
        expect(await imageOf(hostPid)).toBe(hostImage);

        await sleep(f.killAfterMs);
        await taskkill(driverPid ?? 0);
        await driverExited;
        const killedAt = performance.now();
        ffmpegGone = await goneWithin(ffmpegPid, 'ffmpeg.exe', killedAt, ORPHAN_WINDOW_MS);
        hostGone = await goneWithin(hostPid, hostImage, killedAt, ORPHAN_WINDOW_MS);
        // A red here is FR-015's failure (FFmpeg outside libuv's job object): a finding for the user.
        expect(ffmpegGone, `ffmpeg.exe PID ${String(ffmpegPid)} still runs ${String(ORPHAN_WINDOW_MS)} ms after the ` +
          'driver\'s kill').toBe(true);
      } finally {
        // Never leave a process behind, whatever the verdict.
        if (driver.exitCode === null && driver.signalCode === null) driver.kill();
        if (ffmpegPid !== null && Number.isInteger(ffmpegPid) && (await imageOf(ffmpegPid)) === 'ffmpeg.exe') {
          await taskkill(ffmpegPid);
        }
        const hostImage = path.basename(ENV.hostExe).toLowerCase();
        if (hostPid !== null && Number.isInteger(hostPid) && (await imageOf(hostPid)) === hostImage) {
          await taskkill(hostPid);
        }
        const sessionDir = field('session-dir');
        if (sessionDir !== undefined) {
          addSession({ takeId: f.takeId, plugin: plugin.key, sessionDir,
            markerPresent: field('marker-present') === 'true', sessionRecord: null, outcome: null,
            seeds: plugin.seeds.length === 0 ? [] : null });
          // The killed driver's adapter could not remove its session directory; removeSessionDir refuses any
          // directory not named krate-demo-session-* (src/host/session-dir.ts:101-104).
          if (fs.existsSync(sessionDir)) removeSessionDir(sessionDir);
        }
        addFailureResult({ takeId: f.takeId, kind: f.kind, driverPid, ffmpegPid, hostPid,
          ffmpegGoneWithinMs: ffmpegGone ? ORPHAN_WINDOW_MS : null, hostGoneWithinMs: hostGone ? ORPHAN_WINDOW_MS : null,
          videoKept: fs.existsSync(path.join(takeDir, 'video.mkv')) });
      }
      expect(field('marker-present')).toBe('true');
    });
  }
});

