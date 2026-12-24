// Synthetic luma sequences for the capture verification tests (specs/krate-demo-phase9/tasks.md T033; plan section 7.2
// "Helpers": slates at given frames, noise, frozen stretches, gaps). A sequence is what the `FrameSource` yields (the Y
// plane, W x H bytes per frame, PD9) paired with what the `MediaProbe` reads (one presentation timestamp per frame in
// ms, FR-037). Slates are drawn through `renderSlateBgra` + `bgraToLimitedLuma` (T012, amendment A-2), so a slate frame
// is the limited-range Y the recorder's encoder leaves. Sizes stay small (128 x 80 to 320 x 200) for speed.
//
// `takeFacts` builds the `TakeFacts` of one standard take over a sequence (`TAKE`, `LAYOUT`): every check passes on it,
// and each case changes the one member it is about.

import { analyseWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { bgraToLimitedLuma, renderSlateBgra } from '../../src/capture/slate.ts';
import type { ResolvedConfiguration } from '../../src/capture/configuration.ts';
import type { FrameSummary, SlateReport, TakeFacts } from '../../src/capture/verify.ts';
import type { EditorInfo } from '../../src/host/types.ts';
import type { WindowMeasurement } from '../../src/capture/win32-query.ts';

/** mulberry32: a small seeded generator, uniform in [0, 1). */
export function seededRandom(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** A slate drawn over the frame: the take's pattern at `width` x `height` (default the frame's), its top-left corner at
 *  (x, y) (default (0, 0)), clipped by the frame. */
export interface SlatePlacement {
  readonly token: number;
  readonly x?: number;
  readonly y?: number;
  readonly width?: number;
  readonly height?: number;
}

export type FrameKind =
  /** The editor: a horizontal grey ramp from 40 to 200 (no pixel near black or white, so never "maybe a slate"), with
   *  the sequence's persistent changes and its noise. */
  | { readonly kind: 'content' }
  /** The content with a slate drawn over it. */
  | { readonly kind: 'slate'; readonly slate: SlatePlacement }
  /** The previous frame repeated byte for byte, as `dup_frames` repeats it. */
  | { readonly kind: 'frozen' }
  /** Every pixel `value`. */
  | { readonly kind: 'uniform'; readonly value: number }
  /** Every pixel 60 code values away from the ramp: a frame that differs from the content in every pixel. */
  | { readonly kind: 'shifted' };

export interface SequenceSpec {
  readonly width: number;
  readonly height: number;
  readonly frameRate: number;
  /** Consecutive runs of frames, in order. */
  readonly segments: readonly { readonly count: number; readonly frame: FrameKind }[];
  /** Seeded noise on content frames `[from, to)` (default every frame): each pixel, with probability `density`
   *  (default 1), moves by a uniform integer in [-amplitude, amplitude], clamped to 0..255. */
  readonly noise?: { readonly amplitude: number; readonly seed: number; readonly density?: number;
    readonly from?: number; readonly to?: number };
  /** Persistent changes: from frame `at` on, the next `pixels` pixels (row-major, each change after the previous
   *  change's block) differ from the ramp by `delta` (default 40) code values. */
  readonly changes?: readonly { readonly at: number; readonly pixels: number; readonly delta?: number }[];
  /** Timestamp gaps for dropped frames: one frame slot is skipped before each listed frame index (list an index twice
   *  for two). */
  readonly droppedBefore?: readonly number[];
  /** The first frame's timestamp, ms (default 0). */
  readonly startMs?: number;
}

export interface Sequence {
  readonly width: number;
  readonly height: number;
  readonly frameRate: number;
  readonly frames: readonly Uint8Array[];
  readonly timesMs: readonly number[];
}

function rampValue(x: number, width: number): number {
  return 40 + Math.round((160 * x) / (width - 1));
}

function ramp(width: number, height: number): Uint8Array {
  const out = new Uint8Array(width * height);
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) out[y * width + x] = rampValue(x, width);
  }
  return out;
}

const slateCache = new Map<string, Uint8Array>();

