// The controlled image pair of FR-031 checks 3 and 4 (specs/krate-demo-phase1 plan §3.7, task T019).
// A pixel differs when any channel differs by more than `tol` (8 of 255). Pass = the change pair (second before
// capture, after capture) has at least 20 differing pixels inside the rect AND the no-change pair has 0; a no-change
// pair with differing pixels is inconclusive, never a pass. Node built-ins only.

const MIN_CHANGE = 20;

// Pixels inside rect ({x, y, w, h}; the whole image when omitted) where any channel of a and b differs by > tol.
export function countDiff(a, b, rect, tol = 8) {
  if (a.w !== b.w || a.h !== b.h) throw new Error(`countDiff: size ${a.w} x ${a.h} vs ${b.w} x ${b.h}`);
  const r = rect ?? { x: 0, y: 0, w: a.w, h: a.h };
  if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x + r.w > a.w || r.y + r.h > a.h) {
    throw new Error(`countDiff: rect ${r.x},${r.y} ${r.w} x ${r.h} is outside the ${a.w} x ${a.h} image`);
  }
  let count = 0;
  for (let y = r.y; y < r.y + r.h; y++) {
    for (let x = r.x; x < r.x + r.w; x++) {
      const i = (y * a.w + x) * 4;
      if (Math.abs(a.rgba[i] - b.rgba[i]) > tol || Math.abs(a.rgba[i + 1] - b.rgba[i + 1]) > tol
        || Math.abs(a.rgba[i + 2] - b.rgba[i + 2]) > tol || Math.abs(a.rgba[i + 3] - b.rgba[i + 3]) > tol) {
        count++;
      }
    }
  }
  return count;
}

// nc1, nc2: the no-change pair; nc2 and after: the change pair.
export function judgeImagePair(nc1, nc2, after, rect) {
  const noChangeCount = countDiff(nc1, nc2, rect);
  const changeCount = countDiff(nc2, after, rect);
  let verdict;
  if (noChangeCount > 0) verdict = 'inconclusive';
  else if (changeCount >= MIN_CHANGE) verdict = 'pass';
  else verdict = 'fail';
  return { noChangeCount, changeCount, verdict };
}
