// The capture configuration (specs/krate-demo-phase9/plan.md section 3.3; FR-020, FR-021, amendment A-9).

import { CaptureRefusal } from './errors.ts';
import type { RecordConfiguration } from './types.ts';

/** Every member of `CaptureConfigurationInput` with its default applied: the record's `configuration`. */
export type ResolvedConfiguration = RecordConfiguration;

/**
 * The fixed verification bars, not configurable (plan section 3.3, A-9): dropped ratio, duration tolerance, latency
 * residual (one frame period), RMS window, uniform tolerance (±2), change tolerance (> 2 code values), purity.
 */
export const FIXED_BARS = {
  maxDropRatio: 0.001,
  durationTolerance: 0.005,
  residualFramePeriods: 1,
  rmsWindowMs: 50,
  uniformTolerance: 2,
  changeTolerance: 2,
  purity: 0.98,
} as const;

type Defaulted = Omit<ResolvedConfiguration, 'videoSize'>;

/** Plan section 3.3's defaults. */
const DEFAULTS: Defaulted = {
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
};

/** Smallest recorded frame (plan section 3.3). */
const MIN_VIDEO_WIDTH = 128;
const MIN_VIDEO_HEIGHT = 80;

/** Each defaulted member's rule; the stated ranges are plan 3.3's, the rest only require a usable value. */
const RULES: { readonly [K in keyof Defaulted]: { readonly ok: (v: unknown) => boolean; readonly expect: string } } = {
  frameRate: { ok: (v) => isIntegerIn(v, 24, 60), expect: 'an integer 24 to 60' },
  contentScale: { ok: (v) => isNumberIn(v, 0.5, 4), expect: 'a number 0.5 to 4' },
  slateLeadMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  holdMs: { ok: (v) => isIntegerIn(v, 100, 5000), expect: 'an integer 100 to 5000 (the host range)' },
  settleMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  minSettlePairs: { ok: isPositiveInteger, expect: 'a positive integer' },
  slateMarginMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  uiResponseMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  startTimeoutMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  quitGraceMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  stallMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  hostPollMs: { ok: isPositiveInteger, expect: 'a positive integer' },
  audioFloorDbfs: { ok: (v) => isNumberIn(v, -Number.MAX_VALUE, 0), expect: 'a finite number at most 0' },
  // FR-025 ruling 2026-12-19: `refuse` is removed (Windows 11 Do Not Disturb is not visible to the query).
  notificationPolicy: { ok: (v) => v === 'warn', expect: '"warn"' },
};

function isNumberIn(v: unknown, min: number, max: number): boolean {
  return typeof v === 'number' && Number.isFinite(v) && v >= min && v <= max;
}

function isIntegerIn(v: unknown, min: number, max: number): boolean {
  return Number.isInteger(v) && isNumberIn(v, min, max);
}

function isPositiveInteger(v: unknown): boolean {
  return Number.isSafeInteger(v) && (v as number) > 0;
}

function isPlainObject(v: unknown): v is Record<string, unknown> {
  return typeof v === 'object' && v !== null && !Array.isArray(v);
}

function refuse(member: string, message: string): CaptureRefusal {
  return new CaptureRefusal('invalid_configuration', message, { member });
}

function resolveVideoSize(v: unknown): ResolvedConfiguration['videoSize'] {
  const expectation = `two even integers, at least ${String(MIN_VIDEO_WIDTH)} x ${String(MIN_VIDEO_HEIGHT)}`;
  if (v === undefined) throw refuse('videoSize', `configuration member videoSize is required (${expectation})`);
  if (!isPlainObject(v)) {
    throw refuse('videoSize', `configuration member videoSize must be {width, height}: ${expectation}`);
  }
  for (const key of Object.keys(v)) {
    if (key !== 'width' && key !== 'height') {
      const member = `videoSize.${key}`;
      throw refuse(member, `configuration member ${member} is not a member of videoSize {width, height}`);
    }
  }
  const { width, height } = v;
  const evenAtLeast = (n: unknown, min: number): boolean =>
    Number.isSafeInteger(n) && (n as number) >= min && (n as number) % 2 === 0;
  if (!evenAtLeast(width, MIN_VIDEO_WIDTH) || !evenAtLeast(height, MIN_VIDEO_HEIGHT)) {
    throw refuse('videoSize', `configuration member videoSize ${JSON.stringify(v)} must be ${expectation}`);
  }
  return { width: width as number, height: height as number };
}

/** Applies the defaults and refuses a value out of range or a member outside the list (`invalid_configuration`). */
export function resolveConfiguration(input: unknown): ResolvedConfiguration {
  if (!isPlainObject(input)) throw refuse('', 'the capture configuration must be an object');
  // Any member outside the list is refused by name: the removed regionMode / margin / outputIdx (FR-020) and the fixed
  // bars (A-9) among them.
  for (const key of Object.keys(input)) {
    if (key !== 'videoSize' && !Object.hasOwn(DEFAULTS, key)) {
      throw refuse(key, `configuration member ${key} is not configurable (plan section 3.3; FR-020, A-9)`);
    }
  }
  const videoSize = resolveVideoSize(input['videoSize']);
  const resolved: Record<string, unknown> = { videoSize };
  for (const key of Object.keys(DEFAULTS) as (keyof Defaulted)[]) {
    const given = input[key];
    if (given === undefined) {
      resolved[key] = DEFAULTS[key];
      continue;
    }
    const rule = RULES[key];
    if (!rule.ok(given)) {
      const shown = typeof given === 'number' ? String(given) : JSON.stringify(given);
      throw refuse(key, `configuration member ${key} = ${shown} must be ${rule.expect}`);
    }
    resolved[key] = given;
  }
  return resolved as unknown as ResolvedConfiguration;
}

/** `⌊settleMs × frameRate ÷ 1000⌋ < minSettlePairs + 2` (SC-019). */
export function settleTooShort(c: ResolvedConfiguration): boolean {
  return Math.floor((c.settleMs * c.frameRate) / 1000) < c.minSettlePairs + 2;
}
