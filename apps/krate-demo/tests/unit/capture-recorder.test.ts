// ffmpeg-recorder.ts at module level (specs/krate-demo-phase9/plan.md section 3.5; tasks.md T031; FR-010 to FR-015):
// tool location over an injected `exists`, the recorder checks over a fake `ToolRunner`, the exact argument arrays,
// and `FfmpegRecording` over the in-memory fake recorder on vitest fake timers (`src/host/clock.ts:12-16`). No case
// starts a process or reads `process.env`.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import {
  CAPTURE_RATE,
  DDAGRAB_OPTIONS,
  FfmpegRecording,
  checkRecorder,
  encoderArgs,
  locateTools,
  recordedArgs,
  recorderArgs,
} from '../../src/capture/ffmpeg-recorder.ts';
import type { RecorderRegion } from '../../src/capture/ffmpeg-recorder.ts';
import type { ToolResult, ToolRunner } from '../../src/capture/seams.ts';
import { systemClock } from '../../src/host/clock.ts';
import { FAKE_VIDEO_PLACEHOLDER, fakeRecorderLauncher } from '../helpers/fake-recorder.ts';
import type { FakeRecorderScript } from '../helpers/fake-recorder.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// ---- locateTools -----------------------------------------------------------------------------------------------------

function existsIn(files: readonly string[]): (p: string) => boolean {
  const set = new Set(files.map((f) => f.toLowerCase()));
  return (p) => set.has(p.toLowerCase());
}

describe('locateTools (FR-010)', () => {
  const dir = 'C:\\Tools\\ffmpeg\\bin';
  const onPath = 'C:\\Other\\bin';

  it('takes both tools from the KRATE_DEMO_FFMPEG folder first, even when PATH has them', () => {
    const exists = existsIn([path.join(dir, 'ffmpeg.exe'), path.join(dir, 'ffprobe.exe'),
      path.join(onPath, 'ffmpeg.exe'), path.join(onPath, 'ffprobe.exe')]);
    expect(locateTools({ KRATE_DEMO_FFMPEG: dir, PATH: onPath, PATHEXT: '.EXE' }, exists))
      .toEqual({ ffmpeg: path.join(dir, 'ffmpeg.exe'), ffprobe: path.join(dir, 'ffprobe.exe') });
  });

  it('a KRATE_DEMO_FFMPEG folder without a tool names KRATE_DEMO_FFMPEG, PATH and the missing executable', () => {
    const exists = existsIn([path.join(dir, 'ffmpeg.exe'), path.join(onPath, 'ffprobe.exe')]);
    const result = locateTools({ KRATE_DEMO_FFMPEG: dir, PATH: onPath }, exists);
    expect(result).toHaveProperty('missing');
    const message = (result as { missing: string }).missing;
    expect(message).toContain('KRATE_DEMO_FFMPEG');
    expect(message).toContain('PATH');
    expect(message).toContain('ffprobe');
    expect(message).toContain(dir);
  });

  it('searches PATH in order with each PATHEXT extension when KRATE_DEMO_FFMPEG is not set', () => {
    const exists = existsIn([path.join('C:\\b', 'ffmpeg.exe'), path.join('C:\\a', 'ffprobe.com'),
      path.join('C:\\b', 'ffprobe.exe')]);
    const env = { PATH: ['C:\\a', '', '"C:\\b"'].join(path.delimiter), PATHEXT: '.COM;.EXE' };
    expect(locateTools(env, exists)).toEqual({
      ffmpeg: path.join('C:\\b', 'ffmpeg.exe'),
      ffprobe: path.join('C:\\a', 'ffprobe.com'),
    });
  });

  it('reads the PATH variable under any letter case (an env copy is case-sensitive)', () => {
    const exists = existsIn([path.join(onPath, 'ffmpeg.exe'), path.join(onPath, 'ffprobe.exe')]);
    expect(locateTools({ Path: onPath }, exists))
      .toEqual({ ffmpeg: path.join(onPath, 'ffmpeg.exe'), ffprobe: path.join(onPath, 'ffprobe.exe') });
  });

  it('an empty KRATE_DEMO_FFMPEG counts as not set', () => {
    const exists = existsIn([path.join(onPath, 'ffmpeg.exe'), path.join(onPath, 'ffprobe.exe')]);
    expect(locateTools({ KRATE_DEMO_FFMPEG: '', PATH: onPath }, exists))
      .toEqual({ ffmpeg: path.join(onPath, 'ffmpeg.exe'), ffprobe: path.join(onPath, 'ffprobe.exe') });
  });

  it('an empty PATH and no KRATE_DEMO_FFMPEG names both and the missing executable', () => {
    const result = locateTools({ PATH: '' }, () => true);
    expect(result).toHaveProperty('missing');
    const message = (result as { missing: string }).missing;
    expect(message).toContain('KRATE_DEMO_FFMPEG');
    expect(message).toContain('PATH');
    expect(message).toContain('ffmpeg');
  });

  it('a PATH holding ffmpeg but not ffprobe names ffprobe', () => {
    const exists = existsIn([path.join(onPath, 'ffmpeg.exe')]);
    const result = locateTools({ PATH: onPath, PATHEXT: '.EXE' }, exists);
    expect((result as { missing: string }).missing).toMatch(/ffprobe/);
  });

  it('reads only its env argument, never process.env', () => {
    const seen: string[] = [];
    const result = locateTools({}, (p) => {
      seen.push(p);
      return true;
    });
    expect(result).toHaveProperty('missing');
    expect(seen).toEqual([]);
  });
});

