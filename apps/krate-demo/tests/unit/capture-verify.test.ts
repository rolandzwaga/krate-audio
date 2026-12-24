// SC-001's verification math, pure (specs/krate-demo-phase9/tasks.md T033; plan section 7.2 row
// `capture-verify.test.ts`, section 3.10's rules, section 4.1's per-check `measured` / `bar`): each `verify*` function
// on hand-built `TakeFacts`, each check's pass and fail edge, and the FR-037 count mismatch. Every result is also
// validated against the record schema's `$defs/check`, so its `measured` and `bar` have the shape the record needs.

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { beforeAll, describe, expect, it } from 'vitest';

import {
  recordSlates,
  slateRuns,
  summariseFrames,
  verifyCompleted,
  verifyDuration,
  verifyLatency,
  verifyReadable,
  verifySource,
  verifyStarted,
  verifyWindowKept,
} from '../../src/capture/verify.ts';
import type { CheckResult, FrameSummary, TakeFacts } from '../../src/capture/verify.ts';
import { LAYOUT, TAKE, frameStream, takeFacts, takeSequence } from '../helpers/capture-frames.ts';
import type { Sequence } from '../helpers/capture-frames.ts';

const schema = JSON.parse(fs.readFileSync(
  new URL('../../contracts/capture/capture-record.schema.json', import.meta.url), 'utf8')) as AnySchemaObject;
const ajv = new Ajv2020({ strict: true, allErrors: true });
ajv.addSchema(schema);
const validateCheck = ajv.compile({ $ref: 'urn:krate-demo:capture-record:v1#/$defs/check' });

/** The check, after asserting it is a record `check` (plan section 4.1). */
function shaped(check: CheckResult): CheckResult {
  const valid = validateCheck(check);
  expect(validateCheck.errors ?? [], JSON.stringify(check)).toEqual([]);
  expect(valid).toBe(true);
  return check;
}

async function summarise(sequence: Sequence): Promise<FrameSummary[]> {
  return summariseFrames(frameStream(sequence.frames), { width: sequence.width, height: sequence.height });
}

async function factsOf(sequence: Sequence): Promise<TakeFacts> {
  return takeFacts(sequence, await summarise(sequence));
}

let standard: TakeFacts;
beforeAll(async () => {
  standard = await factsOf(takeSequence());
});

describe('pass 1 summaries of the standard take (PD8)', () => {
  it('one summary per frame; the slates found with the take\'s token where drawn; diff null only for frame 0',
    () => {
      expect(standard.frames).toHaveLength(LAYOUT.total);
      expect(standard.frames[0]?.diff).toBeNull();
      expect(standard.frames.slice(1).every((s) => typeof s.diff === 'number')).toBe(true);
      const runs = slateRuns(standard);
      expect(runs.preRoll).toMatchObject({ firstFrame: 30, lastFrame: 59, consecutiveFrames: 30 });
      expect(runs.postRoll).toMatchObject({ firstFrame: 180, lastFrame: 209, consecutiveFrames: 30 });
      expect(runs.preRoll?.hit).toMatchObject({ found: true, token: TAKE.token, position: { x: 0, y: 0 },
        size: { width: TAKE.width, height: TAKE.height } });
      expect(standard.frames.some((s) => s.uniform)).toBe(false);
    });

  it('the record\'s slates: frames, video times, offsets, sizes, never a position', () => {
    const slates = recordSlates(standard);
    expect(slates.preRoll).toMatchObject({ slateId: 1, firstFrame: 30, lastFrame: 59, consecutiveFrames: 30,
      size: { width: TAKE.width, height: TAKE.height }, hostReason: null });
    expect(slates.preRoll?.firstFrameMs).toBeCloseTo(500, 9);
    expect(slates.preRoll?.offsetMs).toBeCloseTo(TAKE.latencyMs, 9);
    expect(slates.postRoll).toMatchObject({ slateId: 2, firstFrame: 180, consecutiveFrames: 30 });
    expect(JSON.stringify(slates)).not.toMatch(/"(x|y|position)"/);
  });

  it('a pass-1 frame of the wrong size is an error', async () => {
    await expect(summariseFrames(frameStream([new Uint8Array(10)]), { width: TAKE.width, height: TAKE.height }))
      .rejects.toThrow(/frame 0/);
  });
});

