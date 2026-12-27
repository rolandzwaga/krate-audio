// SC-002 (audio): specs/krate-demo-phase9/tasks.md T033, plan section 7.2 row `capture-audio.test.ts` (FR-042,
// FR-046, the 2026-12-18 ruling on an empty `audibleIntervals`). Synthetic float WAVs written by
// `tests/helpers/capture-wav.ts` under the test's temp directory, read and measured by T015's `readWav` + `analyseWav`,
// then verified by `verifyAudio` (verification 3, `audio_invalid`) and `verifyNotClipped` (`audio_clipped`). The take
// expects 180 000 stereo frames at 48 kHz; its content runs from sample 70 080 to 118 080 (the standard take).

import * as path from 'node:path';
import { beforeAll, describe, expect, it } from 'vitest';

import { analyseWav, readWav } from '../../src/capture/wav.ts';
import { recordAudio, summariseFrames, verifyAudio, verifyNotClipped } from '../../src/capture/verify.ts';
import type { TakeFacts } from '../../src/capture/verify.ts';
import type { TakeContent } from '../../src/capture/types.ts';
import { TAKE_WAV_FRAMES, frameStream, takeFacts, takeSequence } from '../helpers/capture-frames.ts';
import {
  piecewise,
  silence,
  sine,
  withSampleAt,
  writeFloatWav,
  writeTruncatedFloatWav,
} from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p9-audio-');

const SR = 48000;
const FRAMES = TAKE_WAV_FRAMES;
const WINDOW = 2400; // 50 ms at 48 kHz
/** Ten whole windows inside the content (70 080 .. 118 080). */
const INTERVAL = { startSample: 72000, endSample: 72000 + 10 * WINDOW };

let base: TakeFacts;
beforeAll(async () => {
  const sequence = takeSequence();
  base = takeFacts(sequence, await summariseFrames(frameStream(sequence.frames),
    { width: sequence.width, height: sequence.height }));
});

/** Reads `file` and builds the take's facts with `audibleIntervals`. */
async function factsFor(file: string, audibleIntervals: TakeContent['audibleIntervals'],
  expected: { frames?: number; sampleRate?: number; channels?: number } = {}): Promise<TakeFacts> {
  const read = await readWav(file);
  const wav: TakeFacts['audio']['wav'] = read.ok
    ? { ok: true, analysis: analyseWav(read.wav, base.configuration, base.content, audibleIntervals) }
    : { ok: false, reason: read.reason };
  return { ...base, audibleIntervals, audio: { wav, expectedFrames: expected.frames ?? FRAMES,
    expectedSampleRate: expected.sampleRate ?? SR, expectedChannels: expected.channels ?? 2 } };
}

function wavOf(name: string, gen: ChannelGenerator, options: { frames?: number; sampleRate?: number;
  channels?: number } = {}): string {
  const file = path.join(tmp.path, name);
  writeFloatWav(file, { sampleRate: options.sampleRate ?? SR, frames: options.frames ?? FRAMES,
    channels: Array.from({ length: options.channels ?? 2 }, () => gen) });
  return file;
}

describe('SC-002 not clipped (FR-046)', () => {
  it('a peak of 1.0 fails with audio_clipped; 0.999 passes', async () => {
    const clipped = await factsFor(wavOf('clip.wav', withSampleAt(sine(-20), 100_000, 1.0)), []);
    expect(verifyNotClipped(clipped)).toMatchObject({ name: 'not_clipped', pass: false, category: 'audio_clipped',
      measured: { peak: 1 }, bar: { below: 1 } });
    const below = await factsFor(wavOf('peak999.wav', withSampleAt(sine(-20), 100_000, 0.999)), []);
    expect(verifyNotClipped(below)).toMatchObject({ pass: true, category: null });
    expect(verifyNotClipped(below).measured['peak']).toBeCloseTo(0.999, 6);
  });

  it('a negative full-scale sample clips too', async () => {
    const f = await factsFor(wavOf('neg.wav', withSampleAt(sine(-20), 100_000, -1.0)), []);
    expect(verifyNotClipped(f)).toMatchObject({ pass: false, category: 'audio_clipped' });
  });
});

