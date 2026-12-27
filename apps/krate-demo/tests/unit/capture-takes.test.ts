// SC-001's 19 controller cases (7 passing, 12 injected), FR-037's short decode and the two-failure ordering case, each
// through the capture controller with the fakes (specs/krate-demo-phase9/spec.md SC-001, FR-037, FR-053; plan.md
// section 3.12, section 7.2 row `capture-takes.test.ts`; tasks.md T040). Every take runs on vitest fake timers over the
// in-memory fake host (T030), the fake recorder (T031) and the fake capture tools (T035); the recording the fakes
// "decode" is a synthetic luma sequence (T033) built from what the take did: each slate is on screen from its
// `slate.drawn` sample to its removal, mapped to frames through the recorder's first frame, so latency and placement are
// the controller's own. The host WAV is a synthetic float file (T015) written when the fake host stops the loop.
//
// The harness lives in tests/helpers/capture-rig.ts (specs/krate-demo-phase10/plan.md PD8; tasks.md T020), which the
// engine's tests share.

import { afterEach, beforeEach, describe, expect, it } from 'vitest';

import { check, contentOf, expectCompleted, expectFailed, fakeClock, finishTake, FIRST_REPORT_MS, FPS, fullTake, RATE,
  releaseRig, rig, startFails, startTake, useRigTimers } from '../helpers/capture-rig.ts';
import { piecewise, sine, withSampleAt, writeFloatWav, writeTruncatedFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p9-takes-');

beforeEach(() => {
  useRigTimers();
});

afterEach(async () => {
  const { leftRecorders, state } = await releaseRig();
  // No fake process is left unexited after a case (tasks.md T040).
  expect(leftRecorders).toBe(0);
  expect(state === undefined || state.fake.spawns.length === 0 || state.hostExited).toBe(true);
});

// ---- SC-001 ------------------------------------------------------------------------------------------------------------

describe('verification 1: the recorder started (FR-040)', () => {
  it('passes with the first frame recorded', async () => {
    const r = await rig(temp.path);
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'started').measured).toEqual({ startDelayMs: FIRST_REPORT_MS });
  });

  it('no first frame within startTimeoutMs fails recorder_start_timeout', async () => {
    const r = await rig(temp.path, { recorder: { zeroFrameReports: 1_000_000 } });
    const record = await startFails(r, r.request({ startTimeoutMs: 2000 }));
    expectFailed(record, 'recorder_start_timeout', 'started');
    expect(record.recorder.frames).toBe(0);
  });
});

describe('verification 2: the source shows both slates (FR-041)', () => {
  it('passes', async () => {
    const r = await rig(temp.path);
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'source').pass).toBe(true);
    expect(record.slates.preRoll?.consecutiveFrames).toBe(30);
    expect(record.slates.postRoll?.consecutiveFrames).toBeGreaterThanOrEqual(28);
  });

  it('passes with the pre-roll slate\'s first frame exactly at the bound', async () => {
    const r = await rig(temp.path, { video: { preFirstAtMs: 2000 } });
    const record = await fullTake(r);
    expectCompleted(record);
    const measured = check(record, 'source').measured as { preFirstMs: number };
    expect(measured.preFirstMs).toBeCloseTo(2000, 9);
    expect(check(record, 'source').bar).toEqual({ minConsecutive: 28, firstWithinMs: 2000 });
  });

  it('a foreign token fails slate_not_found', async () => {
    const r = await rig(temp.path, { video: { preToken: 0x0badf00d } });
    expectFailed(await fullTake(r), 'slate_not_found', 'source');
  });

  it('a missing post-roll slate fails slate_not_found', async () => {
    const r = await rig(temp.path, { video: { postSlate: false } });
    const record = await fullTake(r);
    expectFailed(record, 'slate_not_found', 'source');
    expect(check(record, 'source').message).toContain('post-roll');
  });

  it('the pre-roll slate\'s first frame one frame period past the bound fails slate_late', async () => {
    const r = await rig(temp.path, { video: { preFirstAtMs: 2000 + 1000 / FPS } });
    expectFailed(await fullTake(r), 'slate_late', 'source');
  });

  it('a uniform editor between the slates fails content_uniform', async () => {
    const r = await rig(temp.path, { video: { uniformBetween: true } });
    expectFailed(await fullTake(r), 'content_uniform', 'source');
  });
});