describe('verification 1, started (FR-040)', () => {
  it('passes with the start delay recorded, also exactly at startTimeoutMs', () => {
    expect(shaped(verifyStarted(standard))).toMatchObject({ name: 'started', pass: true, category: null,
      measured: { startDelayMs: 400 }, bar: { startTimeoutMs: 10000 } });
    const edge = { ...standard, recorder: { ...standard.recorder, startDelayMs: 10000 } };
    expect(shaped(verifyStarted(edge)).pass).toBe(true);
  });

  it('no first frame fails with recorder_start_timeout', () => {
    const f = { ...standard, recorder: { ...standard.recorder, startDelayMs: null, firstFrameAtMs: null } };
    expect(shaped(verifyStarted(f))).toMatchObject({ pass: false, category: 'recorder_start_timeout',
      measured: { startDelayMs: null } });
    const late = { ...standard, recorder: { ...standard.recorder, startDelayMs: 10001 } };
    expect(shaped(verifyStarted(late))).toMatchObject({ pass: false, category: 'recorder_start_timeout' });
  });
});

describe('verification 2, source (FR-041)', () => {
  it('passes: both slates for 30 frames, the first within the bound, no uniform frame', () => {
    const check = shaped(verifySource(standard));
    expect(check).toMatchObject({ name: 'source', pass: true, category: null,
      measured: { preConsecutive: 30, postConsecutive: 30, uniformFrames: 0 },
      bar: { minConsecutive: 28, firstWithinMs: 2000 } });
    expect(check.measured['preFirstMs']).toBeCloseTo(500, 9);
  });

  it('(a) holdFrames - 2 consecutive frames pass, one fewer fails with slate_not_found', async () => {
    const edge = shaped(verifySource(await factsOf(takeSequence({ preFrames: 28, postFrames: 28 }))));
    expect(edge).toMatchObject({ pass: true, measured: { preConsecutive: 28, postConsecutive: 28 } });
    const short = shaped(verifySource(await factsOf(takeSequence({ postFrames: 27 }))));
    expect(short).toMatchObject({ pass: false, category: 'slate_not_found', measured: { postConsecutive: 27 } });
  });

  it('(a) a foreign token is not this take\'s slate: slate_not_found', async () => {
    const f = await factsOf(takeSequence({ pre: { token: 0x0badf00d }, post: { token: 0x0badf00d } }));
    expect(shaped(verifySource(f))).toMatchObject({ pass: false, category: 'slate_not_found',
      measured: { preConsecutive: 0, postConsecutive: 0, preFirstMs: null, uniformFrames: null } });
  });

  it('(a) a missing post-roll slate fails with slate_not_found', async () => {
    const f = await factsOf(takeSequence({ post: null }));
    expect(shaped(verifySource(f))).toMatchObject({ pass: false, category: 'slate_not_found',
      measured: { preConsecutive: 30, postConsecutive: 0 } });
  });

  it('(b) the pre-roll slate\'s first frame exactly at the bound passes; one frame period later is slate_late',
    async () => {
      // slateLeadMs 500 + 500 (stats period) + slateMarginMs 1000 = 2000 ms: frame 120 at 60 fps.
      const atBound = shaped(verifySource(await factsOf(takeSequence({ preFirst: 120, postFirst: 250 }))));
      expect(atBound.pass).toBe(true);
      expect(atBound.measured['preFirstMs']).toBeCloseTo(2000, 9);
      const late = shaped(verifySource(await factsOf(takeSequence({ preFirst: 121, postFirst: 250 }))));
      expect(late).toMatchObject({ pass: false, category: 'slate_late' });
      expect(late.measured['preFirstMs']).toBeCloseTo(2000 + 1000 / 60, 9);
    });

  it('(b) the bound is measured from the file\'s frame 0, not from time 0', async () => {
    const sequence = takeSequence({ preFirst: 120, postFirst: 250 });
    const shifted = { ...sequence, timesMs: sequence.timesMs.map((t) => t + 700) };
    expect(shaped(verifySource(await factsOf(shifted))).pass).toBe(true);
  });

  it('(c) one uniform frame between the slates fails with content_uniform; uniform frames outside them do not',
    async () => {
      const between = [
        { count: 60, frame: { kind: 'content' } as const },
        { count: 1, frame: { kind: 'uniform', value: 128 } as const },
        { count: 59, frame: { kind: 'content' } as const },
      ];
      const one = shaped(verifySource(await factsOf(takeSequence({ between }))));
      expect(one).toMatchObject({ pass: false, category: 'content_uniform', measured: { uniformFrames: 1 } });

      const allUniform = [{ count: 120, frame: { kind: 'uniform', value: 90 } as const }];
      const all = shaped(verifySource(await factsOf(takeSequence({ between: allUniform }))));
      expect(all).toMatchObject({ pass: false, category: 'content_uniform', measured: { uniformFrames: 120 } });

      // Uniform frames before the pre-roll slate and after the post-roll slate are outside FR-041 (c)'s interval.
      const sequence = takeSequence();
      const flat = new Uint8Array(TAKE.width * TAKE.height).fill(128);
      const frames = sequence.frames.map((frame, i) => (i < LAYOUT.preFirst || i >= 210 ? flat : frame));
      const outside = shaped(verifySource(await factsOf({ ...sequence, frames })));
      expect(outside).toMatchObject({ pass: true, measured: { uniformFrames: 0 } });
    });

  it('(c) a frame within ±2 of its mean is uniform, one pixel 3 away is not', async () => {
    const sequence = takeSequence();
    const near = new Uint8Array(TAKE.width * TAKE.height).fill(100);
    near[5] = 102;
    near[6] = 98;
    const far = new Uint8Array(TAKE.width * TAKE.height).fill(100);
    far[7] = 103; // mean ≈ 100.0003: 103 is more than 2 above it, and no pixel is below it by 2
    const low = new Uint8Array(TAKE.width * TAKE.height).fill(100);
    low[7] = 97; // the same on the other side
    const frames = sequence.frames.map((frame, i) => (i === 100 ? near : i === 101 ? far : i === 102 ? low : frame));
    const summaries = await summarise({ ...sequence, frames });
    expect(summaries[100]?.uniform).toBe(true);
    expect(summaries[101]?.uniform).toBe(false);
    expect(summaries[102]?.uniform).toBe(false);
  });
});

