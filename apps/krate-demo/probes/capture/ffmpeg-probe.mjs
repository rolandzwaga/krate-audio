// FFmpeg window-capture probe (specs/krate-demo-phase1, T044; plan §3.6 "capture/ffmpeg-probe.mjs"; FR-052, SC-023).
// Probe code: never shipped. Lane L3 only (lane-l3-ffmpeg-capture.js); no agent run calls ffmpegCapture.
//
// It records one window with gdigrab, as plan §3.6 binds:
//   ffmpeg -hide_banner -f gdigrab -framerate 60 -draw_mouse 0 -i title=<title>
//          -c:v libx264 -preset ultrafast -crf 0 -progress pipe:1 -y <outPath>
// gdigrab captures "the contents of a single window, regardless of its position on the screen" with `-i title=<name>`
// (https://ffmpeg.org/ffmpeg-devices.html, "gdigrab"; spec.md external-facts table). `-progress pipe:1` puts the
// key=value reports on stdout, every -stats_period (0.5 s by default), each ended by `progress=continue` or
// `progress=end`; `q` on stdin ends the run while stdin interaction is on (https://ffmpeg.org/ffmpeg.html,
// `-progress`, `-stats_period`; FFmpeg n9.1 fftools/ffmpeg.c print_report and check_keyboard_interaction; plan §1.2).
// ffmpeg-progress.mjs parses the reports.
//
// `grabber: 'ddagrab'` (user ruling 2026-12-13, spec Clarifications "Session 2026-12-13 (lanes)"): gdigrab recorded
// only uniform frames of the Direct2D editor in lane L3, so the lane's second variant records the whole of
// monitor `outputIdx` through the Desktop Duplication API instead:
//   ffmpeg -hide_banner -f lavfi -i ddagrab=output_idx=<n>:framerate=60:draw_mouse=0 -vf hwdownload,format=bgra
//          -c:v libx264 -preset ultrafast -crf 0 -progress pipe:1 -y <outPath>
// ddagrab captures a monitor, not a window (`ffmpeg -h filter=ddagrab`, FFmpeg 9.1: output_idx, framerate,
// draw_mouse, video_size, offset_x, offset_y); its frames are D3D11 surfaces, which hwdownload brings to system
// memory as BGRA for libx264 (https://ffmpeg.org/ffmpeg-filters.html, "ddagrab", "hwdownload"). The title is
// still recorded; the editor must be on that monitor and uncovered.
//
// Start delay = spawn -> the first report with frame > 0, both on process.hrtime.bigint() (plan §3.6). The capture
// window (minSeconds and `during`) starts at that report, so the file holds at least minSeconds after its first frame
// and the caller's change series runs inside the recording. Nanosecond values are returned as strings (JSON records).
//
// ffmpeg comes from the folder in KRATE_DEMO_FFMPEG, else from PATH (analysis/video.mjs toolPath, the same rule), or
// from an explicit `ffmpegExe`. If none is found, ffmpegCapture fails before spawning, naming both places.
//
// No module-level side effect: importing this file spawns nothing and writes nothing.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { toolPath } from '../analysis/video.mjs';
import { createProgressParser } from './ffmpeg-progress.mjs';

// No frame > 0 report within this time after spawn: the run is ended and the record says so.
const FIRST_FRAME_TIMEOUT_MS = 20_000;
// After `q`, ffmpeg flushes the encoder and closes the file; past this it is killed and the record says so.
const QUIT_GRACE_MS = 15_000;
// The last bytes of ffmpeg's stderr kept for the record (its log and the stats line).
const STDERR_TAIL_BYTES = 64 * 1024;

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// The first existing `name` executable in the PATH folders (with PATHEXT on Windows), or null.
function findOnPath(name, env) {
  const exts = process.platform === 'win32'
    ? (env.PATHEXT || '.EXE').split(';').filter(Boolean).map((e) => e.toLowerCase())
    : [''];
  for (const dir of (env.PATH || env.Path || '').split(path.delimiter)) {
    if (!dir) continue;
    for (const ext of exts) {
      const candidate = path.join(dir, name + ext);
      if (fs.existsSync(candidate) && fs.statSync(candidate).isFile()) return candidate;
    }
  }
  return null;
}

