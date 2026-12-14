// Two-run comparisons on schedule-relative samples (specs/krate-demo-phase1 plan §3.7, PD15, T018): the controlled
// render pair of FR-031 check 2 and the aligned null of FR-037 / FR-042. A render's schedule starts at its own
// recorded base sample, so sample `base + offset` of one render meets sample `base + offset` of the other.
import { nullDepthDb, NULL_CEILING } from './level.mjs';

const PRE_BAR_DB = 60; // FR-031 check 2 / FR-037: the runs agree before the change
const POST_BAR_DB = 20; // FR-031 check 2: the renders differ after the change
const WINDOW_MS = 500;

function view(x, start, len) {
  if (!Number.isInteger(start) || !Number.isInteger(len) || start < 0 || len <= 0 || start + len > x.length) {
    throw new RangeError(`window [${start}, ${start + len}) is outside a signal of ${x.length} samples`);
  }
  return x.subarray ? x.subarray(start, start + len) : x.slice(start, start + len);
}

// Null depth (level.mjs nullDepthDb) between a[aBase + startOffset, + len) and b[bBase + startOffset, + len).
export function alignedNullDb({ a, aBase, b, bBase, startOffset, len }) {
  return nullDepthDb(view(a, aBase + startOffset, len), view(b, bBase + startOffset, len), 0, len);
}

// Ordering of depths for "the worse channel": null (unmeasurable) is worst, NULL_CEILING the deepest null.
const rank = (d) => (d === NULL_CEILING ? Infinity : d);

function worstPre(depths) {
  if (depths.includes(null)) return null;
  return depths.reduce((w, d) => (rank(d) < rank(w) ? d : w));
}

function worstPost(depths) {
  if (depths.includes(null)) return null;
  return depths.reduce((w, d) => (rank(d) > rank(w) ? d : w));
}

// FR-031 check 2. Each render is read from its own base + changeOffset; pre = the 500 ms before, post = the 500 ms
// after. Channels are compared per channel and the worse channel is reported. Pass = post < 20 dB and pre >= 60 dB
// (or a perfect null); an unmeasurable (null) depth fails.
export function judgeRenderPair({ withCh, withBase, withoutCh, withoutBase, changeOffset, sr }) {
  if (withCh.length === 0 || withCh.length !== withoutCh.length) {
    throw new RangeError(`channel counts differ or are zero: ${withCh.length} and ${withoutCh.length}`);
  }
  const len = Math.round((sr * WINDOW_MS) / 1000);
  const pre = [];
  const post = [];
  for (let c = 0; c < withCh.length; c++) {
    const pair = { a: withCh[c], aBase: withBase, b: withoutCh[c], bBase: withoutBase, len };
    pre.push(alignedNullDb({ ...pair, startOffset: changeOffset - len }));
    post.push(alignedNullDb({ ...pair, startOffset: changeOffset }));
  }
  const preNullDb = worstPre(pre);
  const postNullDb = worstPost(post);
  const preOk = preNullDb === NULL_CEILING || (typeof preNullDb === 'number' && preNullDb >= PRE_BAR_DB);
  const postOk = typeof postNullDb === 'number' && postNullDb < POST_BAR_DB;
  return { preNullDb, postNullDb, withBase, withoutBase, verdict: preOk && postOk ? 'pass' : 'fail' };
}