describe('verification 3: the host WAV (FR-042)', () => {
  it('passes with audible intervals', async () => {
    const r = await rig(temp.path);
    const started = await startTake(r);
    const s = started.contentStartSample;
    const record = await finishTake(r, contentOf(started, {
      audibleIntervals: [{ startSample: s + RATE, endSample: s + 3 * RATE }],
    }));
    expectCompleted(record);
    expect(check(record, 'audio').measured).toMatchObject({ finite: true, quietWindows: 0 });
    expect(record.audio?.channels).toBe(2);
  });

  it('a truncated WAV fails audio_invalid', async () => {
    const r = await rig(temp.path, {
      wav: (file, frames) => {
        writeTruncatedFloatWav(file, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] }, frames - 4800);
      },
    });
    const record = await fullTake(r);
    expectFailed(record, 'audio_invalid', 'audio');
  });

  it('one 50 ms window at -61 dBFS inside an audible interval fails audio_invalid', async () => {
    let start = 0;
    const quiet = (): ChannelGenerator => {
      const from = start + RATE + 4 * 2400;
      return piecewise([{ until: from, gen: sine(-20) }, { until: from + 2400, gen: sine(-61) }, { until: Infinity,
        gen: sine(-20) }]);
    };
    const r = await rig(temp.path, {
      wav: (file, frames) => {
        writeFloatWav(file, { sampleRate: RATE, frames, channels: [quiet(), quiet()] });
      },
    });
    const started = await startTake(r);
    start = started.contentStartSample;
    const record = await finishTake(r, contentOf(started, {
      audibleIntervals: [{ startSample: start + RATE, endSample: start + 3 * RATE }],
    }));
    expectFailed(record, 'audio_invalid', 'audio');
    expect(check(record, 'audio').measured).toMatchObject({ quietWindows: 1 });
  });

  // Phase 18 SC-012a: `soundExpected` reaches the check through the controller's own facts.
  const silence: ChannelGenerator = () => 0;
  const silentWav = (file: string, frames: number): void => {
    writeFloatWav(file, { sampleRate: RATE, frames, channels: [silence, silence] });
  };

  it('sound expected and a silent WAV fails audio_invalid', async () => {
    const r = await rig(temp.path, { wav: silentWav });
    const record = await fullTake(r, undefined, { audibleIntervals: [], soundExpected: true });
    expectFailed(record, 'audio_invalid', 'audio');
    expect(check(record, 'audio').message).toContain('no 50 ms window inside the content');
  });

  it('sound expected and one loud 50 ms window passes', async () => {
    let start = 0;
    const r = await rig(temp.path, {
      wav: (file, frames) => {
        const from = start + 5 * RATE;
        const one = piecewise([{ until: from, gen: silence }, { until: from + 2400, gen: sine(-20) },
          { until: Infinity, gen: silence }]);
        writeFloatWav(file, { sampleRate: RATE, frames, channels: [one, one] });
      },
    });
    const started = await startTake(r);
    start = started.contentStartSample;
    const record = await finishTake(r, contentOf(started, { audibleIntervals: [], soundExpected: true }));
    expectCompleted(record);
    expect(check(record, 'audio').message).toMatch(/audible where expected$/);
  });

  it('a silent WAV completes when no sound is expected', async () => {
    const r = await rig(temp.path, { wav: silentWav });
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'audio').message).toMatch(/every sample finite$/);
  });
});