describe('SC-002 audible intervals (FR-042)', () => {
  const inInterval = (level: number): ChannelGenerator => piecewise([
    { until: INTERVAL.startSample, gen: silence },
    { until: INTERVAL.endSample, gen: sine(level) },
    { until: FRAMES, gen: silence },
  ]);

  it('an audible interval at -61 dBFS RMS fails with audio_invalid; at -59 dBFS it passes', async () => {
    const quiet = await factsFor(wavOf('q61.wav', inInterval(-61)), [INTERVAL]);
    const fail = verifyAudio(quiet);
    expect(fail).toMatchObject({ name: 'audio', pass: false, category: 'audio_invalid',
      measured: { frames: FRAMES, expectedFrames: FRAMES, sampleRate: SR, channels: 2, finite: true,
        quietWindows: 10 },
      bar: { floorDbfs: -60 } });
    const loud = await factsFor(wavOf('q59.wav', inInterval(-59)), [INTERVAL]);
    expect(verifyAudio(loud)).toMatchObject({ pass: true, category: null, measured: { quietWindows: 0 } });
  });

  it('one 50 ms window at -61 dBFS inside an audible interval fails', async () => {
    const gen = piecewise([
      { until: INTERVAL.startSample + 4 * WINDOW, gen: sine(-20) },
      { until: INTERVAL.startSample + 5 * WINDOW, gen: sine(-61) },
      { until: FRAMES, gen: sine(-20) },
    ]);
    const f = await factsFor(wavOf('onewin.wav', gen), [INTERVAL]);
    expect(verifyAudio(f)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { quietWindows: 1 } });
  });

  it('a -90 dBFS stretch outside every audible interval passes while one window of the content is above the floor',
    async () => {
      const one = { startSample: INTERVAL.startSample, endSample: INTERVAL.startSample + WINDOW };
      const gen = piecewise([
        { until: one.startSample, gen: sine(-90) },
        { until: one.endSample, gen: sine(-20) },
        { until: FRAMES, gen: sine(-90) },
      ]);
      const f = await factsFor(wavOf('stretch.wav', gen), [one]);
      expect(verifyAudio(f)).toMatchObject({ pass: true, category: null, measured: { quietWindows: 0 } });
    });

  it('content with no window above the floor fails (an audible interval shorter than one window)', async () => {
    const short = { startSample: INTERVAL.startSample, endSample: INTERVAL.startSample + 1920 }; // 40 ms
    const f = await factsFor(wavOf('silent-content.wav', sine(-90)), [short]);
    const check = verifyAudio(f);
    expect(check).toMatchObject({ pass: false, category: 'audio_invalid', measured: { quietWindows: 0 } });
    expect(check.message).toMatch(/content/);
  });

  it('a NaN sample fails with audio_invalid', async () => {
    const f = await factsFor(wavOf('nan.wav', withSampleAt(sine(-20), 90_000, Number.NaN)), [INTERVAL]);
    expect(verifyAudio(f)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { finite: false } });
  });
});

describe('Phase 18 SC-012a one audible window per segment (soundExpected, no intervals)', () => {
  /** `from` .. `from + frames` at -20 dBFS, zeros elsewhere. */
  const burst = (from: number, frames: number): ChannelGenerator => piecewise([
    { until: from, gen: silence },
    { until: from + frames, gen: sine(-20) },
    { until: FRAMES, gen: silence },
  ]);

  it('a WAV of zeros fails with audio_invalid', async () => {
    const f = await factsFor(wavOf('expected-zeros.wav', silence), []);
    const check = verifyAudio({ ...f, soundExpected: true });
    expect(check).toMatchObject({ pass: false, category: 'audio_invalid', measured: { quietWindows: 0 } });
    expect(check.message).toMatch(/no 50 ms window inside the content above -60 dBFS/);
  });

  it('exactly one 50 ms window above the floor late in the content passes', async () => {
    const f = await factsFor(wavOf('expected-late.wav', burst(base.content.startSample + 17 * WINDOW, WINDOW)), []);
    if (!f.audio.wav.ok) throw new Error(f.audio.wav.reason);
    expect(f.audio.wav.analysis.contentWindows.filter((w) => w.aboveFloor)).toHaveLength(1);
    const check = verifyAudio({ ...f, soundExpected: true });
    expect(check).toMatchObject({ pass: true, category: null, measured: { quietWindows: 0 } });
    expect(check.message).toMatch(/audible where expected$/);
  });

  it('sound outside the content only fails with audio_invalid', async () => {
    const f = await factsFor(wavOf('expected-outside.wav', burst(0, base.content.startSample)), []);
    expect(verifyAudio({ ...f, soundExpected: true })).toMatchObject({ pass: false, category: 'audio_invalid' });
  });

  it('one of two notes silent passes (the accepted cost)', async () => {
    // Notes of 500 ms at 0 and at 500 ms of the content; only the second one sounds.
    const f = await factsFor(wavOf('expected-second.wav', burst(base.content.startSample + 24000, 24000)), []);
    const check = verifyAudio({ ...f, soundExpected: true });
    expect(check).toMatchObject({ pass: true, category: null });
    expect(check.message).toMatch(/audible where expected$/);
  });

  it('with an interval of 250 ms a note that is silent there still fails', async () => {
    const note = { startSample: base.content.startSample, endSample: base.content.startSample + 12000 };
    const f = await factsFor(wavOf('interval-slow-note.wav', burst(note.endSample, 24000)), [note]);
    expect(verifyAudio(f)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { quietWindows: 5 } });
  });
});

