// The time in which elements are measured after the content (specs/krate-demo-phase23/spec.md FR-025, SC-007; plan.md C10,
// R3 and section 3.6 `TakeContent`; tasks.md T042): where `finish` places the closing slate, which ranges it refuses,
// which uniform frames `verifySource` leaves out, and that the capture record holds nothing about it.

import * as fs from 'node:fs';
import { afterEach, beforeEach, describe, expect, it } from 'vitest';

import { CaptureRefusal } from '../../src/capture/errors.ts';
import type { CaptureRecord, SampleRange } from '../../src/capture/types.ts';
import { summariseFrames, verifySource } from '../../src/capture/verify.ts';
import type { CheckResult } from '../../src/capture/verify.ts';
import { LAYOUT, frameStream, sampleAtVideoMs, takeFacts, takeSequence } from '../helpers/capture-frames.ts';
import { BLOCK, CONTENT_SAMPLES, FPS, RATE, check, contentOf, drive, expectCompleted, finishTake, releaseRig, rig,
  startTake, useRigTimers, value } from '../helpers/capture-rig.ts';
import type { Rig } from '../helpers/capture-rig.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-capture-');

function samples(ms: number): number {
  return (ms * RATE) / 1000;
}

function closingSlate(record: CaptureRecord): number {
  const post = record.slates.postRoll;
  if (post === null) throw new Error('the record has no post-roll slate');
  return post.scheduledSample;
}

/** Every member's path in a JSON value, array items under one name. */
function memberPaths(json: unknown, at = ''): string[] {
  const found = new Set<string>();
  if (Array.isArray(json)) {
    for (const item of json) for (const p of memberPaths(item, `${at}[]`)) found.add(p);
  } else if (typeof json === 'object' && json !== null) {
    for (const [name, member] of Object.entries(json)) {
      found.add(`${at}.${name}`);
      for (const p of memberPaths(member, `${at}.${name}`)) found.add(p);
    }
  }
  return [...found].sort();
}

