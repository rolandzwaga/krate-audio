// The adapter's clock and timer source (specs/krate-demo-phase5/plan.md section 3.21 `clock.ts`; FR-112, DS11). Every
// timeout, heartbeat gap and UI-pump gap is measured on it, so the gate cases run on vitest fake timers.

export interface Clock {
  now(): number;
  setTimeout(fn: () => void, ms: number): unknown;
  clearTimeout(h: unknown): void;
  setInterval(fn: () => void, ms: number): unknown;
  clearInterval(h: unknown): void;
}

/**
 * Waits until `clock.now()` reaches `atMs`, without a timer: on Windows a timer of the event loop ends on the system's
 * 15.6 ms tick, so a 10 ms one takes about 15 ms. Timers and I/O run between two looks at the clock, but the wait keeps
 * one processor core busy: only for a short wait that has to be on time.
 */
export async function waitUntil(clock: Pick<Clock, 'now'>, atMs: number): Promise<void> {
  while (clock.now() < atMs) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

/**
 * Node's `performance.now()` and the global timers. Each call reads the global at call time, so vitest's fake timers
 * (`toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance']`, plan section 3.21) drive it.
 */
export const systemClock: Clock = {
  now: () => performance.now(),
  setTimeout: (fn, ms) => setTimeout(fn, ms),
  clearTimeout: (h) => {
    clearTimeout(h as NodeJS.Timeout | undefined);
  },
  setInterval: (fn, ms) => setInterval(fn, ms),
  clearInterval: (h) => {
    clearInterval(h as NodeJS.Timeout | undefined);
  },
};