describe('SC-002 an empty audibleIntervals: structure only (ruling 2026-12-18)', () => {
  it('a WAV silent throughout (-120 dBFS) passes and the record holds its measured peak and RMS', async () => {
    const f = await factsFor(wavOf('silent.wav', sine(-120)), []);
    expect(verifyAudio(f)).toMatchObject({ pass: true, category: null, measured: { finite: true, quietWindows: 0 } });
    const audio = recordAudio(f);
    expect(audio).toMatchObject({ frames: FRAMES, sampleRate: SR, channels: 2 });
    expect(audio?.rmsDbfs).toBeCloseTo(-120, 1);
    expect(audio?.peak).toHaveLength(2);
    expect(audio?.peak[0]).toBeCloseTo(Math.SQRT2 * 10 ** (-120 / 20), 9);
  });

  it('a loud WAV passes with its measured values recorded', async () => {
    const f = await factsFor(wavOf('loud.wav', sine(-6)), []);
    expect(verifyAudio(f).pass).toBe(true);
    expect(verifyNotClipped(f).pass).toBe(true);
    const audio = recordAudio(f);
    expect(audio?.rmsDbfs).toBeCloseTo(-6, 1);
    expect(audio?.peak[1]).toBeCloseTo(Math.SQRT2 * 10 ** (-6 / 20), 3);
  });

  it('a truncated WAV fails with audio_invalid, and the record has no audio', async () => {
    const file = path.join(tmp.path, 'truncated.wav');
    writeTruncatedFloatWav(file, { sampleRate: SR, frames: FRAMES, channels: [silence, silence] }, FRAMES - 4800);
    const f = await factsFor(file, []);
    const check = verifyAudio(f);
    expect(check).toMatchObject({ pass: false, category: 'audio_invalid',
      measured: { frames: null, expectedFrames: FRAMES, sampleRate: null, channels: null, finite: null } });
    expect(check.message).toMatch(/truncated/);
    expect(recordAudio(f)).toBeNull();
    expect(verifyNotClipped(f)).toMatchObject({ pass: false, category: null, measured: {} });
  });

  it('a frame count other than blocks × block size fails', async () => {
    const f = await factsFor(wavOf('short.wav', sine(-20), { frames: FRAMES - 512 }), []);
    expect(verifyAudio(f)).toMatchObject({ pass: false, category: 'audio_invalid',
      measured: { frames: FRAMES - 512, expectedFrames: FRAMES } });
  });

  it('a wrong sample rate or channel count fails', async () => {
    const rate = await factsFor(wavOf('rate.wav', sine(-20), { sampleRate: 44100 }), []);
    expect(verifyAudio(rate)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { sampleRate: 44100 } });
    const mono = await factsFor(wavOf('mono.wav', sine(-20), { channels: 1 }), []);
    expect(verifyAudio(mono)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { channels: 1 } });
  });

  it('a NaN sample still fails', async () => {
    const f = await factsFor(wavOf('nan-empty.wav', withSampleAt(silence, 10, Number.NaN)), []);
    expect(verifyAudio(f)).toMatchObject({ pass: false, category: 'audio_invalid', measured: { finite: false } });
  });
});