/** The limited-range Y of a slate rendered at `width` x `height` (T012's encoder and conversion). */
export function slateLuma(token: number, width: number, height: number): Uint8Array {
  const key = `${String(token)}:${String(width)}x${String(height)}`;
  let luma = slateCache.get(key);
  if (luma === undefined) {
    luma = bgraToLimitedLuma(renderSlateBgra(token, width, height));
    slateCache.set(key, luma);
  }
  return luma;
}

function drawSlate(frame: Uint8Array, width: number, height: number, slate: SlatePlacement): void {
  const sw = slate.width ?? width;
  const sh = slate.height ?? height;
  const sx = slate.x ?? 0;
  const sy = slate.y ?? 0;
  const luma = slateLuma(slate.token, sw, sh);
  for (let y = 0; y < sh; y += 1) {
    const fy = sy + y;
    if (fy < 0 || fy >= height) continue;
    for (let x = 0; x < sw; x += 1) {
      const fx = sx + x;
      if (fx < 0 || fx >= width) continue;
      frame[fy * width + fx] = luma[y * sw + x] ?? 0;
    }
  }
}

function clampByte(v: number): number {
  return v < 0 ? 0 : v > 255 ? 255 : v;
}

export function buildSequence(spec: SequenceSpec): Sequence {
  const { width, height, frameRate } = spec;
  const area = width * height;
  const base = ramp(width, height);
  const random = seededRandom(spec.noise?.seed ?? 1);
  const frames: Uint8Array[] = [];
  const timesMs: number[] = [];
  const dropped = spec.droppedBefore ?? [];
  let slot = 0;

  const content = (index: number): Uint8Array => {
    const frame = Uint8Array.from(base);
    let offset = 0;
    for (const change of spec.changes ?? []) {
      if (index >= change.at) {
        const delta = change.delta ?? 40;
        for (let p = offset; p < offset + change.pixels; p += 1) {
          const i = p % area;
          const v = base[i] ?? 0;
          frame[i] = v < 128 ? v + delta : v - delta;
        }
      }
      offset += change.pixels;
    }
    const noise = spec.noise;
    if (noise !== undefined && index >= (noise.from ?? 0) && index < (noise.to ?? Number.MAX_SAFE_INTEGER)) {
      const density = noise.density ?? 1;
      for (let i = 0; i < area; i += 1) {
        if (density < 1 && random() >= density) continue;
        const step = Math.floor(random() * (2 * noise.amplitude + 1)) - noise.amplitude;
        frame[i] = clampByte((frame[i] ?? 0) + step);
      }
    }
    return frame;
  };

  for (const segment of spec.segments) {
    for (let n = 0; n < segment.count; n += 1) {
      const index = frames.length;
      const kind = segment.frame;
      let frame: Uint8Array;
      if (kind.kind === 'content') {
        frame = content(index);
      } else if (kind.kind === 'slate') {
        frame = content(index);
        drawSlate(frame, width, height, kind.slate);
      } else if (kind.kind === 'frozen') {
        const previous = frames.at(-1);
        if (previous === undefined) throw new Error('buildSequence: a frozen frame needs a previous frame');
        frame = Uint8Array.from(previous);
      } else if (kind.kind === 'uniform') {
        frame = new Uint8Array(area).fill(kind.value);
      } else {
        frame = base.map((v) => (v < 128 ? v + 60 : v - 60));
      }
      slot += dropped.filter((d) => d === index).length;
      frames.push(frame);
      timesMs.push((spec.startMs ?? 0) + (slot * 1000) / frameRate);
      slot += 1;
    }
  }
  return { width, height, frameRate, frames, timesMs };
}

/** The frames as the `FrameSource` yields them. */
export async function* frameStream(frames: readonly Uint8Array[]): AsyncIterable<Uint8Array> {
  for (const frame of frames) {
    await Promise.resolve();
    yield frame;
  }
}

/** Pixels whose luminance differs by more than `tolerance` (default 2): the tests' own count, independent of
 *  verify.ts. */
export function countChanged(a: Uint8Array, b: Uint8Array, tolerance = 2): number {
  let n = 0;
  for (let i = 0; i < a.length; i += 1) if (Math.abs((a[i] ?? 0) - (b[i] ?? 0)) > tolerance) n += 1;
  return n;
}

