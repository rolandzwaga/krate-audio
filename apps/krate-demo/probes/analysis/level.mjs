// Level analysis for the probe records: RMS, onset detection and null depth (specs/krate-demo-phase1 plan §3.7,
// FR-036, FR-037, FR-042, T018). Signals are channel arrays (Float32Array from wav.mjs, or any array of numbers).
// Values that JSON cannot carry are never returned: an unmeasurable level is null, a perfect null is ">= 300".

export const NULL_CEILING = '>= 300';
const CEILING_DB = 300;

function checkWindow(x, start, len) {
  if (!Number.isInteger(start) || !Number.isInteger(len) || start < 0 || len <= 0 || start + len > x.length) {
    throw new RangeError(`window [${start}, ${start + len}) is outside a signal of ${x.length} samples`);
  }
}

function meanSquare(x, start, len) {
  let sum = 0;
  for (let n = start; n < start + len; n++) sum += x[n] * x[n];
  return sum / len;
}

// RMS of x[start, start + len) in dBFS; null for a window of digital silence.
export function rmsDb(x, start, len) {
  checkWindow(x, start, len);
  const ms = meanSquare(x, start, len);
  return ms > 0 ? 10 * Math.log10(ms) : null;
}

// The onset of FR-036: the first sample of the first window after eventSample whose RMS exceeds
// max(pre-event RMS, floorDb) + riseDb. Windows are non-overlapping, windowMs long, starting at eventSample (only
// whole windows are read). The pre-event reference is [eventSample - preMs, eventSample) clipped at 0; an empty or
// silent reference counts as silence, so the floor applies. Returns null when no window qualifies.
export function findOnset(x, eventSample, sr, { windowMs = 1, preMs = 100, riseDb = 40, floorDb = -100 } = {}) {
  if (!Number.isInteger(eventSample) || eventSample < 0) throw new RangeError(`eventSample ${eventSample}`);
  const win = Math.round((sr * windowMs) / 1000);
  if (win <= 0) throw new RangeError(`window of ${win} samples`);
  const refStart = Math.max(0, eventSample - Math.round((sr * preMs) / 1000));
  const refLen = Math.min(eventSample, x.length) - refStart;
  const refDb = refLen > 0 ? rmsDb(x, refStart, refLen) : null;
  const threshold = Math.max(refDb ?? floorDb, floorDb) + riseDb;
  for (let s = eventSample; s + win <= x.length; s += win) {
    const db = rmsDb(x, s, win);
    if (db !== null && db > threshold) return s;
  }
  return null;
}

// 20·log10(rms(a) / rms(a − b)) over [start, start + len) of both signals. A zero residual (identical windows,
// silence included) is NULL_CEILING, as is any depth of 300 dB or more; a silent `a` with a non-zero residual is null.
export function nullDepthDb(a, b, start, len) {
  checkWindow(a, start, len);
  checkWindow(b, start, len);
  let sumA = 0;
  let sumD = 0;
  for (let n = start; n < start + len; n++) {
    const d = a[n] - b[n];
    sumA += a[n] * a[n];
    sumD += d * d;
  }
  if (sumD === 0) return NULL_CEILING;
  if (sumA === 0) return null;
  const depth = 10 * Math.log10(sumA / sumD);
  return depth >= CEILING_DB ? NULL_CEILING : depth;
}
