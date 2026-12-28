// SC-004 (latency and markers): specs/krate-demo-phase9/tasks.md T033, plan section 7.2 row `capture-latency.test.ts`
// (FR-036, FR-037, FR-050). Synthetic frame sequences with presentation timestamps and a known shift (the standard
// take's 40 ms between the nominal sample clock and video time), summarised by pass 1 (PD8) and verified by the pure
// functions of verify.ts. Video time is the frame's timestamp, never its index ÷ frameRate: the dropped-frame cases
// would read one or three frame periods of drift if it were.

import { describe, expect, it } from 'vitest';

import { CaptureRefusal } from '../../src/capture/errors.ts';
import { mapMarkers, recordLatency, summariseFrames, verifyLatency } from '../../src/capture/verify.ts';
import type { TakeFacts } from '../../src/capture/verify.ts';
import { LAYOUT, TAKE, frameStream, sampleAtVideoMs, takeFacts, takeSequence } from '../helpers/capture-frames.ts';
import type { Sequence } from '../helpers/capture-frames.ts';

const FRAME_MS = 1000 / TAKE.frameRate;

async function factsOf(sequence: Sequence): Promise<TakeFacts> {
  const summaries = await summariseFrames(frameStream(sequence.frames),
    { width: sequence.width, height: sequence.height });
  return takeFacts(sequence, summaries);
}

describe('SC-004 latency: offsets and the residual (FR-036)', () => {
  it('the computed offsets are exact to the frame: both equal the known shift, the residual is 0', async () => {
    const f = await factsOf(takeSequence());
    const latency = recordLatency(f);
    expect(latency).not.toBeNull();
    expect(latency?.preRollOffsetMs).toBeCloseTo(TAKE.latencyMs, 9);
    expect(latency?.postRollOffsetMs).toBeCloseTo(TAKE.latencyMs, 9);
    expect(latency?.residualMs).toBeCloseTo(0, 9);
    const check = verifyLatency(f);
    expect(check).toMatchObject({ name: 'latency', pass: true, category: null, bar: { maxMs: FRAME_MS } });
    expect(check.measured['residualMs']).toBeCloseTo(0, 9);
  });

  it('a post-roll slate 1 frame late passes (|residual| is one frame period, the bar)', async () => {
    const f = await factsOf(takeSequence({ postFirst: LAYOUT.postFirst + 1 }));
    expect(recordLatency(f)?.residualMs).toBeCloseTo(FRAME_MS, 9);
    expect(verifyLatency(f)).toMatchObject({ pass: true, category: null });
  });

  it('a post-roll slate 1 frame early passes too', async () => {
    const f = await factsOf(takeSequence({ postFirst: LAYOUT.postFirst - 1 }));
    expect(recordLatency(f)?.residualMs).toBeCloseTo(-FRAME_MS, 9);
    expect(verifyLatency(f)).toMatchObject({ pass: true, category: null });
  });

  it('a post-roll slate 2 frames off fails with latency_drift', async () => {
    for (const shift of [2, -2]) {
      const f = await factsOf(takeSequence({ postFirst: LAYOUT.postFirst + shift }));
      expect(recordLatency(f)?.residualMs).toBeCloseTo(shift * FRAME_MS, 9);
      const check = verifyLatency(f);
      expect(check).toMatchObject({ name: 'latency', pass: false, category: 'latency_drift' });
      expect(check.measured['residualMs']).toBeCloseTo(shift * FRAME_MS, 9);
    }
  });

  it.each([
    ['1 dropped frame (one timestamp gap)', [120]],
    ['3 dropped frames (three gaps)', [100, 120, 140]],
  ])('%s between the slates and no real shift passes with a residual of 0', async (_name, droppedBefore) => {
    const sequence = takeSequence({ droppedBefore });
    // The post-roll slate's frame index is still LAYOUT.postFirst; its timestamp carries every skipped slot.
    expect(sequence.timesMs[LAYOUT.postFirst]).toBeCloseTo((LAYOUT.postFirst + droppedBefore.length) * FRAME_MS, 9);
    const f = await factsOf(sequence);
    expect(recordLatency(f)?.residualMs).toBeCloseTo(0, 9);
    expect(verifyLatency(f)).toMatchObject({ pass: true, category: null });
  });

  it('a real 2-frame shift across a dropped frame fails with latency_drift', async () => {
    const sequence = takeSequence({ droppedBefore: [120], postFirst: LAYOUT.postFirst + 2 });
    const f0 = await factsOf(sequence);
    // The host drew the post-roll slate at the time frame 180 shows: the video shows it two frames later.
    const drawn = sampleAtVideoMs(sequence.timesMs[LAYOUT.postFirst] ?? 0);
    const postRoll = f0.slates.postRoll;
    if (postRoll === null) throw new Error('the standard take has a post-roll report');
    const f: TakeFacts = { ...f0, slates: { ...f0.slates, postRoll: { ...postRoll, drawnSample: drawn } } };
    expect(recordLatency(f)?.residualMs).toBeCloseTo(2 * FRAME_MS, 9);
    expect(verifyLatency(f)).toMatchObject({ pass: false, category: 'latency_drift' });
  });
});