describe('verification 4, completed (FR-043)', () => {
  it('passes after q with exit 0, progress=end, unkilled, the host session still open', () => {
    expect(shaped(verifyCompleted(standard))).toMatchObject({ name: 'completed', pass: true, category: null,
      measured: { exitCode: 0, progressEnded: true, killed: false, hostOutcome: null }, bar: {} });
  });

  it.each([
    ['exit 1', { exitCode: 1 }, 'recorder_exited'],
    ['no progress=end', { progressEnded: false }, 'recorder_exited'],
    ['no exit code (ended by a signal)', { exitCode: null }, 'recorder_exited'],
    ['killed after the quit grace', { killed: true, exitCode: null, progressEnded: false }, 'recorder_killed'],
  ] as const)('%s fails with %s', (_name, recorder, category) => {
    const f = { ...standard, recorder: { ...standard.recorder, ...recorder } };
    expect(shaped(verifyCompleted(f))).toMatchObject({ pass: false, category });
  });

  it('a host session that ended during the take fails with host_failed', () => {
    const f: TakeFacts = { ...standard, hostOutcome: 'crashed' };
    expect(shaped(verifyCompleted(f))).toMatchObject({ pass: false, category: 'host_failed',
      measured: { hostOutcome: 'crashed' } });
  });
});

