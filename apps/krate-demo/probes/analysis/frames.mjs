// Frame analysis for the capture probes (specs/krate-demo-phase1 plan §3.7 row frames.mjs, task T020): the FR-035
// frame-difference detector with its calibrated threshold, frame statistics (FR-083 Q12) and the black / uniform
// content shares (FR-052, FR-056). Node built-ins only.
//
// Conventions: a frame's pixels are a Uint8Array (rgb24 or gray, as decoded by video.mjs). `diffs[i]` is
// frameDiff(frame i - 1, frame i), and diffs[0] is null (frame 0 has no predecessor). A frame "differs" when its diff
// exceeds the threshold; it is "identical" to its predecessor otherwise.

// The sum of absolute channel differences of two frames of the same size.
export function frameDiff(prev, cur) {
  if (prev.length !== cur.length) throw new Error(`frameDiff: length ${prev.length} != ${cur.length}`);
  let sum = 0;
  for (let i = 0; i < cur.length; i++) sum += Math.abs(cur[i] - prev[i]);
  return sum;
}

// FR-035: three times the 99th percentile (nearest rank) of the diffs over a no-change interval.
export function calibrateThreshold(noChangeDiffs) {
  if (noChangeDiffs.length === 0) throw new Error('calibrateThreshold: empty no-change interval');
  const sorted = Float64Array.from(noChangeDiffs).sort();
  const rank = Math.ceil(0.99 * sorted.length);
  return 3 * sorted[rank - 1];
}

// The first frame at or after `fromFrame` whose diff exceeds `threshold`, or null.
export function firstChangedFrame(diffs, fromFrame, threshold) {
  for (let i = Math.max(1, fromFrame); i < diffs.length; i++) {
    if (diffs[i] > threshold) return i;
  }
  return null;
}

// The share of frames identical to their predecessor (diff <= threshold), over the frames that have one.
export function identicalShare(diffs, threshold) {
  let total = 0;
  let identical = 0;
  for (const d of diffs) {
    if (typeof d !== 'number') continue;
    total++;
    if (d <= threshold) identical++;
  }
  if (total === 0) throw new Error('identicalShare: no frame with a predecessor');
  return identical / total;
}

// FR-083 Q12: the frame count against the wall-clock length times the frame rate.
export function frameStats(count, wallSeconds, fps) {
  const expected = wallSeconds * fps;
  return { count, expected, deviationPercent: ((count - expected) / expected) * 100 };
}

const CONTENT_DEFAULTS = { blackLuma: 16, blackFraction: 0.99, uniformRange: 8 };

// One gray frame `{w, h, data}` (or its `rect`): black when at least `blackFraction` of the pixels have luma <=
// `blackLuma`; uniform when max - min luma <= `uniformRange`. A frame can be both. Exported for streaming use, one
// frame at a time from video.mjs decodeFrames.
export function classifyFrame(frame, options = {}) {
  const { rect, blackLuma, blackFraction, uniformRange } = { ...CONTENT_DEFAULTS, ...options };
  const r = rect ?? { x: 0, y: 0, w: frame.w, h: frame.h };
  if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x + r.w > frame.w || r.y + r.h > frame.h) {
    throw new Error(`classifyFrame: rect ${JSON.stringify(r)} outside ${frame.w} x ${frame.h}`);
  }
  let dark = 0;
  let min = 255;
  let max = 0;
  for (let y = r.y; y < r.y + r.h; y++) {
    const row = y * frame.w;
    for (let x = r.x; x < r.x + r.w; x++) {
      const v = frame.data[row + x];
      if (v <= blackLuma) dark++;
      if (v < min) min = v;
      if (v > max) max = v;
    }
  }
  return { black: dark / (r.w * r.h) >= blackFraction, uniform: max - min <= uniformRange };
}

// FR-052 / FR-056: counts of black and uniform frames over any iterable of gray frames.
export function contentShares(frames, options = {}) {
  const out = { frames: 0, black: 0, uniform: 0 };
  for (const frame of frames) {
    const c = classifyFrame(frame, options);
    out.frames++;
    if (c.black) out.black++;
    if (c.uniform) out.uniform++;
  }
  return out;
}