// ---- The standard take ----------------------------------------------------------------------------------------------

/** The standard take's constants: 128 x 80 (FR-031's smallest region), 60 fps, 48 kHz, a 40 ms latency (the known
 *  shift between the nominal sample clock and video time). */
export const TAKE = {
  width: 128,
  height: 80,
  frameRate: 60,
  sampleRate: 48000,
  token: 0x12345678,
  latencyMs: 40,
} as const;

/** Frame indices of the standard take: pre-roll slate 30..59 (holdMs 500), settle 60..89 (settleMs 500), content
 *  90..149, settle 150..179, post-roll slate 180..209, ten frames after it. */
export const LAYOUT = {
  preFirst: 30,
  holdFrames: 30,
  contentFirst: 90,
  contentEnd: 150,
  postFirst: 180,
  total: 220,
} as const;

/** The standard take's segments; `pre` / `post` replace a slate's placement (null: not drawn), `preFirst` /
 *  `postFirst` and the hold lengths move them. */
export function takeSegments(options: {
  readonly pre?: SlatePlacement | null; readonly post?: SlatePlacement | null;
  readonly preFirst?: number; readonly postFirst?: number;
  readonly preFrames?: number; readonly postFrames?: number;
  readonly between?: readonly { readonly count: number; readonly frame: FrameKind }[];
} = {}): { count: number; frame: FrameKind }[] {
  const preFirst = options.preFirst ?? LAYOUT.preFirst;
  const preFrames = options.preFrames ?? LAYOUT.holdFrames;
  const postFirst = options.postFirst ?? LAYOUT.postFirst;
  const postFrames = options.postFrames ?? LAYOUT.holdFrames;
  const pre = options.pre === undefined ? { token: TAKE.token } : options.pre;
  const post = options.post === undefined ? { token: TAKE.token } : options.post;
  const slateOr = (placement: SlatePlacement | null): FrameKind =>
    placement === null ? { kind: 'content' } : { kind: 'slate', slate: placement };
  const segments: { count: number; frame: FrameKind }[] = [
    { count: preFirst, frame: { kind: 'content' } },
    { count: preFrames, frame: slateOr(pre) },
  ];
  const between = options.between ?? [{ count: postFirst - preFirst - preFrames, frame: { kind: 'content' } }];
  segments.push(...between.map((s) => ({ ...s })));
  segments.push({ count: postFrames, frame: slateOr(post) });
  const used = segments.reduce((n, s) => n + s.count, 0);
  segments.push({ count: Math.max(LAYOUT.total - used, 10), frame: { kind: 'content' } });
  return segments;
}

/** The standard take's frames at 128 x 80, 60 fps. */
export function takeSequence(options: Parameters<typeof takeSegments>[0] & {
  readonly noise?: SequenceSpec['noise']; readonly changes?: SequenceSpec['changes'];
  readonly droppedBefore?: SequenceSpec['droppedBefore'];
} = {}): Sequence {
  return buildSequence({
    width: TAKE.width,
    height: TAKE.height,
    frameRate: TAKE.frameRate,
    segments: takeSegments(options),
    ...(options.noise === undefined ? {} : { noise: options.noise }),
    ...(options.changes === undefined ? {} : { changes: options.changes }),
    ...(options.droppedBefore === undefined ? {} : { droppedBefore: options.droppedBefore }),
  });
}

/** The nominal sample whose video time, under the standard latency, is `videoMs` (rounded to a whole sample). */
export function sampleAtVideoMs(videoMs: number, latencyMs: number = TAKE.latencyMs): number {
  return Math.round(((videoMs - latencyMs) * TAKE.sampleRate) / 1000);
}

/** Plan section 3.3's defaults with the standard take's size. */
export const TAKE_CONFIGURATION: ResolvedConfiguration = {
  videoSize: { width: TAKE.width, height: TAKE.height },
  frameRate: 60, contentScale: 1, slateLeadMs: 500, holdMs: 500, settleMs: 500, minSettlePairs: 15,
  slateMarginMs: 1000, uiResponseMs: 500, startTimeoutMs: 10000, quitGraceMs: 15000, stallMs: 3000, hostPollMs: 500,
  audioFloorDbfs: -60, notificationPolicy: 'warn',
};