// The ffmpeg executable to spawn. Throws, naming KRATE_DEMO_FFMPEG and PATH, when there is none.
function resolveFfmpeg(ffmpegExe, env) {
  if (ffmpegExe) {
    if (fs.existsSync(ffmpegExe)) return ffmpegExe;
    throw new Error(`ffmpeg not found at ffmpegExe = ${ffmpegExe}`);
  }
  if (env.KRATE_DEMO_FFMPEG) {
    const exe = toolPath('ffmpeg', env);
    if (fs.existsSync(exe)) return exe;
    throw new Error(
      `ffmpeg not found: KRATE_DEMO_FFMPEG = ${env.KRATE_DEMO_FFMPEG} holds no ${path.basename(exe)}. `
        + 'Set KRATE_DEMO_FFMPEG to the folder that holds ffmpeg, or unset it and put ffmpeg on PATH.',
    );
  }
  const onPath = findOnPath('ffmpeg', env);
  if (onPath) return onPath;
  throw new Error(
    'ffmpeg not found: KRATE_DEMO_FFMPEG is not set and ffmpeg is not on PATH. '
      + 'Install FFmpeg (n9.1 or newer) on PATH, or set KRATE_DEMO_FFMPEG to the folder that holds ffmpeg.',
  );
}

export const GRABBERS = ['gdigrab', 'ddagrab'];

// The capture command as spawn arguments (no shell: the title stays one argument): gdigrab on the window title
// (plan §3.6), or ddagrab on monitor `outputIdx` (the 2026-12-13 ruling). `region` {x, y, w, h} (ddagrab only, the
// 2026-12-14 ruling) records just that rectangle, in physical pixels relative to the monitor's top-left corner
// (ddagrab `video_size`, `offset_x`, `offset_y`); w and h are rounded down to even numbers.
export function captureArgs(title, outPath, { grabber = 'gdigrab', outputIdx = 0, region = null } = {}) {
  const encode = ['-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-progress', 'pipe:1', '-y', outPath];
  if (region !== null && grabber !== 'ddagrab') throw new Error('captureArgs: a region needs the ddagrab grabber');
  if (grabber === 'gdigrab') {
    return ['-hide_banner', '-f', 'gdigrab', '-framerate', '60', '-draw_mouse', '0', '-i', `title=${title}`, ...encode];
  }
  if (grabber === 'ddagrab') {
    if (!(Number.isInteger(outputIdx) && outputIdx >= 0)) throw new Error('captureArgs: outputIdx must be an integer >= 0');
    let source = `ddagrab=output_idx=${outputIdx}:framerate=60:draw_mouse=0`;
    if (region !== null) {
      const { x, y, w, h } = region;
      const ok = [x, y, w, h].every(Number.isInteger) && x >= 0 && y >= 0 && w >= 2 && h >= 2;
      if (!ok) throw new Error(`captureArgs: region must be integers x, y >= 0 and w, h >= 2, got ${JSON.stringify(region)}`);
      source += `:video_size=${w - (w % 2)}x${h - (h % 2)}:offset_x=${x}:offset_y=${y}`;
    }
    return ['-hide_banner', '-f', 'lavfi', '-i', source, '-vf', 'hwdownload,format=bgra', ...encode];
  }
  throw new Error(`captureArgs: grabber must be one of ${GRABBERS.join(', ')}, got ${JSON.stringify(grabber)}`);
}

/**
 * Records the window titled `title` (gdigrab) or monitor `outputIdx` (ddagrab) to `outPath` for at least `minSeconds`
 * after the first frame, while
 * `during(ctx)` runs, then ends ffmpeg with `q` on stdin.
 *
 * @param {object} o
 * @param {string} o.title the window title (gdigrab `-i title=`; recorded for ddagrab)
 * @param {'gdigrab'|'ddagrab'} [o.grabber='gdigrab'] the FFmpeg capture device
 * @param {number} [o.outputIdx=0] the ddagrab monitor index
 * @param {{x: number, y: number, w: number, h: number}|null} [o.region=null] the ddagrab rectangle (captureArgs)
 * @param {string} o.outPath the output file (its folder is created)
 * @param {number} [o.minSeconds=60] the least capture time after the first frame > 0 report
 * @param {(ctx: {tSpawnNs: bigint, tFirstFrameNs: bigint, records: object[]}) => Promise<unknown>} [o.during]
 *   runs from the first frame > 0 report; `q` is sent once it has settled and minSeconds have passed
 * @param {string} [o.ffmpegExe] an explicit ffmpeg path (else KRATE_DEMO_FFMPEG, else PATH)
 * @returns {Promise<object>} the record: command, timestamps, start delay, progress records, dropped and duplicated
 *   frames, exit code, the stderr tail and every error
 */