describe('verification 5, readable (FR-044, FR-037)', () => {
  const facts = (): Extract<TakeFacts['stream'], { ok: true }>['facts'] => {
    if (!standard.stream.ok) throw new Error('the standard take is readable');
    return standard.stream.facts;
  };

  it('passes: h264, yuv444p, the configured size, 60/1, every count equal, no drop', () => {
    expect(shaped(verifyReadable(standard))).toMatchObject({ name: 'readable', pass: true, category: null,
      measured: { codec: 'h264', pixFmt: 'yuv444p', width: 128, height: 80, frameRate: '60/1', frames: 220,
        dropRatio: 0 },
      bar: { width: 128, height: 80, frameRate: 60, maxDropRatio: 0.001 } });
  });

  it('ffprobe failing fails with output_unreadable', () => {
    const f: TakeFacts = { ...standard, stream: { ok: false, error: 'ffprobe exit status 1' } };
    const check = shaped(verifyReadable(f));
    expect(check).toMatchObject({ pass: false, category: 'output_unreadable',
      measured: { codec: null, pixFmt: null, width: null, height: null, frameRate: null } });
    expect(check.message).toContain('ffprobe exit status 1');
  });

  it.each([
    ['a size other than videoSize', { width: 130 }],
    ['another codec', { codecName: 'hevc' }],
    ['another pixel format', { pixFmt: 'yuv420p' }],
    ['another frame rate', { avgFrameRate: '30/1' }],
    ['nb_read_frames unlike the pipe count', { nbReadFrames: 221 }],
    ['a second video stream', { videoStreams: 2 }],
  ])('%s fails with output_unreadable', (_name, change) => {
    const f: TakeFacts = { ...standard, stream: { ok: true, facts: { ...facts(), ...change } } };
    expect(shaped(verifyReadable(f))).toMatchObject({ pass: false, category: 'output_unreadable' });
  });

  it('FR-037: a FrameSource count different from the timestamp count fails with output_unreadable', () => {
    // The decode pipe yielded one frame fewer than ffprobe's timestamps and nb_read_frames.
    const f: TakeFacts = { ...standard, frames: standard.frames.slice(0, -1) };
    const check = shaped(verifyReadable(f));
    expect(check).toMatchObject({ pass: false, category: 'output_unreadable' });
    expect(check.message).toMatch(/219/);
    const fewerTimes: TakeFacts = { ...standard, frameTimesMs: standard.frameTimesMs.slice(0, -1) };
    expect(shaped(verifyReadable(fewerTimes))).toMatchObject({ pass: false, category: 'output_unreadable' });
    const recorder: TakeFacts = { ...standard, recorder: { ...standard.recorder, frames: 219 } };
    expect(shaped(verifyReadable(recorder))).toMatchObject({ pass: false, category: 'output_unreadable' });
  });

  it('a drop ratio of 0.1 % passes, 0.2 % fails with frames_dropped', () => {
    // 999 written + 1 dropped = 0.001 exactly; 998 + 2 = 0.002.
    const withCounts = (frames: number, dropFrames: number): TakeFacts => ({
      ...standard,
      recorder: { ...standard.recorder, frames, dropFrames },
      stream: { ok: true, facts: { ...facts(), nbReadFrames: frames } },
      frames: Array.from({ length: frames }, (_, i) => standard.frames[i % standard.frames.length] as FrameSummary),
      frameTimesMs: Array.from({ length: frames }, (_, i) => (i * 1000) / 60),
    });
    const edge = shaped(verifyReadable(withCounts(999, 1)));
    expect(edge).toMatchObject({ pass: true, measured: { dropRatio: 0.001 } });
    const over = shaped(verifyReadable(withCounts(998, 2)));
    expect(over).toMatchObject({ pass: false, category: 'frames_dropped', measured: { dropRatio: 0.002 } });
  });
});

