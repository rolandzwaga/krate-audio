// Tests for ffmpeg-probe.mjs captureArgs: the gdigrab command of plan §3.6 and the ddagrab variant of the user ruling
// of 2026-12-13 (spec Clarifications "Session 2026-12-13 (lanes)"; FR-052, SC-023). Spawns nothing.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { GRABBERS, captureArgs } from './ffmpeg-probe.mjs';

const ENCODE = ['-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-progress', 'pipe:1', '-y', 'out.mkv'];

test('captureArgs: gdigrab is the default and records the window by title', () => {
  const expected = ['-hide_banner', '-f', 'gdigrab', '-framerate', '60', '-draw_mouse', '0', '-i',
    'title=KrateDemoProbe-1', ...ENCODE];
  assert.deepEqual(captureArgs('KrateDemoProbe-1', 'out.mkv'), expected);
  assert.deepEqual(captureArgs('KrateDemoProbe-1', 'out.mkv', { grabber: 'gdigrab' }), expected);
});

test('captureArgs: ddagrab records monitor outputIdx and downloads the D3D11 frames as BGRA', () => {
  assert.deepEqual(captureArgs('KrateDemoProbe-1', 'out.mkv', { grabber: 'ddagrab' }), [
    '-hide_banner', '-f', 'lavfi', '-i', 'ddagrab=output_idx=0:framerate=60:draw_mouse=0',
    '-vf', 'hwdownload,format=bgra', ...ENCODE]);
  assert.equal(captureArgs('t', 'out.mkv', { grabber: 'ddagrab', outputIdx: 2 })[4],
    'ddagrab=output_idx=2:framerate=60:draw_mouse=0');
});

test('captureArgs: an unknown grabber or a bad monitor index is refused', () => {
  assert.deepEqual(GRABBERS, ['gdigrab', 'ddagrab']);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'dshow' }), /grabber must be one of gdigrab, ddagrab/);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'ddagrab', outputIdx: -1 }), /outputIdx/);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'ddagrab', outputIdx: 0.5 }), /outputIdx/);
});
