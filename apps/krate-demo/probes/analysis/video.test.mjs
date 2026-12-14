// Tests for video.mjs: the pure ffmpeg / ffprobe argument builders (specs/krate-demo-phase1 plan §3.6, task T020).
// Nothing here spawns ffmpeg: it is not installed on the dev box, and the decode is exercised in lanes L2 and L3.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';

import { cropArgs, grayArgs, countFramesArgs, firstPacketArgs, toolPath } from './video.mjs';

// True when `args` holds `seq` as consecutive elements.
function hasSequence(args, ...seq) {
  for (let i = 0; i + seq.length <= args.length; i++) {
    if (seq.every((s, k) => args[i + k] === s)) return true;
  }
  return false;
}

test('cropArgs decodes a rect to raw rgb24 on stdout without resampling the frame rate', () => {
  const args = cropArgs('a.mkv', { x: 1, y: 2, w: 3, h: 4 });
  assert.ok(hasSequence(args, '-i', 'a.mkv'), args.join(' '));
  assert.ok(hasSequence(args, '-fps_mode', 'passthrough'), args.join(' '));
  assert.ok(args.some((a) => a.includes('crop=3:4:1:2')), args.join(' '));
  assert.ok(hasSequence(args, '-f', 'rawvideo'), args.join(' '));
  assert.ok(hasSequence(args, '-pix_fmt', 'rgb24'), args.join(' '));
  assert.equal(args.at(-1), 'pipe:1');
});

test('grayArgs decodes the whole frame to gray, and a rect when one is given', () => {
  const whole = grayArgs('b.mkv');
  assert.ok(hasSequence(whole, '-pix_fmt', 'gray'), whole.join(' '));
  assert.ok(hasSequence(whole, '-fps_mode', 'passthrough'), whole.join(' '));
  assert.ok(!whole.some((a) => a.includes('crop=')), whole.join(' '));
  assert.equal(whole.at(-1), 'pipe:1');
  const rect = grayArgs('b.mkv', { x: 10, y: 20, w: 30, h: 40 });
  assert.ok(rect.some((a) => a.includes('crop=30:40:10:20')), rect.join(' '));
});

test('countFramesArgs counts the decoded frames of the first video stream', () => {
  const args = countFramesArgs('c.mkv');
  assert.ok(args.includes('-count_frames'), args.join(' '));
  assert.ok(hasSequence(args, '-show_entries', 'stream=nb_read_frames,avg_frame_rate,duration'), args.join(' '));
  assert.ok(hasSequence(args, '-select_streams', 'v:0'), args.join(' '));
  assert.ok(hasSequence(args, '-of', 'json'), args.join(' '));
  assert.equal(args.at(-1), 'c.mkv');
});

test('firstPacketArgs reads only the first video packet', () => {
  const args = firstPacketArgs('d.mkv');
  assert.ok(hasSequence(args, '-read_intervals', '%+#1'), args.join(' '));
  assert.ok(hasSequence(args, '-show_entries', 'format=start_time:packet=pts_time'), args.join(' '));
  assert.ok(hasSequence(args, '-of', 'json'), args.join(' '));
  assert.equal(args.at(-1), 'd.mkv');
});

test('toolPath uses KRATE_DEMO_FFMPEG as the folder, else the bare name for PATH', () => {
  assert.equal(toolPath('ffprobe', {}, 'linux'), 'ffprobe');
  assert.equal(toolPath('ffmpeg', { KRATE_DEMO_FFMPEG: '/opt/ff' }, 'linux'), path.join('/opt/ff', 'ffmpeg'));
  assert.equal(toolPath('ffmpeg', { KRATE_DEMO_FFMPEG: 'C:/ff/bin' }, 'win32'), path.join('C:/ff/bin', 'ffmpeg.exe'));
});