describe('verification 6, duration (FR-045)', () => {
  // The standard take: first frame at 1000 ms, q and the exit at 4667 ms, start delay 400 ms, 220 frames at 60 fps.
  const elapsed = 3667;

  it('passes inside [lo, hi] with lo and hi in the measured values', () => {
    const check = shaped(verifyDuration(standard));
    expect(check).toMatchObject({ name: 'duration', pass: true, category: null, measured: { frames: 220 },
      bar: { tolerance: 0.005 } });
    expect(check.measured['lo']).toBeCloseTo(elapsed * 0.06 * 0.995, 9);
    expect(check.measured['hi']).toBeCloseTo((elapsed + 400) * 0.06 * 1.005, 9);
  });

  const withFrames = (frames: number): TakeFacts => {
    if (!standard.stream.ok) throw new Error('the standard take is readable');
    return { ...standard, stream: { ok: true, facts: { ...standard.stream.facts, nbReadFrames: frames } } };
  };

  it('a frame count at lo passes; 1 % below lo fails with duration_implausible', () => {
    const lo = elapsed * 0.06 * 0.995;
    expect(shaped(verifyDuration(withFrames(Math.ceil(lo)))).pass).toBe(true);
    expect(shaped(verifyDuration(withFrames(Math.floor(lo * 0.99))))).toMatchObject({ pass: false,
      category: 'duration_implausible' });
  });

  it('the frames recorded between q and the exit count: hi moves with the exit, lo does not (A-13)', () => {
    const lagMs = 500;
    const hi = (elapsed + 400 + lagMs) * 0.06 * 1.005;
    const lagged = (frames: number): TakeFacts => {
      const f = withFrames(frames);
      return { ...f, recorder: { ...f.recorder, exitAtMs: Number(f.recorder.quitAtMs) + lagMs } };
    };
    expect(shaped(verifyDuration(lagged(Math.floor(hi)))).pass).toBe(true);
    expect(shaped(verifyDuration(lagged(Math.floor(hi) + 1)))).toMatchObject({ pass: false,
      category: 'duration_implausible' });
    expect(shaped(verifyDuration(lagged(220))).measured['lo']).toBeCloseTo(elapsed * 0.06 * 0.995, 9);
  });

  it('a frame count above hi fails with duration_implausible', () => {
    const hi = (elapsed + 400) * 0.06 * 1.005;
    expect(shaped(verifyDuration(withFrames(Math.floor(hi)))).pass).toBe(true);
    expect(shaped(verifyDuration(withFrames(Math.floor(hi) + 1)))).toMatchObject({ pass: false,
      category: 'duration_implausible' });
  });
});

describe('latency (FR-036): pass and fail edge', () => {
  it('a residual of exactly one frame period passes, beyond it fails; not run without a post-roll slate',
    async () => {
      expect(shaped(verifyLatency(await factsOf(takeSequence({ postFirst: 181 }))))).toMatchObject({ pass: true });
      expect(shaped(verifyLatency(await factsOf(takeSequence({ postFirst: 182 })))))
        .toMatchObject({ pass: false, category: 'latency_drift' });
      const missing = shaped(verifyLatency(await factsOf(takeSequence({ post: null }))));
      expect(missing).toMatchObject({ pass: false, category: null, measured: {} });
      expect(missing.message).toMatch(/^not run: /);
    });

  it('a pre-roll slate the host reported ok: false has no offset: not run', () => {
    const pre = standard.slates.preRoll;
    if (pre === null) throw new Error('the standard take has a pre-roll report');
    const f: TakeFacts = { ...standard, slates: { ...standard.slates,
      preRoll: { ...pre, ok: false, reason: 'compositor_failed', drawnSample: null, removedSample: null } } };
    expect(shaped(verifyLatency(f))).toMatchObject({ pass: false, category: null });
    expect(recordSlates(f).preRoll).toMatchObject({ offsetMs: null, hostReason: 'compositor_failed' });
  });
});

