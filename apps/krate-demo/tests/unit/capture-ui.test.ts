// SC-019 (UI updates reach the recording): specs/krate-demo-phase9/tasks.md T033, plan section 7.2 row
// `capture-ui.test.ts` (FR-048, FR-020's settle refusal; PD8's two passes). Synthetic sequences of the standard take:
// the pre-roll slate ends at frame 59, so F = 60 and the noise threshold is read over pairs (j - 1, j) with
// j - 1 >= 61 up to the content start (frame 90, 1500 ms: 28 pairs by default). A visible change at sample s is looked
// for in [t, t + uiResponseMs], t = s ÷ rate + the pre-roll offset. The cases set uiResponseMs to 200 ms (12 frames), so
// changes 20 frames apart inside the one-second content each have a window of their own.

import { describe, expect, it } from 'vitest';

import { settleTooShort } from '../../src/capture/configuration.ts';
import { measureUiChanges, summariseFrames, verifyUiUpdates } from '../../src/capture/verify.ts';
import type { TakeFacts, UiPass } from '../../src/capture/verify.ts';
import {
  LAYOUT,
  TAKE,
  TAKE_CONFIGURATION,
  countChanged,
  frameStream,
  sampleAtVideoMs,
  takeFacts,
  takeSequence,
} from '../helpers/capture-frames.ts';
import type { FrameKind, Sequence } from '../helpers/capture-frames.ts';

const AREA = TAKE.width * TAKE.height;
const RESPONSE_MS = 200;
/** Noise below the change tolerance: every pixel moves by at most 1, so no pair differs by more than 2. */
const QUIET_NOISE = { amplitude: 1, seed: 7 } as const;

async function factsOf(sequence: Sequence, changesAt: readonly number[] = []): Promise<TakeFacts> {
  const summaries = await summariseFrames(frameStream(sequence.frames),
    { width: sequence.width, height: sequence.height });
  const f = takeFacts(sequence, summaries);
  // Each visible change at the time its frame index shows under the standard latency.
  return {
    ...f,
    configuration: { ...f.configuration, uiResponseMs: RESPONSE_MS },
    visibleChanges: changesAt.map((i, k) => ({ sample: sampleAtVideoMs(sequence.timesMs[i] ?? 0),
      label: `change ${String(k)}` })),
  };
}

async function uiOf(sequence: Sequence, f: TakeFacts): Promise<{ pass2: UiPass; opened: number }> {
  let opened = 0;
  const pass2 = await measureUiChanges(f, () => {
    opened += 1;
    return frameStream(sequence.frames);
  });
  return { pass2, opened };
}