describe('a take with a measuring range (FR-025)', () => {
  beforeEach(() => {
    useRigTimers();
  });

  afterEach(async () => {
    const { leftRecorders, state } = await releaseRig();
    expect(leftRecorders).toBe(0);
    expect(state === undefined || state.fake.spawns.length === 0 || state.hostExited).toBe(true);
  });

  /** Moves the fake clock until the host's loop has reached `sample`. */
  async function loopReaches(r: Rig, sample: number): Promise<void> {
    let loop = 0;
    while (loop < sample) {
      const last = (await value(r.adapter.stats())).lastBlock;
      loop = last === null ? 0 : Number(last.projectTimeSamples) + BLOCK;
    }
  }

  it('the closing slate comes settleMs after the range\'s end', async () => {
    const r = await rig(temp.path);
    const content = contentOf(await startTake(r));
    const end = content.contentEndSample + samples(1000);
    const record = await finishTake(r, { ...content,
      measuring: { startSample: content.contentEndSample, endSample: end } });
    expectCompleted(record);
    expect(closingSlate(record)).toBe(end + samples(500));
  });

  it('without a range the closing slate comes settleMs after the content\'s end, as before', async () => {
    const r = await rig(temp.path);
    const content = contentOf(await startTake(r));
    const record = await finishTake(r, content);
    expectCompleted(record);
    expect(closingSlate(record)).toBe(content.contentEndSample + samples(500));
  });

  it('a finish that comes when the measuring has ended keeps settleMs 700 with slateLeadMs 100', async () => {
    const r = await rig(temp.path);
    const content = contentOf(await startTake(r, r.request({ slateLeadMs: 100, settleMs: 700 })));
    const end = content.contentEndSample + samples(1000);
    await loopReaches(r, end);
    const record = await finishTake(r, { ...content,
      measuring: { startSample: content.contentEndSample, endSample: end } });
    expectCompleted(record);
    expect(closingSlate(record)).toBe(end + samples(700));
  });

  it('finish refuses a range that starts before the content\'s end or is no range, and the take goes on', async () => {
    const r = await rig(temp.path);
    const content = contentOf(await startTake(r));
    const end = content.contentEndSample;
    const ranges: SampleRange[] = [
      { startSample: end - 1, endSample: end + 100 },
      { startSample: end + 100, endSample: end + 99 },
      { startSample: end + 0.5, endSample: end + 100 },
      { startSample: end, endSample: Number.NaN },
    ];
    for (const measuring of ranges) {
      const settled = await drive(r.controller.finish({ ...content, measuring }));
      if (settled.ok) throw new Error(`accepted ${JSON.stringify(measuring)}`);
      expect(settled.error).toBeInstanceOf(CaptureRefusal);
      expect((settled.error as CaptureRefusal).name_).toBe('outside_content');
      expect(fs.existsSync(r.paths.record)).toBe(false);
      expect(r.controller.status().state).toBe('recording');
    }
    expectCompleted(await finishTake(r, { ...content, measuring: { startSample: end, endSample: end } }));
  });

  it('the range reaches the source check: its uniform frames and those of the 100 ms after it do not count', async () => {
    const r = await rig(temp.path, { video: { uniformBetween: true } });
    const content = contentOf(await startTake(r));
    const record = await finishTake(r, { ...content,
      measuring: { startSample: content.contentEndSample, endSample: content.contentEndSample + samples(1000) } });
    const { preRoll, postRoll } = record.slates;
    const between = (postRoll?.firstFrame ?? 0) - (preRoll?.lastFrame ?? 0) - 1;
    const counted = check(record, 'source').measured['uniformFrames'] as number;
    expect(record.category).toBe('content_uniform');
    // 1.1 s of frames, one more or less at the edges.
    expect(Math.abs(between - counted - 1.1 * FPS)).toBeLessThanOrEqual(1);
  });

  it('the capture record has no new member', async () => {
    const r = await rig(temp.path);
    const content = contentOf(await startTake(r));
    const measured = await finishTake(r, { ...content,
      measuring: { startSample: content.contentEndSample, endSample: content.contentEndSample + samples(500) } });
    expect(measured.content).toEqual({ startSample: content.contentEndSample - CONTENT_SAMPLES,
      endSample: content.contentEndSample });
    expect(fs.readFileSync(r.paths.record, 'utf8')).not.toMatch(/measuring/i);
    await releaseRig();

    useRigTimers();
    const other = await rig(temp.path);
    const plain = await finishTake(other, contentOf(await startTake(other)));
    expect(memberPaths(measured)).toEqual(memberPaths(plain));
  });
});

describe('uniform frames and the measuring range (SC-007, R3)', () => {
  /** The range starts at frame 152 and ends at frame 160; 100 ms after its end is frame 166. */
  const FIRST = 152;
  const LAST = 160;
  const SCREEN = 166;

  /** The source check of the standard take with uniform frames at `uniform`, with or without the range. */
  async function source(uniform: readonly number[], withRange = true): Promise<CheckResult> {
    const sequence = takeSequence();
    const frames = sequence.frames.map((frame, i) => (uniform.includes(i) ? new Uint8Array(frame.length).fill(16) : frame));
    const facts = takeFacts({ ...sequence, frames },
      await summariseFrames(frameStream(frames), { width: sequence.width, height: sequence.height }));
    const at = (frame: number): number => sampleAtVideoMs(sequence.timesMs[frame] ?? Number.NaN);
    return verifySource(withRange ? { ...facts, measuring: { startSample: at(FIRST), endSample: at(LAST) } } : facts);
  }

  const inside = Array.from({ length: SCREEN - FIRST + 1 }, (_, i) => FIRST + i);

  it('uniform frames from the range\'s start to 100 ms after its end pass; without the range they fail', async () => {
    expect(await source(inside)).toMatchObject({ pass: true, category: null, measured: { uniformFrames: 0 } });
    expect(await source(inside, false)).toMatchObject({ pass: false, category: 'content_uniform',
      measured: { uniformFrames: inside.length } });
  });

  it('one uniform frame in the content fails with content_uniform, and so does one just outside the range', async () => {
    for (const frame of [LAYOUT.contentFirst + 10, FIRST - 1, SCREEN + 1]) {
      expect(await source([...inside, frame]), `frame ${String(frame)}`).toMatchObject({ pass: false,
        category: 'content_uniform', measured: { uniformFrames: 1 } });
    }
  });
});