/** A WAV in memory (no file): `channels` channels of a constant `level` (default 0.1, -20 dBFS). */
export function memoryWav(frames: number, channels = 2, level = 0.1): WavData {
  return { sampleRate: TAKE.sampleRate, channels, frames, samples: new Float32Array(frames * channels).fill(level) };
}

const WINDOW_INFO: EditorInfo = {
  open: true, visible: true, width: TAKE.width, height: TAKE.height, contentScale: 1, contentScaleSupported: true,
  canResize: false, offeredMonitorScale: null,
};

const MEASUREMENT: WindowMeasurement = {
  found: true, matches: 1, client: { x: 8, y: 31, w: TAKE.width, h: TAKE.height },
  primary: { left: 0, top: 0, right: 1920, bottom: 1080 }, onPrimary: true, dxgiPrimaryOutput: 0, dpi: 96,
};

/** The standard take's WAV length: past the post-roll slate's removal. */
export const TAKE_WAV_FRAMES = 180_000;

/**
 * The facts of the standard take over `sequence` and its pass-1 `summaries`: the host's slate reports put each slate's
 * drawn sample at its first frame's video time minus the latency (`LAYOUT`'s frames, so a case that moves a slate in
 * the video and not in the facts makes a shift), the content between `LAYOUT.contentFirst` and `LAYOUT.contentEnd`, a
 * clean recorder, a readable stream of the sequence's own size and count, a -20 dBFS WAV, and an editor kept open.
 */
export function takeFacts(sequence: Sequence, summaries: readonly FrameSummary[]): TakeFacts {
  const at = (index: number): number => {
    const t = sequence.timesMs[index];
    if (t === undefined) throw new Error(`takeFacts: the sequence has no frame ${String(index)}`);
    return t;
  };
  const report = (slateId: number, first: number): SlateReport => ({
    slateId, scheduledSample: sampleAtVideoMs(at(first)) - 2400, drawnSample: sampleAtVideoMs(at(first)),
    removedSample: sampleAtVideoMs(at(first + LAYOUT.holdFrames)), ok: true, reason: null,
  });
  const count = sequence.frames.length;
  const firstFrameAtMs = 1000;
  const wav = memoryWav(TAKE_WAV_FRAMES);
  const contentRange = { startSample: sampleAtVideoMs(at(LAYOUT.contentFirst)),
    endSample: sampleAtVideoMs(at(LAYOUT.contentEnd)) };
  return {
    configuration: { ...TAKE_CONFIGURATION, videoSize: { width: sequence.width, height: sequence.height } },
    token: TAKE.token,
    sampleRate: TAKE.sampleRate,
    content: contentRange,
    audibleIntervals: [],
    visibleChanges: [],
    slates: { preRoll: report(1, LAYOUT.preFirst), postRoll: report(2, LAYOUT.postFirst) },
    frames: summaries,
    frameTimesMs: sequence.timesMs,
    stream: { ok: true, facts: { codecName: 'h264', pixFmt: 'yuv444p', width: sequence.width,
      height: sequence.height, avgFrameRate: `${String(sequence.frameRate)}/1`, nbReadFrames: count,
      durationSeconds: count / sequence.frameRate, videoStreams: 1 } },
    recorder: { startDelayMs: 400, firstFrameAtMs,
      quitAtMs: firstFrameAtMs + Math.round((count * 1000) / sequence.frameRate),
      exitAtMs: firstFrameAtMs + Math.round((count * 1000) / sequence.frameRate), exitCode: 0, progressEnded: true,
      killed: false, frames: count, dropFrames: 0 },
    hostOutcome: null,
    audio: { wav: { ok: true, analysis: analyseWav(wav, TAKE_CONFIGURATION, contentRange, []) },
      expectedFrames: wav.frames, expectedSampleRate: wav.sampleRate, expectedChannels: wav.channels },
    window: { start: WINDOW_INFO, finish: WINDOW_INFO, editorClosed: false, startMeasurement: MEASUREMENT,
      finishMeasurement: MEASUREMENT },
  };
}