describe('SC-019 visible changes reach the recording (FR-048)', () => {
  it('a sequence whose editor changes 5 frames after each visible change passes', async () => {
    const sequence = takeSequence({ noise: QUIET_NOISE,
      changes: [{ at: 105, pixels: 1000 }, { at: 125, pixels: 1000 }, { at: 145, pixels: 1000 }] });
    const f = await factsOf(sequence, [100, 120, 140]);
    const { pass2 } = await uiOf(sequence, f);
    expect(pass2.changes.map((c) => c.maxDiff)).toEqual([1000, 1000, 1000]);
    expect(pass2.changes.map((c) => c.referenceFrame)).toEqual([98, 118, 138]);
    expect(pass2.changes[0]?.label).toBe('change 0');
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ name: 'ui_updates', pass: true, category: null,
      measured: { threshold: 0, pairs: 27, seen: 3, missed: 0 }, bar: { minPairs: 15, responseMs: RESPONSE_MS } });
  });

  it('a sequence frozen after the second visible change (the same frame repeated) fails with ui_not_updating',
    async () => {
      const between: { count: number; frame: FrameKind }[] = [
        { count: 126 - 60, frame: { kind: 'content' } },
        { count: 180 - 126, frame: { kind: 'frozen' } },
      ];
      const sequence = takeSequence({ noise: QUIET_NOISE, between,
        changes: [{ at: 105, pixels: 1000 }, { at: 125, pixels: 1000 }, { at: 145, pixels: 1000 }] });
      expect(sequence.frames[150]).toEqual(sequence.frames[126]);
      const f = await factsOf(sequence, [100, 120, 140]);
      const { pass2 } = await uiOf(sequence, f);
      expect(pass2.changes.map((c) => c.maxDiff)).toEqual([1000, 1000, 0]);
      expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: false, category: 'ui_not_updating',
        measured: { seen: 2, missed: 1 } });
    });

  it('the threshold is the largest difference over the settle pairs of a noisy sequence; a change below it fails, '
    + 'above it passes', async () => {
    // Noise from F + 1 = 61 to the content start: the threshold comes from those pairs only.
    const noise = { amplitude: 12, density: 0.03, seed: 11, from: 61, to: 90 };
    const probe = takeSequence({ noise });
    let expected = 0;
    for (let j = 62; j < LAYOUT.contentFirst; j += 1) {
      expected = Math.max(expected, countChanged(probe.frames[j - 1] ?? new Uint8Array(), probe.frames[j] ??
        new Uint8Array()));
    }
    expect(expected).toBeGreaterThan(50);

    for (const [pixels, pass] of [[expected - 1, false], [expected, false], [expected + 1, true]] as const) {
      const sequence = takeSequence({ noise, changes: [{ at: 105, pixels }] });
      const f = await factsOf(sequence, [100]);
      const { pass2 } = await uiOf(sequence, f);
      expect(pass2.changes[0]?.maxDiff).toBe(pixels);
      expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass, category: pass ? null : 'ui_not_updating',
        measured: { threshold: expected, pairs: 27 } });
    }
  });

  it('the pairs (last slate frame, F) and (F, F + 1) differ in every pixel and do not raise the threshold: a '
    + 'visible change of 1 000 changed pixels passes', async () => {
    const between: { count: number; frame: FrameKind }[] = [
      { count: 1, frame: { kind: 'shifted' } },
      { count: 119, frame: { kind: 'content' } },
    ];
    const sequence = takeSequence({ noise: QUIET_NOISE, between, changes: [{ at: 105, pixels: 1000 }] });
    expect(countChanged(sequence.frames[59] ?? new Uint8Array(), sequence.frames[60] ?? new Uint8Array())).toBe(AREA);
    expect(countChanged(sequence.frames[60] ?? new Uint8Array(), sequence.frames[61] ?? new Uint8Array())).toBe(AREA);
    const f = await factsOf(sequence, [100]);
    const { pass2 } = await uiOf(sequence, f);
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: true, measured: { threshold: 0, seen: 1, missed: 0 } });
  });

  it('14 settle pairs after F + 1 fail with settle_too_short, 15 pass', async () => {
    const sequence = takeSequence({ noise: QUIET_NOISE });
    const base = await factsOf(sequence);
    // Pairs (j - 1, j) with j >= 62 and tVideo(j) < content start - one frame: a content start at frame 78's time
    // leaves 62..76.
    const withStartAt = (frame: number): TakeFacts => ({ ...base,
      content: { ...base.content, startSample: sampleAtVideoMs(sequence.timesMs[frame] ?? 0) } });
    const none: UiPass = { changes: [] };
    expect(verifyUiUpdates(withStartAt(78), none)).toMatchObject({ pass: true, measured: { pairs: 15 } });
    expect(verifyUiUpdates(withStartAt(77), none)).toMatchObject({ pass: false, category: 'settle_too_short',
      measured: { pairs: 14 } });
  });

  it('a visible change whose window holds no frame is missed', async () => {
    const sequence = takeSequence({ noise: QUIET_NOISE });
    const f0 = await factsOf(sequence);
    const last = sequence.timesMs.at(-1) ?? 0;
    const f: TakeFacts = { ...f0, visibleChanges: [{ sample: sampleAtVideoMs(last + 100) }] };
    const { pass2 } = await uiOf(sequence, f);
    expect(pass2.changes[0]).toMatchObject({ framesInWindow: 0, maxDiff: null });
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: false, category: 'ui_not_updating',
      measured: { missed: 1 } });
  });

  it('overlapping windows keep each change\'s own reference frame: a second change that never shows is missed',
    async () => {
      // Change A at frame 100 shows at 105; change B at frame 108 (inside A's window) never shows. B's reference is
      // frame 107, which already holds A's change, so B finds no difference.
      const sequence = takeSequence({ noise: QUIET_NOISE, changes: [{ at: 105, pixels: 1000 }] });
      const f = await factsOf(sequence, [100, 108]);
      const { pass2, opened } = await uiOf(sequence, f);
      expect(pass2.changes.map((c) => c.referenceFrame)).toEqual([98, 106]);
      expect(pass2.changes.map((c) => c.maxDiff)).toEqual([1000, 0]);
      // Two references are live over one stretch, so PD8's two-frame rule takes a second decode.
      expect(opened).toBe(2);
      expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: false, category: 'ui_not_updating',
        measured: { seen: 1, missed: 1 } });
    });

  it('a change at the content start shown in a frame stamped just before it is not settle noise (lane C9 run 2, '
    + 'fixture take 4)', async () => {
    const base = takeSequence({ noise: QUIET_NOISE, changes: [{ at: LAYOUT.contentFirst, pixels: 3938 }] });
    const start = (base.timesMs[LAYOUT.contentFirst] ?? 0) + 0.5;
    const f0 = await factsOf(base);
    const f: TakeFacts = { ...f0, content: { ...f0.content, startSample: sampleAtVideoMs(start) },
      visibleChanges: [{ sample: sampleAtVideoMs(start), label: 'gain' }] };
    const { pass2 } = await uiOf(base, f);
    expect(pass2.changes[0]?.maxDiff).toBe(3938);
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: true, measured: { threshold: 0, seen: 1, missed: 0 } });
  });

  it('a change shown in a frame stamped 0.7 ms before its computed time is measured against the frame before '
    + '(lane C9 run 2, fixture take 3)', async () => {
    const sequence = takeSequence({ noise: QUIET_NOISE, changes: [{ at: 120, pixels: 3938 }] });
    const f0 = await factsOf(sequence);
    const f: TakeFacts = { ...f0, visibleChanges: [{ sample: sampleAtVideoMs((sequence.timesMs[120] ?? 0) + 0.7),
      label: 'gain' }] };
    const { pass2 } = await uiOf(sequence, f);
    expect(pass2.changes[0]).toMatchObject({ referenceFrame: 119, maxDiff: 3938 });
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: true, measured: { seen: 1, missed: 0 } });
  });

  it('no visible change: pass 2 does not decode, and the settle pairs still decide', async () => {
    const sequence = takeSequence({ noise: QUIET_NOISE });
    const f = await factsOf(sequence);
    const { pass2, opened } = await uiOf(sequence, f);
    expect(opened).toBe(0);
    expect(verifyUiUpdates(f, pass2)).toMatchObject({ pass: true, measured: { pairs: 27, seen: 0, missed: 0 } });
  });
});

describe('SC-019 the settle configuration (FR-020)', () => {
  it('500 ms at 60 fps holds 30 frames and passes; 250 ms holds 15 < minSettlePairs + 2 and is refused', () => {
    expect(settleTooShort({ ...TAKE_CONFIGURATION, settleMs: 500 })).toBe(false);
    expect(settleTooShort({ ...TAKE_CONFIGURATION, settleMs: 250 })).toBe(true);
  });
});
