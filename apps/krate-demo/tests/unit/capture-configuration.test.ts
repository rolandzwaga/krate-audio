// The capture configuration: specs/krate-demo-phase9/plan.md section 3.3 (FR-020, FR-021, amendment A-9) and tasks.md
// T014. Defaults, the refusals by member name, the fixed bars and the settle-time rule of SC-019.

import { describe, expect, it } from 'vitest';

import { FIXED_BARS, resolveConfiguration, settleTooShort } from '../../src/capture/configuration.ts';
import { CaptureRefusal } from '../../src/capture/errors.ts';

const SIZE = { width: 960, height: 600 } as const;

/** Runs `fn` and returns the `CaptureRefusal` it throws; fails the case when it throws anything else or nothing. */
function refusalOf(fn: () => unknown): CaptureRefusal {
  try {
    fn();
  } catch (error) {
    expect(error).toBeInstanceOf(CaptureRefusal);
    return error as CaptureRefusal;
  }
  throw new Error('expected a CaptureRefusal, nothing was thrown');
}

function expectRefusedNaming(input: unknown, member: string): void {
  const refusal = refusalOf(() => resolveConfiguration(input));
  expect(refusal.name_).toBe('invalid_configuration');
  expect(refusal.message).toContain(member);
}

describe('resolveConfiguration defaults (plan 3.3)', () => {
  it('applies every default of plan 3.3 and keeps videoSize', () => {
    expect(resolveConfiguration({ videoSize: SIZE })).toEqual({
      videoSize: { width: 960, height: 600 },
      frameRate: 60,
      contentScale: 1,
      slateLeadMs: 500,
      holdMs: 500,
      settleMs: 500,
      minSettlePairs: 15,
      slateMarginMs: 1000,
      uiResponseMs: 500,
      startTimeoutMs: 10_000,
      quitGraceMs: 15_000,
      stallMs: 3_000,
      hostPollMs: 500,
      audioFloorDbfs: -60,
      notificationPolicy: 'warn',
    });
  });

  it('keeps every given value in range', () => {
    const input = {
      videoSize: { width: 128, height: 80 },
      frameRate: 24,
      contentScale: 0.5,
      slateLeadMs: 700,
      holdMs: 100,
      settleMs: 800,
      minSettlePairs: 20,
      slateMarginMs: 2000,
      uiResponseMs: 250,
      startTimeoutMs: 20_000,
      quitGraceMs: 5_000,
      stallMs: 4_000,
      hostPollMs: 250,
      audioFloorDbfs: -72,
      notificationPolicy: 'warn',
    } as const;
    expect(resolveConfiguration(input)).toEqual(input);
  });

  it('accepts the upper edges of the stated ranges', () => {
    const c = resolveConfiguration({ videoSize: SIZE, frameRate: 60, contentScale: 4, holdMs: 5000 });
    expect(c.frameRate).toBe(60);
    expect(c.contentScale).toBe(4);
    expect(c.holdMs).toBe(5000);
  });

  it('returns a copy, never the caller object', () => {
    const videoSize = { width: 960, height: 600 };
    const c = resolveConfiguration({ videoSize });
    expect(c.videoSize).not.toBe(videoSize);
  });
});

describe('resolveConfiguration refusals (FR-020, A-9)', () => {
  it.each([23, 61, 30.5])('frameRate %s is refused', (frameRate) => {
    expectRefusedNaming({ videoSize: SIZE, frameRate }, 'frameRate');
  });

  it.each([0.4, 4.1])('contentScale %s is refused', (contentScale) => {
    expectRefusedNaming({ videoSize: SIZE, contentScale }, 'contentScale');
  });

  it.each([99, 5001])('holdMs %s is refused', (holdMs) => {
    expectRefusedNaming({ videoSize: SIZE, holdMs }, 'holdMs');
  });

  it.each([
    ['odd width', { width: 961, height: 600 }],
    ['odd height', { width: 960, height: 601 }],
    ['width below 128', { width: 126, height: 600 }],
    ['height below 80', { width: 960, height: 78 }],
    ['non-integer width', { width: 960.5, height: 600 }],
    ['non-integer height', { width: 960, height: 600.5 }],
    ['a string width', { width: '960', height: 600 }],
    ['no height', { width: 960 }],
    ['not an object', 960],
    ['null', null],
  ])('videoSize with %s is refused', (_label, videoSize) => {
    expectRefusedNaming({ videoSize }, 'videoSize');
  });

  it('a missing videoSize is refused by name', () => {
    expectRefusedNaming({}, 'videoSize');
  });

  it('a videoSize with a member besides width and height is refused', () => {
    expectRefusedNaming({ videoSize: { width: 960, height: 600, depth: 2 } }, 'depth');
  });

  it.each(['regionMode', 'margin', 'outputIdx'])('the removed member %s is refused by name (FR-020)', (member) => {
    expectRefusedNaming({ videoSize: SIZE, [member]: member === 'regionMode' ? 'editor-margin' : 0 }, member);
  });

  it.each([...Object.keys(FIXED_BARS), 'residualMs'])('the fixed bar %s is refused by name (A-9)', (member) => {
    expectRefusedNaming({ videoSize: SIZE, [member]: 1 }, member);
  });

  it.each([
    ['slateLeadMs', 0],
    ['settleMs', -1],
    ['minSettlePairs', 1.5],
    ['slateMarginMs', 'x'],
    ['uiResponseMs', Number.NaN],
    ['startTimeoutMs', 0],
    ['quitGraceMs', Infinity],
    ['stallMs', 0],
    ['hostPollMs', 0],
    ['audioFloorDbfs', 1],
    ['audioFloorDbfs', Number.NaN],
    ['notificationPolicy', 'ignore'],
    ['notificationPolicy', 'refuse'],
  ])('%s = %s is refused by name', (member, value) => {
    expectRefusedNaming({ videoSize: SIZE, [member]: value }, member);
  });

  it.each([null, undefined, 'x', 3, []])('a configuration that is not an object (%s) is refused', (input) => {
    const refusal = refusalOf(() => resolveConfiguration(input));
    expect(refusal.name_).toBe('invalid_configuration');
  });
});

describe('settleTooShort (FR-020, SC-019)', () => {
  it('500 ms at 60 fps holds 30 frames: enough for 15 pairs + 2', () => {
    expect(settleTooShort(resolveConfiguration({ videoSize: SIZE, settleMs: 500, frameRate: 60 }))).toBe(false);
  });

  it('250 ms at 60 fps holds 15 frames: too short for 15 pairs + 2', () => {
    expect(settleTooShort(resolveConfiguration({ videoSize: SIZE, settleMs: 250, frameRate: 60 }))).toBe(true);
  });

  it('the edge: 17 frames pass, 16 fail (floor of settleMs x frameRate / 1000)', () => {
    // 17 frames at 60 fps = 283.33 ms: 284 ms floors to 17, 283 ms floors to 16.
    expect(settleTooShort(resolveConfiguration({ videoSize: SIZE, settleMs: 284, frameRate: 60 }))).toBe(false);
    expect(settleTooShort(resolveConfiguration({ videoSize: SIZE, settleMs: 283, frameRate: 60 }))).toBe(true);
  });
});

describe('FIXED_BARS (plan 3.3, A-9)', () => {
  it('equals plan 3.3 fixed bars', () => {
    expect(FIXED_BARS).toEqual({
      maxDropRatio: 0.001,
      durationTolerance: 0.005,
      residualFramePeriods: 1,
      rmsWindowMs: 50,
      uniformTolerance: 2,
      changeTolerance: 2,
      purity: 0.98,
    });
  });
});
