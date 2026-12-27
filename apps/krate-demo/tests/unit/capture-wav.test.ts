// The host WAV's reader and analysis: specs/krate-demo-phase9/tasks.md T015, plan section 3.9 (FR-042, FR-046). The
// verification categories themselves (`audio_invalid`, `audio_clipped`) are asserted by T033's capture-audio.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { ResolvedConfiguration } from '../../src/capture/configuration.ts';
import { SILENCE_DBFS, analyseWav, openWav, readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import {
  piecewise,
  silence,
  sine,
  withSampleAt,
  writeFloatWav,
  writePcm16Wav,
  writeTruncatedFloatWav,
} from '../helpers/capture-wav.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p9-wav-');

const SR = 48000;
const WINDOW = 2400; // 50 ms at 48 kHz

// Plan section 3.3's defaults, written out so this file does not depend on resolveConfiguration (T014).
const CONFIG: ResolvedConfiguration = {
  videoSize: { width: 600, height: 400 },
  frameRate: 60, contentScale: 1, slateLeadMs: 500, holdMs: 500, settleMs: 500, minSettlePairs: 15,
  slateMarginMs: 1000, uiResponseMs: 500, startTimeoutMs: 10000, quitGraceMs: 15000, stallMs: 3000, hostPollMs: 500,
  audioFloorDbfs: -60, notificationPolicy: 'warn',
};

async function readOk(file: string): Promise<WavData> {
  const result = await readWav(file);
  if (!result.ok) throw new Error(`readWav refused ${file}: ${result.reason}`);
  return result.wav;
}

function wavPath(name: string): string {
  return path.join(tmp.path, name);
}

