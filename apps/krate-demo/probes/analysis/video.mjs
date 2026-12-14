// Decodes a recording for the frame analysis (specs/krate-demo-phase1 plan §3.6 "analysis/video.mjs", task T020).
// Node built-ins only. ffmpeg and ffprobe come from the folder in KRATE_DEMO_FFMPEG, else from PATH.
//
// Option sources (FFmpeg docs, https://ffmpeg.org/ffmpeg-all.html and https://ffmpeg.org/ffprobe.html, read
// 2026-12-13): `-fps_mode passthrough` passes each frame with its demuxer timestamp, so no frame is duplicated or
// dropped to reach a constant rate; `crop=w:h:x:y` with `exact=1` crops a chroma-subsampled input at the exact x / y
// instead of rounding down; ffprobe `-count_frames` counts the decoded frames per stream (`nb_read_frames`);
// `-read_intervals %+#1` reads one packet from the start ("+#N" is a packet count).
import { spawn } from 'node:child_process';
import path from 'node:path';

const BYTES_PER_PIXEL = { rgb24: 3, gray: 1 };

// The executable for `name` ('ffmpeg' or 'ffprobe').
export function toolPath(name, env = process.env, platform = process.platform) {
  const dir = env.KRATE_DEMO_FFMPEG;
  if (!dir) return name;
  return path.join(dir, platform === 'win32' ? `${name}.exe` : name);
}

function decodeArgs(file, { rect, pixFmt }) {
  const args = ['-hide_banner', '-nostdin', '-loglevel', 'error', '-i', file, '-map', '0:v:0', '-fps_mode', 'passthrough'];
  if (rect) args.push('-vf', `crop=${rect.w}:${rect.h}:${rect.x}:${rect.y}:exact=1`);
  args.push('-f', 'rawvideo', '-pix_fmt', pixFmt, 'pipe:1');
  return args;
}

// ffmpeg arguments: the rect of every frame as raw rgb24 on stdout.
export function cropArgs(file, rect) {
  return decodeArgs(file, { rect, pixFmt: 'rgb24' });
}

// ffmpeg arguments: every frame (or its rect) as raw 8-bit gray on stdout.
export function grayArgs(file, rect) {
  return decodeArgs(file, { rect, pixFmt: 'gray' });
}

// ffprobe arguments: the decoded frame count, average frame rate and duration of the first video stream.
export function countFramesArgs(file) {
  return [
    '-v', 'error', '-select_streams', 'v:0', '-count_frames',
    '-show_entries', 'stream=nb_read_frames,avg_frame_rate,duration', '-of', 'json', file,
  ];
}

// ffprobe arguments: the file's start time and the first video packet's timestamp (FR-051).
export function firstPacketArgs(file) {
  return [
    '-v', 'error', '-select_streams', 'v:0',
    '-show_entries', 'format=start_time:packet=pts_time', '-read_intervals', '%+#1', '-of', 'json', file,
  ];
}

// Runs ffprobe with `args` and resolves to its parsed JSON output.
export function ffprobeJson(args) {
  return new Promise((resolve, reject) => {
    const child = spawn(toolPath('ffprobe'), args, { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });
    const out = [];
    const err = [];
    child.stdout.on('data', (c) => out.push(c));
    child.stderr.on('data', (c) => err.push(c));
    child.on('error', reject);
    child.on('close', (code) => {
      if (code !== 0) {
        reject(new Error(`ffprobe exited ${code}: ${Buffer.concat(err).toString('utf8').trim()}`));
        return;
      }
      try {
        resolve(JSON.parse(Buffer.concat(out).toString('utf8')));
      } catch (e) {
        reject(new Error(`ffprobe output is not JSON: ${e.message}`));
      }
    });
  });
}

// Decodes `file` with ffmpeg and calls onFrame({w, h, data, index}) once per frame, in order, with a fresh Uint8Array
// of w * h * bytes-per-pixel. Only the frame being filled is held, never the whole video. `w` and `h` default to the
// rect's size; without a rect they are the stream's size (from ffprobe). Resolves to {frames}.
export function decodeFrames(file, { rect, pixFmt, w = rect?.w, h = rect?.h }, onFrame) {
  const bpp = BYTES_PER_PIXEL[pixFmt];
  if (!bpp) return Promise.reject(new Error(`decodeFrames: unsupported pixFmt ${pixFmt}`));
  if (!(w > 0 && h > 0)) return Promise.reject(new Error('decodeFrames: frame size unknown'));
  const frameBytes = w * h * bpp;
  return new Promise((resolve, reject) => {
    const child = spawn(toolPath('ffmpeg'), decodeArgs(file, { rect, pixFmt }), {
      stdio: ['ignore', 'pipe', 'pipe'],
      windowsHide: true,
    });
    const err = [];
    let index = 0;
    let frame = new Uint8Array(frameBytes);
    let filled = 0;
    let failed = null;
    child.stderr.on('data', (c) => err.push(c));
    child.stdout.on('data', (chunk) => {
      if (failed) return;
      let off = 0;
      while (off < chunk.length) {
        const n = Math.min(frameBytes - filled, chunk.length - off);
        frame.set(chunk.subarray(off, off + n), filled);
        filled += n;
        off += n;
        if (filled === frameBytes) {
          try {
            onFrame({ w, h, data: frame, index });
          } catch (e) {
            failed = e;
            child.kill();
            return;
          }
          index++;
          frame = new Uint8Array(frameBytes);
          filled = 0;
        }
      }
    });
    child.on('error', reject);
    child.on('close', (code) => {
      if (failed) reject(failed);
      else if (code !== 0) reject(new Error(`ffmpeg exited ${code}: ${Buffer.concat(err).toString('utf8').trim()}`));
      else if (filled !== 0) reject(new Error(`ffmpeg output ended inside frame ${index} (${filled} of ${frameBytes} bytes)`));
      else resolve({ frames: index });
    });
  });
}