describe('window kept (FR-047, FR-035)', () => {
  it('passes: open, visible, the same size and rectangle, the slates where they belong', () => {
    expect(shaped(verifyWindowKept(standard))).toMatchObject({ name: 'window_kept', pass: true, category: null,
      measured: { sizeStart: { width: 128, height: 80 }, sizeFinish: { width: 128, height: 80 }, visibleFinish: true,
        movedBetween: false, slateMoved: false }, bar: {} });
  });

  it('editor.closed, finish open false or visible false fail with window_closed', () => {
    const finish = standard.window.finish;
    if (finish === null) throw new Error('the standard take has a finish snapshot');
    const cases: TakeFacts[] = [
      { ...standard, window: { ...standard.window, editorClosed: true } },
      { ...standard, window: { ...standard.window, finish: { ...finish, open: false } } },
      { ...standard, window: { ...standard.window, finish: { ...finish, visible: false } } },
      { ...standard, window: { ...standard.window, finishMeasurement: { found: false, matches: 0 } } },
    ];
    for (const f of cases) expect(shaped(verifyWindowKept(f))).toMatchObject({ pass: false, category: 'window_closed' });
    const hidden = shaped(verifyWindowKept(cases[2] as TakeFacts));
    expect(hidden.measured['visibleFinish']).toBe(false);
  });

  it('a finish window.info of another size or scale fails with window_resized', () => {
    const finish = standard.window.finish;
    if (finish === null) throw new Error('the standard take has a finish snapshot');
    const wider: TakeFacts = { ...standard, window: { ...standard.window, finish: { ...finish, width: 140 } } };
    expect(shaped(verifyWindowKept(wider))).toMatchObject({ pass: false, category: 'window_resized',
      measured: { sizeFinish: { width: 140, height: 80 } } });
    const scaled: TakeFacts = { ...standard, window: { ...standard.window, finish: { ...finish, contentScale: 1.25 } } };
    expect(shaped(verifyWindowKept(scaled))).toMatchObject({ pass: false, category: 'window_resized' });
  });

  it('a finish measurement at another position fails with window_moved, at another size window_resized', () => {
    const m = standard.window.startMeasurement;
    const client = m.client;
    if (client === undefined) throw new Error('the standard take measured a client rectangle');
    const moved: TakeFacts = { ...standard, window: { ...standard.window,
      finishMeasurement: { ...m, client: { ...client, x: client.x + 1 } } } };
    expect(shaped(verifyWindowKept(moved))).toMatchObject({ pass: false, category: 'window_moved',
      measured: { movedBetween: true } });
    const resized: TakeFacts = { ...standard, window: { ...standard.window,
      finishMeasurement: { ...m, client: { ...client, h: client.h + 2 } } } };
    expect(shaped(verifyWindowKept(resized))).toMatchObject({ pass: false, category: 'window_resized' });
  });

  it('a post-roll slate shifted inside the frame fails with window_moved (slateMoved)', async () => {
    const f = await factsOf(takeSequence({ post: { token: TAKE.token, x: 4, y: 0 } }));
    expect(slateRuns(f).postRoll?.hit.position).toEqual({ x: 4, y: 0 });
    expect(shaped(verifyWindowKept(f))).toMatchObject({ pass: false, category: 'window_moved',
      measured: { slateMoved: true, movedBetween: false } });
  });

  it('a post-roll slate of another size fails with window_resized', async () => {
    const f = await factsOf(takeSequence({ post: { token: TAKE.token, width: 112, height: 70 } }));
    expect(slateRuns(f).postRoll?.hit.size).toEqual({ width: 112, height: 70 });
    expect(shaped(verifyWindowKept(f))).toMatchObject({ pass: false, category: 'window_resized',
      measured: { slateMoved: true } });
  });

  it('a pre-roll slate that does not cover the frame fails with window_moved', async () => {
    const f = await factsOf(takeSequence({ pre: { token: TAKE.token, x: 4, y: 0 } }));
    expect(shaped(verifyWindowKept(f))).toMatchObject({ pass: false, category: 'window_moved' });
  });
});