// ---- checkRecorder ---------------------------------------------------------------------------------------------------

/** `ffmpeg -hide_banner -h filter=ddagrab` as FFmpeg 9.1 prints it on stdout (the dev box, 2026-12-19). */
function helpText(drop: readonly string[] = []): string {
  const lines = [
    'Filter ddagrab',
    '  Grab Windows Desktop images using Desktop Duplication API',
    '    Inputs:',
    '        none (source filter)',
    '    Outputs:',
    '       #0: default (video)',
    'ddagrab AVOptions:',
    '   output_idx        <int>        ..FV....... dda output index to capture (from 0 to INT_MAX) (default 0)',
    '   draw_mouse        <boolean>    ..FV....... draw the mouse pointer (default true)',
    '   framerate         <video_rate> ..FV....... set video frame rate (default "30")',
    '   video_size        <image_size> ..FV....... set video frame size',
    '   offset_x          <int>        ..FV....... capture area x offset (from INT_MIN to INT_MAX) (default 0)',
    '   offset_y          <int>        ..FV....... capture area y offset (from INT_MIN to INT_MAX) (default 0)',
    '   output_fmt        <int>        ..FV....... desired output format (from 0 to INT_MAX) (default 8bit)',
    '     auto            0            ..FV....... let dda pick its preferred format',
    '   dup_frames        <boolean>    ..FV....... duplicate frames to maintain framerate (default true)',
  ];
  return `${lines.filter((l) => !drop.some((name) => l.trimStart().startsWith(`${name} `))).join('\r\n')}\r\n`;
}

const FFMPEG = 'C:\\Tools\\ffmpeg\\bin\\ffmpeg.exe';
const FFPROBE = 'C:\\Tools\\ffmpeg\\bin\\ffprobe.exe';
const FFMPEG_VERSION = 'ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers';
const FFPROBE_VERSION = 'ffprobe version 9.1-full_build-www.gyan.dev Copyright (c) 2007-2026 the FFmpeg developers';
const ENV: NodeJS.ProcessEnv = { PATH: 'C:\\Tools\\ffmpeg\\bin', SystemRoot: 'C:\\Windows' };

interface Call { readonly exe: string; readonly args: readonly string[]; readonly env: NodeJS.ProcessEnv }

