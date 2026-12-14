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

test('captureArgs: ddagrab with a region records only that rectangle of the monitor (user ruling 2026-12-14)', () => {
  assert.equal(captureArgs('t', 'out.mkv', { grabber: 'ddagrab', region: { x: 400, y: 300, w: 960, h: 600 } })[4],
    'ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=960x600:offset_x=400:offset_y=300');
  // odd sizes are rounded down to even ones (safe for any chroma subsampling the encoder picks)
  assert.equal(captureArgs('t', 'out.mkv', { grabber: 'ddagrab', region: { x: 0, y: 0, w: 1201, h: 751 } })[4],
    'ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=1200x750:offset_x=0:offset_y=0');
});

test('captureArgs: a bad region, or a region with gdigrab, is refused', () => {
  const bad = [{ x: -1, y: 0, w: 960, h: 600 }, { x: 0, y: 0, w: 1, h: 600 }, { x: 0, y: 0, w: 960, h: 0 },
    { x: 0.5, y: 0, w: 960, h: 600 }, { x: 0, y: 0, w: 960 }];
  for (const region of bad) {
    assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'ddagrab', region }), /region/, JSON.stringify(region));
  }
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'gdigrab', region: { x: 0, y: 0, w: 960, h: 600 } }),
    /region.*ddagrab/);
});

test('captureArgs: an unknown grabber or a bad monitor index is refused', () => {
  assert.deepEqual(GRABBERS, ['gdigrab', 'ddagrab']);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'dshow' }), /grabber must be one of gdigrab, ddagrab/);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'ddagrab', outputIdx: -1 }), /outputIdx/);
  assert.throws(() => captureArgs('t', 'out.mkv', { grabber: 'ddagrab', outputIdx: 0.5 }), /outputIdx/);
});