export async function ffmpegCapture({
  title, outPath, minSeconds = 60, during = async () => {}, ffmpegExe, grabber = 'gdigrab', outputIdx = 0,
  region = null,
} = {}) {
  if (typeof title !== 'string' || title === '') throw new Error('ffmpegCapture: title is required');
  if (typeof outPath !== 'string' || outPath === '') throw new Error('ffmpegCapture: outPath is required');
  if (!(minSeconds >= 0)) throw new Error('ffmpegCapture: minSeconds must be a number >= 0');

  const args = captureArgs(title, outPath, { grabber, outputIdx, region });
  const exe = resolveFfmpeg(ffmpegExe, process.env);
  fs.mkdirSync(path.dirname(path.resolve(outPath)), { recursive: true });

  const errors = [];
  const records = [];
  let stderr = Buffer.alloc(0);
  let tFirstFrameNs = null;
  let onFirstFrame;
  const firstFrame = new Promise((resolve) => { onFirstFrame = resolve; });

  const parser = createProgressParser((record) => {
    records.push({ ...record, tNs: String(process.hrtime.bigint()) });
    if (tFirstFrameNs === null && typeof record.frame === 'number' && record.frame > 0) {
      tFirstFrameNs = process.hrtime.bigint();
      onFirstFrame('frame');
    }
  });

  const tSpawnNs = process.hrtime.bigint();
  const child = spawn(exe, args, { stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true });

  const exited = new Promise((resolve) => {
    child.once('error', (err) => {
      errors.push({ stage: 'spawn', message: err.message, code: err.code });
      resolve({ code: null, signal: null });
    });
    child.once('close', (code, signal) => resolve({ code, signal }));
  });
  exited.then(() => onFirstFrame('exited'));

  child.stdout.on('data', (chunk) => parser.push(chunk));
  child.stdout.on('end', () => parser.end());
  child.stderr.on('data', (chunk) => {
    stderr = Buffer.concat([stderr, chunk]);
    if (stderr.length > STDERR_TAIL_BYTES) stderr = stderr.subarray(stderr.length - STDERR_TAIL_BYTES);
  });
  child.stdin.on('error', (err) => errors.push({ stage: 'stdin', message: err.message, code: err.code }));

  let firstFrameTimer;
  const firstFrameTimeout = new Promise((resolve) => {
    firstFrameTimer = setTimeout(() => resolve('timeout'), FIRST_FRAME_TIMEOUT_MS);
  });
  const started = await Promise.race([firstFrame, firstFrameTimeout]);
  clearTimeout(firstFrameTimer);

  let duringResult;
  if (started === 'frame') {
    // minSeconds holds even when `during` fails: the record still describes a full-length capture.
    const minElapsed = sleep(minSeconds * 1000);
    try {
      duringResult = await during({ tSpawnNs, tFirstFrameNs, records });
    } catch (err) {
      errors.push({ stage: 'during', message: err.message });
    }
    await minElapsed;
  } else if (started === 'timeout') {
    errors.push({ stage: 'first-frame', message: `no frame > 0 report within ${FIRST_FRAME_TIMEOUT_MS} ms of spawn` });
  } else {
    errors.push({ stage: 'first-frame', message: 'ffmpeg exited before any frame > 0 report' });
  }

  let tQuitNs = null;
  let killed = false;
  if (child.exitCode === null && child.signalCode === null && child.pid !== undefined) {
    tQuitNs = process.hrtime.bigint();
    child.stdin.end('q');
    let graceTimer;
    const graceOver = await Promise.race([
      exited.then(() => false),
      new Promise((resolve) => { graceTimer = setTimeout(() => resolve(true), QUIT_GRACE_MS); }),
    ]);
    clearTimeout(graceTimer);
    if (graceOver) {
      killed = child.kill();
      errors.push({ stage: 'quit', message: `ffmpeg still running ${QUIT_GRACE_MS} ms after q; killed` });
    }
  }
  const { code: exitCode, signal } = await exited;
  const tExitNs = process.hrtime.bigint();

  const last = records.length > 0 ? records[records.length - 1] : null;
  return {
    ffmpeg: exe,
    args,
    grabber,
    outputIdx: grabber === 'ddagrab' ? outputIdx : null,
    region,
    title,
    outPath,
    minSeconds,
    tSpawnNs: String(tSpawnNs),
    tFirstFrameNs: tFirstFrameNs === null ? null : String(tFirstFrameNs),
    startDelayNs: tFirstFrameNs === null ? null : String(tFirstFrameNs - tSpawnNs),
    startDelayMs: tFirstFrameNs === null ? null : Number(tFirstFrameNs - tSpawnNs) / 1e6,
    tQuitNs: tQuitNs === null ? null : String(tQuitNs),
    tExitNs: String(tExitNs),
    records,
    frames: last && typeof last.frame === 'number' ? last.frame : null,
    dupFrames: last && typeof last.dup_frames === 'number' ? last.dup_frames : null,
    dropFrames: last && typeof last.drop_frames === 'number' ? last.drop_frames : null,
    endedWithProgressEnd: last !== null && last.progress === 'end',
    exitCode,
    signal,
    killed,
    during: duringResult,
    stderrTail: stderr.toString('utf8'),
    errors,
  };
}