function toolRunner(answers: { help?: ToolResult; ffmpegVersion?: ToolResult; ffprobeVersion?: ToolResult }):
  { run: ToolRunner; calls: Call[] } {
  const calls: Call[] = [];
  const run: ToolRunner = (exe, args, options) => {
    calls.push({ exe, args: [...args], env: options.env });
    if (args.includes('filter=ddagrab')) {
      return Promise.resolve(answers.help ?? { status: 0, stdout: helpText(), stderr: 'Exiting with exit code 0\n' });
    }
    if (exe === FFMPEG) {
      return Promise.resolve(answers.ffmpegVersion ?? { status: 0, stdout: `${FFMPEG_VERSION}\r\nbuilt with gcc\r\n`,
        stderr: '' });
    }
    return Promise.resolve(answers.ffprobeVersion ?? { status: 0, stdout: `${FFPROBE_VERSION}\r\nbuilt with gcc\r\n`,
      stderr: '' });
  };
  return { run, calls };
}

describe('checkRecorder (FR-010, FR-011)', () => {
  it('passes with the six options and no dup_frames, keeping both -version first lines', async () => {
    const { run, calls } = toolRunner({ help: { status: 0, stdout: helpText(['dup_frames']), stderr: '' } });
    expect(await checkRecorder(run, FFMPEG, FFPROBE, ENV))
      .toEqual({ ok: true, ffmpegVersion: FFMPEG_VERSION, ffprobeVersion: FFPROBE_VERSION });
    expect(calls.map((c) => [c.exe, c.args])).toEqual([
      [FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab']],
      [FFMPEG, ['-version']],
      [FFPROBE, ['-version']],
    ]);
    for (const call of calls) expect(call.env).toBe(ENV);
  });

  it('DDAGRAB_OPTIONS are the six options the recorder passes', () => {
    expect([...DDAGRAB_OPTIONS]).toEqual(['output_idx', 'draw_mouse', 'framerate', 'video_size', 'offset_x', 'offset_y']);
  });

  it('fails naming offset_x when the help lists no offset_x option', async () => {
    const { run } = toolRunner({ help: { status: 0, stdout: helpText(['offset_x']), stderr: '' } });
    const result = await checkRecorder(run, FFMPEG, FFPROBE, ENV);
    expect(result.ok).toBe(false);
    const message = (result as { message: string }).message;
    expect(message).toContain('offset_x');
    expect(message).not.toContain('offset_y');
    expect(message).toContain(FFMPEG);
  });

  it('fails when Filter ddagrab is not printed', async () => {
    const { run } = toolRunner({ help: { status: 0, stdout: 'Unknown filter \'ddagrab\'.\r\n', stderr: '' } });
    const result = await checkRecorder(run, FFMPEG, FFPROBE, ENV);
    expect(result.ok).toBe(false);
    expect((result as { message: string }).message).toContain('Filter ddagrab');
  });

  it('fails when the help exits non-zero, even with the full text printed', async () => {
    const { run } = toolRunner({ help: { status: 1, stdout: helpText(), stderr: 'boom\n' } });
    const result = await checkRecorder(run, FFMPEG, FFPROBE, ENV);
    expect(result.ok).toBe(false);
    expect((result as { message: string }).message).toMatch(/exit status 1/);
  });

  it('fails when the help could not run (a spawn error or a timeout)', async () => {
    const { run } = toolRunner({ help: { status: null, stdout: '', stderr: '', error: 'ENOENT: spawn failed' } });
    const result = await checkRecorder(run, FFMPEG, FFPROBE, ENV);
    expect(result.ok).toBe(false);
    expect((result as { message: string }).message).toContain('ENOENT: spawn failed');
  });

  it('fails when ffprobe -version fails', async () => {
    const { run } = toolRunner({ ffprobeVersion: { status: 3, stdout: '', stderr: '' } });
    const result = await checkRecorder(run, FFMPEG, FFPROBE, ENV);
    expect(result.ok).toBe(false);
    expect((result as { message: string }).message).toContain(FFPROBE);
  });
});

// ---- Arguments -------------------------------------------------------------------------------------------------------

describe('recorder arguments (FR-011, DS7, DS9)', () => {
  const video = path.resolve('C:\\takes\\take-1.mkv');
  const region: RecorderRegion = { outputIdx: 0, offsetX: 312, offsetY: 148, width: 960, height: 600 };

  it('encoderArgs is plan 3.5 element by element', () => {
    expect(encoderArgs(video)).toEqual(['-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p',
      '-an', '-progress', 'pipe:1', '-y', video]);
  });

  it('encoderArgs refuses a relative video path', () => {
    expect(() => encoderArgs('take-1.mkv')).toThrow(/absolute/);
  });

  it('recorderArgs(region, 60, p) is plan 3.5 element by element, with the FR-011 ruling of 2026-12-19', () => {
    expect(recorderArgs(region, 60, video)).toEqual(['-hide_banner', '-f', 'lavfi', '-i',
      'ddagrab=output_idx=0:framerate=240:draw_mouse=0:video_size=960x600:offset_x=312:offset_y=148', '-vf',
      'fps=60,hwdownload,format=bgra', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p', '-an',
      '-progress', 'pipe:1', '-y', video]);
  });

  it('recorderArgs carries the DXGI output index, captures at CAPTURE_RATE and picks the frame rate it is given', () => {
    const args = recorderArgs({ ...region, outputIdx: 1 }, 30, video);
    expect(CAPTURE_RATE).toBe(240);
    expect(args[4]).toBe('ddagrab=output_idx=1:framerate=240:draw_mouse=0:video_size=960x600:offset_x=312:offset_y=148');
    expect(args[6]).toBe('fps=30,hwdownload,format=bgra');
  });

  it('recordedArgs holds output_idx, framerate, draw_mouse, video_size and no offset', () => {
    const recorded = recordedArgs(region, 60, video);
    expect(recorded).toEqual([
      { arg: '-hide_banner' }, { arg: '-f' }, { arg: 'lavfi' }, { arg: '-i' },
      { source: 'ddagrab', output_idx: 0, framerate: 240, draw_mouse: 0, video_size: { width: 960, height: 600 } },
      { arg: '-vf' }, { arg: 'fps=60,hwdownload,format=bgra' },
      ...encoderArgs(video).map((arg) => ({ arg })),
    ]);
    const text = JSON.stringify(recorded);
    expect(text).not.toMatch(/offset/);
    expect(text).not.toContain('ddagrab=');
    expect(text).not.toContain('312');
    expect(text).not.toContain('148');
  });
});

// ---- FfmpegRecording -------------------------------------------------------------------------------------------------

const LIMITS = { startTimeoutMs: 10_000, quitGraceMs: 15_000, stallMs: 3_000, maxDropRatio: 0.001 };
type Category = 'recorder_start_timeout' | 'recorder_exited' | 'recorder_stalled' | 'frames_dropped';

/** Lets stream `data` / `end` events and `nextTick` callbacks run (`setImmediate` is not faked). */
async function flush(): Promise<void> {
  for (let i = 0; i < 3; i++) await new Promise<void>((resolve) => setImmediate(resolve));
}

async function advance(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await flush();
}

describe('FfmpegRecording (FR-012 to FR-015)', () => {
  const temp = useTempDir('krate-demo-p9-recorder-');
  const live: FfmpegRecording[] = [];

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(async () => {
    for (const recording of live.splice(0)) recording.kill();
    await flush();
    vi.clearAllTimers();
    vi.useRealTimers();
  });

  function start(script: FakeRecorderScript, limits = LIMITS): {
    recording: FfmpegRecording;
    fake: ReturnType<typeof fakeRecorderLauncher>;
    failures: { category: Category; message: string }[];
    video: string;
    spawnAt: number;
  } {
    const fake = fakeRecorderLauncher(systemClock, script);
    const failures: { category: Category; message: string }[] = [];
    const video = path.join(temp.path, 'take.mkv');
    const region: RecorderRegion = { outputIdx: 0, offsetX: 10, offsetY: 20, width: 320, height: 200 };
    const spawnAt = performance.now();
    const recording = new FfmpegRecording(fake.launcher, systemClock, FFMPEG, recorderArgs(region, 60, video), ENV,
      limits, (category, message) => failures.push({ category, message }));
    live.push(recording);
    return { recording, fake, failures, video, spawnAt };
  }

  it('launches once with the exe, args and env it is given; the fake writes its placeholder video', () => {
    const { fake, video } = start({});
    expect(fake.recorders).toHaveLength(1);
    expect(fake.last().exe).toBe(FFMPEG);
    expect(fake.last().args.at(-1)).toBe(video);
    expect(fake.last().env).toEqual(ENV);
    expect(fs.readFileSync(video, 'utf8')).toBe(FAKE_VIDEO_PLACEHOLDER);
  });

  it('firstFrame resolves at the first report with frame > 0, with the start delay from spawn', async () => {
    const { recording, failures, spawnAt } = start({ firstReportAtMs: 500, reportEveryMs: 500, zeroFrameReports: 2 });
    let first: { startDelayMs: number; atMs: number } | undefined;
    void recording.firstFrame.then((f) => {
      first = f;
    });
    await advance(1000); // two reports, both frame 0
    expect(first).toBeUndefined();
    expect(recording.status().reports).toBe(2);
    await advance(500);
    expect(first).toEqual({ startDelayMs: 1500, atMs: spawnAt + 1500 });
    expect(failures).toEqual([]);
  });

  it('no frame within startTimeoutMs fails recorder_start_timeout (not before), rejects firstFrame and kills', async () => {
    const { recording, fake, failures } = start({ stallAfterReports: 0 });
    const outcome = recording.firstFrame.then(() => 'resolved', (e: unknown) => (e as Error).message);
    await advance(LIMITS.startTimeoutMs - 1);
    expect(failures).toEqual([]);
    await advance(1);
    expect(failures.map((f) => f.category)).toEqual(['recorder_start_timeout']);
    expect(failures[0]?.message).toContain('10000');
    expect(await outcome).toMatch(/recorder_start_timeout|frame > 0/);
    expect(fake.last().killed).toBe(true);
    expect(fake.last().exited).toBe(true);
  });

  it('an exit before quit fails recorder_exited, once', async () => {
    const { recording, failures } = start({ exitAtMs: 2000, exitCode: 1 });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    await advance(2000);
    expect(failures.map((f) => f.category)).toEqual(['recorder_exited']);
    expect(failures[0]?.message).toMatch(/exit code 1/);
    await advance(20_000);
    expect(failures).toHaveLength(1);
  });

  it('an exit before the first frame fails recorder_exited and rejects firstFrame', async () => {
    const { recording, failures } = start({ firstReportAtMs: 5000, exitAtMs: 1000 });
    const outcome = recording.firstFrame.then(() => 'resolved', () => 'rejected');
    await advance(1000);
    expect(failures.map((f) => f.category)).toEqual(['recorder_exited']);
    expect(await outcome).toBe('rejected');
  });

  it('no report for stallMs fails recorder_stalled (not before) and kills', async () => {
    const { recording, fake, failures } = start({ firstReportAtMs: 500, reportEveryMs: 500, stallAfterReports: 3 });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    await advance(1000); // reports 2 and 3, the last at 1500 ms
    expect(recording.status().reports).toBe(3);
    await advance(LIMITS.stallMs - 1);
    expect(failures).toEqual([]);
    await advance(1);
    expect(failures.map((f) => f.category)).toEqual(['recorder_stalled']);
    expect(fake.last().killed).toBe(true);
  });

  it('frames_dropped once the ratio exceeds 0.001 with at least 1 000 slots, and not before', async () => {
    // 1 frame, then 30 per report; one drop per report: report n has 1 + 30n frames and n drops, 1 + 31n slots.
    // Slots reach 1 000 at n = 33 (1 024); n = 32 has 993 slots, a ratio of 0.032 that is not yet judged.
    const { recording, fake, failures } = start({ firstReportAtMs: 500, reportEveryMs: 500, dropFrames: (n) => n });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    await advance(32 * 500);
    expect(recording.status()).toMatchObject({ frames: 961, dropFrames: 32, reports: 33 });
    expect(failures).toEqual([]);
    await advance(500);
    expect(recording.status()).toMatchObject({ frames: 991, dropFrames: 33, reports: 34 });
    expect(failures.map((f) => f.category)).toEqual(['frames_dropped']);
    expect(failures[0]?.message).toContain('0.001');
    expect(fake.last().killed).toBe(true);
  });

  it('a drop ratio at or below 0.001 over 1 000 slots is no failure', async () => {
    // One drop from report 40 on (1 201 frames + 1 = 1 202 slots, ratio 0.00083).
    const { recording, failures } = start({ dropFrames: (n) => (n >= 40 ? 1 : 0) });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    await advance(60 * 500);
    expect(recording.status().dropFrames).toBe(1);
    expect(failures).toEqual([]);
  });

  it('quit() reports when q was written and when the recorder exited (A-13)', async () => {
    const { recording } = start({ quitLagMs: 400 });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    const before = performance.now();
    const quitting = recording.quit();
    await advance(400);
    expect(await quitting).toMatchObject({ exitCode: 0, killed: false, quitAtMs: before, exitAtMs: before + 400 });
  });

  it('quit() writes q and resolves exit 0, progress=end, not killed', async () => {
    const { recording, fake, failures } = start({ dupFrames: () => 2 });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    await advance(2000);
    const before = performance.now();
    const result = await recording.quit();
    expect(fake.last().receivedQ).toBe(true);
    expect(fake.last().stdinText).toBe('q');
    expect(result).toEqual({ exitCode: 0, progressEnded: true, killed: false, quitAtMs: before, exitAtMs: before });
    expect(recording.reports.at(-1)?.progress).toBe('end');
    expect(recording.status()).toMatchObject({ dupFrames: 2, reports: recording.reports.length });
    expect(failures).toEqual([]);
  });

  it('a recorder that ignores q is killed after quitGraceMs, not before', async () => {
    const { recording, fake, failures } = start({ ignoreQ: true });
    await advance(500); // the first report, frame 1
    await recording.firstFrame;
    let result: Awaited<ReturnType<FfmpegRecording['quit']>> | undefined;
    void recording.quit().then((r) => {
      result = r;
    });
    await advance(LIMITS.quitGraceMs - 1);
    expect(fake.last().receivedQ).toBe(true);
    expect(fake.last().exited).toBe(false);
    expect(result).toBeUndefined();
    await advance(1);
    expect(fake.last().killed).toBe(true);
    expect(result).toMatchObject({ exitCode: null, killed: true, progressEnded: false });
    expect(failures).toEqual([]); // recorder_killed is the controller's category (FR-013), from `killed`
  });

  it('process exit listeners: one more while live, back after quit, failure and kill (FR-015 (2))', async () => {
    const n = process.listenerCount('exit');

    const a = start({});
    expect(process.listenerCount('exit')).toBe(n + 1);
    await advance(500);
    await a.recording.firstFrame;
    await a.recording.quit();
    expect(process.listenerCount('exit')).toBe(n);

    const b = start({ exitAtMs: 1000 });
    expect(process.listenerCount('exit')).toBe(n + 1);
    await advance(1000);
    expect(b.failures.map((f) => f.category)).toEqual(['recorder_exited']);
    expect(process.listenerCount('exit')).toBe(n);

    const c = start({});
    expect(process.listenerCount('exit')).toBe(n + 1);
    c.recording.kill();
    await flush();
    expect(c.fake.last().killed).toBe(true);
    expect(c.failures).toEqual([]);
    expect(process.listenerCount('exit')).toBe(n);
  });

  it('the process exit listener kills a live recorder', () => {
    const { fake } = start({});
    const listeners = process.listeners('exit');
    const mine = listeners.at(-1);
    expect(mine).toBeDefined();
    (mine as () => void)();
    expect(fake.last().killed).toBe(true);
  });

  it('kill() before the first frame rejects firstFrame without a failure', async () => {
    const { recording, failures } = start({ firstReportAtMs: 5000 });
    const outcome = recording.firstFrame.then(() => 'resolved', () => 'rejected');
    recording.kill();
    await flush();
    expect(await outcome).toBe('rejected');
    expect(failures).toEqual([]);
  });

  it('stderrTail keeps the last 64 KiB of stderr', async () => {
    const { recording, fake } = start({});
    const head = 'h'.repeat(10 * 1024);
    const body = 'b'.repeat(60 * 1024);
    const end = 'e'.repeat(4 * 1024);
    fake.last().stderr.write(head);
    fake.last().stderr.write(body);
    fake.last().stderr.write(end);
    await flush();
    expect(recording.stderrTail).toHaveLength(64 * 1024);
    expect(recording.stderrTail).toBe(`${body}${end}`);
  });
});