describe('T015 readWav', () => {
  it('returns frames, rate and channels of a float WAV the host layout writes', async () => {
    const file = wavPath('stereo.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 4800, channels: [sine(-20), silence] });
    const wav = await readOk(file);
    expect(wav.frames).toBe(4800);
    expect(wav.sampleRate).toBe(SR);
    expect(wav.channels).toBe(2);
    expect(wav.samples.length).toBe(4800 * 2);
  });

  it('reads a mono file at 44.1 kHz', async () => {
    const file = wavPath('mono.wav');
    writeFloatWav(file, { sampleRate: 44100, frames: 441, channels: [silence] });
    const wav = await readOk(file);
    expect([wav.frames, wav.sampleRate, wav.channels]).toEqual([441, 44100, 1]);
  });

  it('refuses PCM16 (format tag 1) with the reason', async () => {
    const file = wavPath('pcm16.wav');
    writePcm16Wav(file, SR, 2, 480);
    const result = await readWav(file);
    expect(result.ok).toBe(false);
    if (!result.ok) expect(result.reason).toMatch(/format tag 1/);
  });

  it('refuses a truncated file (the header claims more frames than the data holds) with the reason', async () => {
    const file = wavPath('truncated.wav');
    writeTruncatedFloatWav(file, { sampleRate: SR, frames: 4800, channels: [sine(-20), sine(-20)] }, 1000);
    const result = await readWav(file);
    expect(result.ok).toBe(false);
    if (!result.ok) expect(result.reason).toMatch(/truncated/);
  });

  it('refuses a file whose sizes were never patched (a killed host) with the reason', async () => {
    const file = wavPath('unpatched.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 480, channels: [silence] });
    const bytes = fs.readFileSync(file);
    bytes.writeUInt32LE(0, 4);
    bytes.writeUInt32LE(0, 46);
    bytes.writeUInt32LE(0, 54);
    fs.writeFileSync(file, bytes);
    const result = await readWav(file);
    expect(result.ok).toBe(false);
    if (!result.ok) expect(result.reason).toMatch(/never patched/);
  });

  it('refuses a missing file with the reason', async () => {
    const result = await readWav(wavPath('absent.wav'));
    expect(result.ok).toBe(false);
    if (!result.ok) expect(result.reason).toMatch(/missing/);
  });

  it('refuses a file that is not RIFF/WAVE with the reason', async () => {
    const file = wavPath('text.wav');
    fs.writeFileSync(file, 'not a wave file at all, just some text');
    const result = await readWav(file);
    expect(result.ok).toBe(false);
    if (!result.ok) expect(result.reason).toMatch(/RIFF\/WAVE/);
  });
});

describe('openWav', () => {
  it('reads any part of the file, and refuses a part it no longer holds', async () => {
    const file = wavPath('parts.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 4800, channels: [sine(-20), sine(-40)] });
    const { samples } = await readOk(file);
    const opened = await openWav(file);
    if (!opened.ok) throw new Error(opened.reason);
    const { wav } = opened;
    try {
      expect([wav.frames, wav.sampleRate, wav.channels]).toEqual([4800, SR, 2]);
      expect(await wav.read(4000, 800)).toEqual(samples.subarray(8000));
      expect(await wav.read(7, 3)).toEqual(samples.subarray(14, 20));
      fs.truncateSync(file, fs.statSync(file).size - 8);
      await expect(wav.read(4000, 800)).rejects.toThrow('shorter');
    } finally {
      await wav.close();
    }
  });

  it('a chunk of odd size before the data is skipped', async () => {
    const file = wavPath('odd.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 480, channels: [sine(-20)] });
    const { samples } = await readOk(file);
    const bytes = fs.readFileSync(file);
    const list = Buffer.from('LIST\x03\0\0\0abc\0', 'latin1');
    fs.writeFileSync(file, Buffer.concat([bytes.subarray(0, 12), list, bytes.subarray(12)]));
    expect((await readOk(file)).samples).toEqual(samples);
  });
});

describe('T015 analyseWav', () => {
  it('reports frames, rate, channels and per-channel peak', async () => {
    const file = wavPath('peaks.wav');
    writeFloatWav(file, {
      sampleRate: SR,
      frames: 4800,
      channels: [sine(-20), withSampleAt(silence, 100, -0.999)],
    });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 4800 }, []);
    expect([a.frames, a.sampleRate, a.channels]).toEqual([4800, SR, 2]);
    expect(a.peak).toHaveLength(2);
    expect(a.peak[0]).toBeCloseTo(Math.SQRT2 * 0.1, 4);
    expect(a.peak[1]).toBeCloseTo(0.999, 6);
    expect(a.finite).toBe(true);
    expect(a.nonFiniteSamples).toBe(0);
  });

  it.each([-6, -20, -59, -61, -90])('whole-file RMS of a %d dBFS sine is within 0.01 dB', async (db) => {
    const file = wavPath(`rms${String(-db)}.wav`);
    writeFloatWav(file, { sampleRate: SR, frames: 48000, channels: [sine(db), sine(db)] });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 48000 }, []);
    expect(Math.abs(a.rmsDbfs - db)).toBeLessThanOrEqual(0.01);
  });

  it('a file of digital silence has a finite, JSON-safe RMS at the silence floor', async () => {
    const file = wavPath('silent.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 4800, channels: [silence, silence] });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 4800 }, []);
    expect(a.rmsDbfs).toBe(SILENCE_DBFS);
    expect(Number.isFinite(a.rmsDbfs)).toBe(true);
    expect(a.peak).toEqual([0, 0]);
    expect(JSON.parse(JSON.stringify(a.contentWindows))).toEqual(a.contentWindows);
  });

  it('a NaN sample makes the file not finite; peak and RMS stay numbers', async () => {
    const file = wavPath('nan.wav');
    writeFloatWav(file, { sampleRate: SR, frames: 4800, channels: [sine(-20), withSampleAt(sine(-20), 2000, Number.NaN)] });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 4800 }, []);
    expect(a.finite).toBe(false);
    expect(a.nonFiniteSamples).toBe(1);
    expect(a.peak.every((p) => Number.isFinite(p))).toBe(true);
    expect(Number.isFinite(a.rmsDbfs)).toBe(true);
  });

  it('tiles 50 ms windows from the content start, only wholly-inside ones, each with its RMS', async () => {
    // Silence until frame 3400, then a −30 dBFS sine (50 whole cycles per 2400-frame window at 1 kHz / 48 kHz).
    const file = wavPath('windows.wav');
    const gen = piecewise([{ until: 3400, gen: silence }, { until: 20000, gen: sine(-30) }]);
    writeFloatWav(file, { sampleRate: SR, frames: 20000, channels: [gen, gen] });
    const content = { startSample: 1000, endSample: 1000 + 3 * WINDOW + 500 };
    const a = analyseWav(await readOk(file), CONFIG, content, []);
    expect(a.windowFrames).toBe(WINDOW);
    expect(a.floorDbfs).toBe(-60);
    expect(a.contentWindows.map((w) => [w.startSample, w.endSample])).toEqual([
      [1000, 3400],
      [3400, 5800],
      [5800, 8200],
    ]);
    const [first, second, third] = a.contentWindows;
    expect(first?.rmsDbfs).toBe(SILENCE_DBFS);
    expect(first?.aboveFloor).toBe(false);
    expect(Math.abs((second?.rmsDbfs ?? 0) - -30)).toBeLessThanOrEqual(0.01);
    expect(second?.aboveFloor).toBe(true);
    expect(Math.abs((third?.rmsDbfs ?? 0) - -30)).toBeLessThanOrEqual(0.01);
    expect(a.intervalWindows).toEqual([]);
  });

  it('tiles 50 ms windows from each audible interval start, only wholly-inside ones', async () => {
    const file = wavPath('intervals.wav');
    const gen = piecewise([
      { until: 2000, gen: silence },
      { until: 9000, gen: sine(-59) },
      { until: 10000, gen: silence },
      { until: 20000, gen: sine(-61) },
    ]);
    writeFloatWav(file, { sampleRate: SR, frames: 20000, channels: [gen] });
    const intervals = [
      { startSample: 2000, endSample: 2000 + 2 * WINDOW + 100 },
      { startSample: 10000, endSample: 10000 + WINDOW - 1 },
      { startSample: 12000, endSample: 12000 + WINDOW },
    ];
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 20000 }, intervals);
    expect(a.intervalWindows).toHaveLength(3);
    expect(a.intervalWindows[0]?.map((w) => [w.startSample, w.endSample])).toEqual([
      [2000, 4400],
      [4400, 6800],
    ]);
    expect(a.intervalWindows[0]?.every((w) => Math.abs(w.rmsDbfs - -59) <= 0.01 && w.aboveFloor)).toBe(true);
    expect(a.intervalWindows[1]).toEqual([]);
    expect(a.intervalWindows[2]?.map((w) => [w.startSample, w.endSample])).toEqual([[12000, 14400]]);
    expect(Math.abs((a.intervalWindows[2]?.[0]?.rmsDbfs ?? 0) - -61)).toBeLessThanOrEqual(0.01);
    expect(a.intervalWindows[2]?.[0]?.aboveFloor).toBe(false);
  });

  it('never tiles a window past the end of the file', async () => {
    const file = wavPath('short.wav');
    writeFloatWav(file, { sampleRate: SR, frames: WINDOW + 10, channels: [sine(-20)] });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 3 * WINDOW }, [
      { startSample: 0, endSample: 3 * WINDOW },
    ]);
    expect(a.contentWindows.map((w) => w.startSample)).toEqual([0]);
    expect(a.intervalWindows[0]?.map((w) => w.startSample)).toEqual([0]);
  });

  it('a 50 ms window at 44.1 kHz is 2205 frames', async () => {
    const file = wavPath('cd.wav');
    writeFloatWav(file, { sampleRate: 44100, frames: 44100, channels: [sine(-20)] });
    const a = analyseWav(await readOk(file), CONFIG, { startSample: 0, endSample: 44100 }, []);
    expect(a.windowFrames).toBe(2205);
    expect(a.contentWindows).toHaveLength(20);
  });
});