describe('verification 4: the recorder completed (FR-043)', () => {
  it('passes', async () => {
    const r = await rig(temp.path);
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'completed').measured).toEqual({ exitCode: 0, progressEnded: true, killed: false,
      hostOutcome: null });
  });

  it('FFmpeg exiting 1 before q fails recorder_exited', async () => {
    const r = await rig(temp.path, { recorder: { exitAtMs: 3000, exitCode: 1 } });
    const record = await fullTake(r);
    expectFailed(record, 'recorder_exited', 'recording');
    expect(record.recorder.exitCode).toBe(1);
  });
});

describe('verification 5: the output is readable (FR-044)', () => {
  it('passes', async () => {
    const r = await rig(temp.path);
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'readable').measured).toMatchObject({ codec: 'h264', pixFmt: 'yuv444p', width: 128,
      height: 80, frameRate: '60/1', dropRatio: 0 });
  });

  it('ffprobe failing fails output_unreadable', async () => {
    const r = await rig(temp.path, { facts: 'fail' });
    expectFailed(await fullTake(r), 'output_unreadable', 'readable');
  });

  it('a size other than videoSize fails output_unreadable', async () => {
    const r = await rig(temp.path, { facts: { width: 130 } });
    const record = await fullTake(r);
    expectFailed(record, 'output_unreadable', 'readable');
    expect(check(record, 'readable').message).toContain('size 130 x 80');
  });

  it('a dropped-frame ratio of 0.2 % fails frames_dropped', async () => {
    const r = await rig(temp.path, { recorder: { dropFrames: () => 1 } });
    const record = await fullTake(r);
    expectFailed(record, 'frames_dropped', 'readable');
    const { dropRatio } = check(record, 'readable').measured as { dropRatio: number };
    expect(dropRatio).toBeGreaterThan(0.0015);
    expect(dropRatio).toBeLessThan(0.0025);
  });
});

describe('verification 6: the duration is plausible (FR-045)', () => {
  it('passes', async () => {
    const r = await rig(temp.path);
    const record = await fullTake(r);
    expectCompleted(record);
    const { frames, lo, hi } = check(record, 'duration').measured as { frames: number; lo: number; hi: number };
    expect(frames).toBeGreaterThanOrEqual(lo);
    expect(frames).toBeLessThanOrEqual(hi);
  });

  it('a frame count 1 % below the lower bound fails duration_implausible', async () => {
    // The controller's clock runs 1/(0.995 x 0.99) as fast as the recorder's 60 fps: the recorded span reads 1.5 %
    // longer, so the frames the recorder counted fall 1 % below FR-045's lower bound (and agree with every other count).
    const k = 1 / (0.995 * 0.99);
    const r = await rig(temp.path, { clock: { ...fakeClock, now: () => performance.now() * k } });
    const record = await fullTake(r);
    expectFailed(record, 'duration_implausible', 'duration');
    const { frames, lo } = check(record, 'duration').measured as { frames: number; lo: number };
    expect(frames / lo).toBeGreaterThan(0.98);
    expect(frames / lo).toBeLessThan(0.995);
    expect(check(record, 'readable').pass).toBe(true);
  });
});

// ---- FR-037 and FR-053 -------------------------------------------------------------------------------------------------

describe('frame counts and the category order', () => {
  it('a decode one frame short of the timestamps fails output_unreadable (FR-037)', async () => {
    const r = await rig(temp.path, { withholdLast: true });
    const record = await fullTake(r);
    expectFailed(record, 'output_unreadable', 'readable');
    expect(check(record, 'readable').message).toContain('frame counts differ');
  });

  it('two failing checks are both listed and the category is the earlier one (FR-053)', async () => {
    const r = await rig(temp.path, {
      video: { postShiftFrames: 2 },
      wav: (file, frames) => {
        writeFloatWav(file, { sampleRate: RATE, frames, channels: [withSampleAt(sine(-20), 1000, Number.NaN),
          sine(-20)] });
      },
    });
    const record = await fullTake(r);
    expect(record.failures.map((f) => [f.check, f.category])).toEqual([['audio', 'audio_invalid'],
      ['latency', 'latency_drift']]);
    expect(record.category).toBe('audio_invalid');
    expect(record.outcome).toBe('failed');
  });
});
