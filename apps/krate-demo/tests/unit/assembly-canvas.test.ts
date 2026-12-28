// The picture's place in the canvas (specs/krate-demo-phase15/spec.md DS7, SC-010, FR-029, FR-066 with R1 and R2; plan
// section 3.3; tasks.md T012). The scales and the rows of the bands are written out here.

import { describe, expect, it } from 'vitest';

import type { Placement, Size } from '../../src/assembly/index.ts';
import { placePicture } from '../../src/assembly/layout.ts';
import { contentFramesOf, layPieces, previewPlacement } from '../../src/assembly/timeline.ts';
import { randomAssemblyInput } from '../helpers/random-fit.ts';

const OUTPUTS: readonly Size[] = [
  { width: 1920, height: 1080 }, { width: 2560, height: 1440 }, { width: 1280, height: 720 },
];
/** The recording's size and its scale, to two decimals, at the three outputs above. */
const SCALES: readonly (readonly [number, number, readonly [number, number, number]])[] = [
  [960, 600, [1.5, 2, 1]],
  [1100, 760, [1, 1.5, 0.79]],
  [1280, 800, [1, 1.5, 0.75]],
  [940, 608, [1, 1.5, 0.99]],
  [800, 1035, [0.87, 1, 0.58]],
  [1000, 830, [1, 1, 0.72]],
  [1440, 900, [1, 1, 0.67]],
  [3840, 2160, [0.42, 0.56, 0.28]],
];
const CASES = OUTPUTS.flatMap((canvas, i) => SCALES.map(([width, height, scales]) => ({
  name: `${String(width)} x ${String(height)} at ${String(canvas.width)} x ${String(canvas.height)}`,
  video: { width, height }, canvas, scale: scales[i] ?? NaN,
})));

const isEven = (p: Placement): boolean => [p.x, p.y, p.width, p.height].every((v) => v % 2 === 0);

describe('SC-010: the export', () => {
  it.each(CASES)('$name has the scale $scale', ({ video, canvas, scale }) => {
    const p = placePicture(video, canvas);
    expect(p.height / video.height).toBeCloseTo(scale, 2);
    expect(isEven(p)).toBe(true);
    // One factor for both axes: the width is less than a pixel away from the height's factor.
    expect(Math.abs(p.width - (video.width * p.height) / video.height)).toBeLessThan(1);
    // Inside the picture area, so over neither band, and centred to the pixel that keeps the offset even.
    expect(p.y).toBeGreaterThanOrEqual(canvas.height / 12);
    expect(p.y + p.height).toBeLessThanOrEqual((canvas.height * 11) / 12);
    expect(p.x).toBeGreaterThanOrEqual(0);
    expect(p.x + p.width).toBeLessThanOrEqual(canvas.width);
    expect(Math.abs(p.x - (canvas.width - p.width) / 2)).toBeLessThanOrEqual(1);
    expect(Math.abs(p.y - (canvas.height - p.height) / 2)).toBeLessThanOrEqual(1);
  });

  it('a wide recording is limited by the width', () => {
    // 1920 / 2400 = 0.8, so 2400 x 700 becomes 1920 x 560; 640 x 100 fits 3 times.
    const canvas = { width: 1920, height: 1080 };
    expect(placePicture({ width: 2400, height: 700 }, canvas)).toEqual({ x: 0, y: 260, width: 1920, height: 560 });
    expect(placePicture({ width: 640, height: 100 }, canvas)).toEqual({ x: 0, y: 390, width: 1920, height: 300 });
  });

  it('960 × 600 gives 1440 × 900 at (240, 90)', () => {
    expect(placePicture({ width: 960, height: 600 }, { width: 1920, height: 1080 }))
      .toEqual({ x: 240, y: 90, width: 1440, height: 900 });
  });
});

describe('R1, R2: the preview', () => {
  it.each(CASES)('$name touches no band', ({ video, canvas }) => {
    const exported = placePicture(video, canvas);
    const p = previewPlacement(exported, canvas.height);
    expect(isEven(p)).toBe(true);
    // The title band is rows 0 to 44, the subtitle band rows 495 to 539; the even rows between them are 46 to 493.
    expect(p.y).toBeGreaterThanOrEqual(46);
    expect(p.y + p.height).toBeLessThanOrEqual(494);
    expect(p.x).toBeGreaterThanOrEqual(0);
    expect(p.x + p.width).toBeLessThanOrEqual(960);

    const factor = 540 / canvas.height;
    if (exported.height * factor <= 448) {
      for (const key of ['x', 'y', 'width', 'height'] as const) {
        expect(Math.abs(p[key] - exported[key] * factor), key).toBeLessThanOrEqual(1);
      }
    } else {
      expect([p.y, p.height]).toEqual([46, 448]);
      expect(Math.abs(p.width - (exported.width * 448) / exported.height)).toBeLessThanOrEqual(1);
      expect(Math.abs(p.x - (960 - p.width) / 2)).toBeLessThanOrEqual(1);
    }
  });

  it.each(OUTPUTS)('716 × 448 at (122, 46) in the preview for $width x $height', (canvas) => {
    const exported = placePicture({ width: 960, height: 600 }, canvas);
    expect(previewPlacement(exported, canvas.height)).toEqual({ x: 122, y: 46, width: 716, height: 448 });
  });

  it('a value exactly between two even numbers goes to the lower one, and y is held at 46', () => {
    // At 540 / 1080 every value is halved: 101, 45, 151 and 101.
    expect(previewPlacement({ x: 202, y: 90, width: 302, height: 202 }, 1080))
      .toEqual({ x: 100, y: 46, width: 150, height: 100 });
  });
});

describe('SC-010: the settings do not move the picture', () => {
  it.each(['export', 'preview'] as const)('no section title and no drawn subtitles: the same pieces in the %s', (profile) => {
    for (let seed = 1; seed <= 20; seed += 1) {
      const shown = randomAssemblyInput(seed, { profile });
      const plain = randomAssemblyInput(seed, { profile, settings: { sectionTitleMs: 0, drawSubtitles: false } });
      const { size, frameRate } = shown.settings.output;
      const format = {
        ...(profile === 'export' ? { ...size, frameRate } : { width: 960, height: 540, frameRate: 30 }),
        videoCodec: 'h264', videoPreset: 'medium', crf: 18, audioCodec: 'aac', audioRate: 48_000, audioBitRate: 256_000,
      } as const;
      expect(layPieces(plain, format)).toEqual(layPieces(shown, format));
    }
  });
});

describe('contentFramesOf (specs/krate-demo-phase22/plan.md section 3.8)', () => {
  const recording = {
    video: { path: 'a.mkv', sha256: '' }, audio: { path: 'a.wav', sha256: '' }, videoSize: { width: 960, height: 600 },
    frameRate: 60, sampleRate: 48_000, channels: 2, content: { startSample: 96_000, endSample: 144_000 },
    preRollOffsetMs: -100,
  };

  it('counts from the start of the content, and shows no frame after its last one', () => {
    // The content starts 2000 - 100 ms into the recording.
    const { frameOf, shown } = contentFramesOf(recording, 1000);
    expect([0, 500, 1000].map(frameOf)).toEqual([114, 144, 174]);
    expect([0, 500, 1000].map(shown)).toEqual([114, 144, 173]);
  });

  it('a content shorter than a frame shows its first one', () => {
    expect(contentFramesOf(recording, 5).shown(5)).toBe(114);
  });
});
