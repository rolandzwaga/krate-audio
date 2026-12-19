// Opt-in, never a gate case: the real FFmpeg without a desktop (specs/krate-demo-phase9/tasks.md T041; plan.md
// section 7.3 row `capture-ffmpeg.test.ts`, amendment A-8; SC-010, SC-021, risks R4 and R6). Collected only by
// vitest.capture.config.ts (`npm run test:capture`); vitest.config.ts includes tests/unit/** alone.
//
// SC-010: slate frames from `renderSlateBgra` are piped as rawvideo to an FFmpeg launched through the production
// `RecorderLauncher` (`productionSeams.launchRecorder`, so `recorderSpawnOptions` is the one used) and encoded by the
// production `encoderArgs`, then read back with the production `MediaProbe` and `FrameSource`. SC-021: a Node driver
// (recorder-driver.ts) records `testsrc2` through the production launcher and `FfmpegRecording`; the case hard-kills the
// driver with `taskkill /F` (a process kill, not input) and requires FFmpeg gone within 5 s (FR-015 (3)).
//
// Nothing records the desktop, opens a window or touches the user's setup: every file lies in one directory under
// os.tmpdir(), removed after; process.env is read, never written.

import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';

import { checkRecorder, encoderArgs, locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import { createProgressParser } from '../../src/capture/progress.ts';
import type { ProgressReport } from '../../src/capture/progress.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import { findSlate, renderSlateBgra } from '../../src/capture/slate.ts';

if (process.platform !== 'win32') {
  throw new Error('capture-ffmpeg.test.ts runs only on Windows (Krate Demo is a Windows application)');
}

const DRIVER = fileURLToPath(new URL('./recorder-driver.ts', import.meta.url));
const FRAME_RATE = 60;
/** Frames per SC-010 encode: every fourth one is a plain grey frame, the rest slates with distinct tokens. */
const FRAME_COUNT = 24;
/** A grey well below PD2's white threshold (126) and above black: no slate. */
const GREY = 90;
/** SC-021: FFmpeg must be gone within this long of the driver's kill. */
const ORPHAN_WINDOW_MS = 5000;
const POLL_MS = 250;
const DRIVER_FIRST_REPORT_MS = 30_000;

const env = (): NodeJS.ProcessEnv => ({ ...process.env });

let tempDir = '';
let tools: { ffmpeg: string; ffprobe: string } = { ffmpeg: '', ffprobe: '' };

beforeAll(() => {
  const located = locateTools(env(), existsSync);
  if ('missing' in located) throw new Error(located.missing);
  tools = located;
  tempDir = mkdtempSync(path.join(os.tmpdir(), 'krate-demo-capture-ffmpeg-'));
});

afterAll(() => {
  if (tempDir !== '') rmSync(tempDir, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
});

/** Frame i: a slate with its own token, or (every fourth) a grey frame; tokens include both 32-bit extremes. */
function tokenOf(i: number): number | null {
  if (i % 4 === 3) return null;
  if (i === 0) return 0;
  if (i === 1) return 0xffffffff;
  return Math.imul(0x9e3779b9, i + 1) >>> 0;
}

function frameBgra(i: number, width: number, height: number): Uint8Array {
  const token = tokenOf(i);
  if (token !== null) return renderSlateBgra(token, width, height);
  const grey = new Uint8Array(width * height * 4).fill(GREY);
  for (let p = 3; p < grey.length; p += 4) grey[p] = 255;
  return grey;
}

/**
 * Pipes `FRAME_COUNT` frames into FFmpeg (plan 7.3's exact command), closes stdin and awaits the exit and the end of
 * stdout. The child is killed if anything throws, so no FFmpeg outlives the case.
 */
async function encodeFrames(video: string, width: number, height: number): Promise<{
  code: number | null; signal: NodeJS.Signals | null; reports: ProgressReport[]; stderr: string;
}> {
  const args = ['-hide_banner', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', `${String(width)}x${String(height)}`,
    '-r', String(FRAME_RATE), '-i', 'pipe:0', ...encoderArgs(video)];
  const child = productionSeams.launchRecorder(tools.ffmpeg, args, env());
  const reports: ProgressReport[] = [];
  const parser = createProgressParser((report) => {
    reports.push(report);
  });
  let stderr = '';
  child.stderr.setEncoding('utf8');
  child.stderr.on('data', (text: string) => {
    stderr = (stderr + text).slice(-16_384);
  });
  const stdoutEnded = new Promise<void>((resolve) => {
    child.stdout.once('end', resolve);
    child.stdout.once('close', resolve);
  });
  child.stdout.setEncoding('utf8');
  child.stdout.on('data', (text: string) => {
    parser.push(text);
  });
  const exited = new Promise<{ code: number | null; signal: NodeJS.Signals | null }>((resolve) => {
    child.once('exit', (code, signal) => {
      resolve({ code, signal });
    });
  });
  // An FFmpeg that exits early closes its stdin: the EPIPE is not the failure, the exit code is.
  child.stdin.on('error', () => undefined);
  let done = false;
  try {
    for (let i = 0; i < FRAME_COUNT; i += 1) {
      if (!child.stdin.write(frameBgra(i, width, height))) {
        await Promise.race([new Promise<void>((resolve) => child.stdin.once('drain', resolve)), exited]);
      }
    }
    child.stdin.end();
    const exit = await exited;
    await stdoutEnded;
    parser.end();
    done = true;
    return { ...exit, reports, stderr };
  } finally {
    if (!done) child.kill();
  }
}

describe('capture-ffmpeg (opt-in): the real FFmpeg, no desktop', () => {
  it('locateTools finds ffmpeg and ffprobe on PATH, and checkRecorder accepts them', async () => {
    // The copy without KRATE_DEMO_FFMPEG (any letter case), so PATH is what is searched; process.env is untouched.
    const onPath: NodeJS.ProcessEnv = Object.fromEntries(
      Object.entries(process.env).filter(([key]) => key.toUpperCase() !== 'KRATE_DEMO_FFMPEG'));
    const found = locateTools(onPath, existsSync);
    if ('missing' in found) throw new Error(found.missing);
    expect(path.basename(found.ffmpeg).toLowerCase()).toBe('ffmpeg.exe');
    expect(path.basename(found.ffprobe).toLowerCase()).toBe('ffprobe.exe');
    expect(existsSync(found.ffmpeg)).toBe(true);
    expect(existsSync(found.ffprobe)).toBe(true);
    const check = await checkRecorder(productionSeams.runTool, found.ffmpeg, found.ffprobe, onPath);
    expect(check).toMatchObject({ ok: true });
    if (check.ok) {
      expect(check.ffmpegVersion).toMatch(/^ffmpeg version /);
      expect(check.ffprobeVersion).toMatch(/^ffprobe version /);
    }
  });

  for (const [width, height] of [[960, 600], [600, 400]] as const) {
    it(`SC-010: ${String(width)} x ${String(height)} slate frames survive the production encoder`, async () => {
      const video = path.join(tempDir, `sc010-${String(width)}x${String(height)}.mkv`);
      const encoded = await encodeFrames(video, width, height);
      expect(encoded.signal, encoded.stderr).toBeNull();
      expect(encoded.code, encoded.stderr).toBe(0);
      expect(encoded.reports.at(-1)?.progress).toBe('end');
      expect(encoded.reports.at(-1)?.frame).toBe(FRAME_COUNT);

      const probe = productionSeams.mediaProbe(tools.ffprobe);
      const facts = await probe.streamFacts(video);
      expect(facts).toMatchObject({ codecName: 'h264', pixFmt: 'yuv444p', width, height, avgFrameRate: '60/1',
        nbReadFrames: FRAME_COUNT, videoStreams: 1 });
      // R4: `best_effort_timestamp_time` exists on the installed FFmpeg (frameTimesMs throws on a frame without it);
      // Matroska stores milliseconds, so frame i sits within 1 ms of i / 60 s (PD9).
      const times = await probe.frameTimesMs(video);
      expect(times).toHaveLength(FRAME_COUNT);
      times.forEach((t, i) => {
        expect(Math.abs(t - (i * 1000) / FRAME_RATE)).toBeLessThanOrEqual(1);
      });

      let i = 0;
      for await (const luma of productionSeams.frameSource(tools.ffmpeg).frames(video, { width, height })) {
        const token = tokenOf(i);
        const hit = findSlate(luma, width, height, 'full');
        if (token === null) {
          expect(hit.found, `frame ${String(i)} (grey)`).toBe(false);
        } else {
          expect(hit, `frame ${String(i)}`).toEqual({ found: true, token, position: { x: 0, y: 0 },
            size: { width, height }, purityOk: true });
        }
        i += 1;
      }
      expect(i).toBe(FRAME_COUNT);
    });
  }

  it('SC-021: a hard-killed driver leaves no FFmpeg behind within 5 s', async () => {
    const video = path.join(tempDir, 'sc021-testsrc2.mkv');
    // The driver is spawned not detached, as the orchestrator itself runs; `node <file>.ts` strips the types (Node v24).
    const driver = spawn(process.execPath, [DRIVER, video], { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });
    const driverPid = driver.pid;
    let driverOut = '';
    let driverErr = '';
    driver.stderr.setEncoding('utf8');
    driver.stderr.on('data', (text: string) => {
      driverErr += text;
    });
    const driverExited = new Promise<void>((resolve) => {
      driver.once('exit', () => {
        resolve();
      });
    });
    let ffmpegPid: number | null = null;
    try {
      expect(driverPid).toBeTypeOf('number');
      ffmpegPid = await new Promise<number>((resolve, reject) => {
        const timer = setTimeout(() => {
          reject(new Error(`no "ffmpeg-pid" line within ${String(DRIVER_FIRST_REPORT_MS)} ms; stderr: ${driverErr}`));
        }, DRIVER_FIRST_REPORT_MS);
        driver.stdout.setEncoding('utf8');
        driver.stdout.on('data', (text: string) => {
          driverOut += text;
          const m = /^ffmpeg-pid (\d+)$/m.exec(driverOut);
          if (m?.[1] !== undefined) {
            clearTimeout(timer);
            resolve(Number(m[1]));
          }
        });
        void driverExited.then(() => {
          clearTimeout(timer);
          reject(new Error(`the driver exited before its first report; stderr: ${driverErr}`));
        });
      });
      // Non-vacuity: the PID the driver printed is a live ffmpeg.exe before the kill.
      expect(await imageOf(ffmpegPid)).toBe('ffmpeg.exe');

      const kill = await productionSeams.runTool('taskkill', ['/F', '/PID', String(driverPid)],
        { env: env(), timeoutMs: 30_000 });
      expect(kill.status, kill.stderr).toBe(0);
      await driverExited;

      const killedAt = performance.now();
      let alive = true;
      while (alive && performance.now() - killedAt <= ORPHAN_WINDOW_MS) {
        alive = (await imageOf(ffmpegPid)) !== null;
        if (alive) await new Promise((resolve) => setTimeout(resolve, POLL_MS));
      }
      // A red here is risk R6 (FFmpeg outside libuv's job object): a finding for the user, never worked around.
      expect(alive, `ffmpeg.exe PID ${String(ffmpegPid)} still runs ${String(ORPHAN_WINDOW_MS)} ms after the driver's kill`)
        .toBe(false);
    } finally {
      // Never leave a process behind, whatever the verdict.
      if (driver.exitCode === null && driver.signalCode === null) driver.kill();
      if (ffmpegPid !== null && (await imageOf(ffmpegPid)) !== null) {
        await productionSeams.runTool('taskkill', ['/F', '/PID', String(ffmpegPid)], { env: env(), timeoutMs: 30_000 });
      }
    }
  });
});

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
