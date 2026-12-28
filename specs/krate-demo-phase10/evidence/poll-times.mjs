// FR-025: the times of the take poll's questions in a real run (lane C10).
//
// Preload: `node --import <this file> src/cli/main.ts run ...` with KRATE_LANE_POLL_TIMES=<out.json>. It wraps
// `net.Socket.prototype.write`, through which src/host/client.ts sends every request to the host, notes the time of
// each request and passes the call on unchanged. protocol.jsonl holds the same requests without a time. The capture
// asks for `process.stats` too, so a question counts as the take poll's only when `TakePoll.#ask`
// (src/engine/segment.ts) is on its call stack.
// The notes are written when the process exits; a run killed with `taskkill /F` leaves none.
//
// `pollPeriods(notes)` gives one row per take: a take's questions end at the next `schedule.clear` or
// `transport.panic`, never at a long gap, so a long gap inside a take is always counted.

import fs from 'node:fs';
import net from 'node:net';

export const POLL_BAR_MS = 10;   // spec FR-025
const ENDS_TAKE = new Set(['schedule.clear', 'transport.panic', 'process.stop']);

const round = (ms) => Math.round(ms * 100) / 100;

export function pollPeriods(notes) {
  const takes = [];
  let times = [];
  const close = () => {
    if (times.length > 1) {
      const gaps = times.slice(1).map((t, i) => t - times[i]);
      const sorted = [...gaps].sort((a, b) => a - b);
      takes.push({ questions: times.length, spanMs: round(times.at(-1) - times[0]),
        medianMs: round(sorted[Math.floor(sorted.length / 2)]), p99Ms: round(sorted[Math.floor(sorted.length * 0.99)]),
        maxMs: round(sorted.at(-1)), overBar: gaps.flatMap((g, i) => (g > POLL_BAR_MS
          ? [{ gapMs: round(g), atMs: round(times[i] - times[0]) }] : [])) });
    }
    times = [];
  };
  for (const n of notes) {
    if (n.poll) times.push(n.ms);
    else if (ENDS_TAKE.has(n.method)) close();
  }
  close();
  return takes;
}

const out = process.env.KRATE_LANE_POLL_TIMES;
if (out) {
  const notes = [];
  const write = net.Socket.prototype.write;
  net.Socket.prototype.write = function patched(chunk, ...rest) {
    if (typeof chunk === 'string' && chunk.startsWith('{"jsonrpc"')) {
      const ms = performance.now();
      const method = /"method":"([^"]+)"/.exec(chunk)?.[1] ?? null;
      notes.push({ ms, method, poll: method === 'process.stats' && /#ask .*segment\.ts/.test(new Error().stack ?? '') });
    }
    return write.call(this, chunk, ...rest);
  };
  process.on('exit', () => fs.writeFileSync(out, JSON.stringify(notes)));
}