describe('SC-004 markers: video time and frame index (FR-050)', () => {
  const marker = (sample: number, name = 'm'): { path: string; marker: string; sample: number } =>
    ({ path: '/segments/0/steps/1', marker: name, sample });

  it('a marker\'s video time is sample ÷ rate × 1000 + the pre-roll offset; its frame is the last at or before it',
    async () => {
      const f = await factsOf(takeSequence());
      const onFrame = f.content.startSample; // video time 1500 ms: frame 90 exactly
      const midFrame = onFrame + 400; // + 8.333 ms: still frame 90
      const [a, b] = mapMarkers(f, [marker(onFrame, 'a'), marker(midFrame, 'b')]);
      expect(a).toMatchObject({ path: '/segments/0/steps/1', marker: 'a', sample: onFrame, frameIndex: 90 });
      expect(a?.videoMs).toBeCloseTo((onFrame / TAKE.sampleRate) * 1000 + TAKE.latencyMs, 9);
      expect(b?.videoMs).toBeCloseTo((midFrame / TAKE.sampleRate) * 1000 + TAKE.latencyMs, 9);
      expect(b?.frameIndex).toBe(90);
    });

  it('across a gap: a marker in the dropped slot falls in the frame before the gap', async () => {
    const sequence = takeSequence({ droppedBefore: [120] });
    const f = await factsOf(sequence);
    // Frame 119 is at 1983.3 ms, frame 120 at 2016.7 ms (slot 121): video time 2000 ms lies in the gap.
    const sample = sampleAtVideoMs(2000);
    const [m] = mapMarkers(f, [marker(sample)]);
    expect(m?.videoMs).toBeCloseTo(2000, 9);
    expect(m?.frameIndex).toBe(119);
    // After the gap the index trails index ÷ frameRate by one frame: 2050 ms is frame 122 (slot 123), not 123.
    const [after] = mapMarkers(f, [marker(sampleAtVideoMs(2050))]);
    expect(after?.frameIndex).toBe(122);
  });

  it('a marker at either end of the content is kept; one outside it is refused outside_content', async () => {
    const f = await factsOf(takeSequence());
    expect(mapMarkers(f, [marker(f.content.startSample), marker(f.content.endSample)])).toHaveLength(2);
    for (const sample of [f.content.startSample - 1, f.content.endSample + 1]) {
      let thrown: unknown;
      try {
        mapMarkers(f, [marker(f.content.startSample), marker(sample, 'outside')]);
      } catch (error) {
        thrown = error;
      }
      expect(thrown).toBeInstanceOf(CaptureRefusal);
      expect((thrown as CaptureRefusal).name_).toBe('outside_content');
      expect((thrown as CaptureRefusal).message).toContain('outside');
    }
  });
});
