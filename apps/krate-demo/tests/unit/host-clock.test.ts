// `waitUntil` (specs/krate-demo-phase10/spec.md FR-025): a wait that Windows does not round up to its 15.6 ms timer tick.

import { afterEach, describe, expect, it, vi } from 'vitest';

import { systemClock, waitUntil } from '../../src/host/clock.ts';

afterEach(() => {
  vi.useRealTimers();
});

describe('waitUntil', () => {
  it('ends on the real clock while every timer of the event loop stands still', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval'] }); // never advanced
    const until = systemClock.now() + 4;
    await waitUntil(systemClock, until);
    expect(systemClock.now()).toBeGreaterThanOrEqual(until);
  });

  it('does not end before its time', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'performance'] });
    let done = false;
    const wait = waitUntil(systemClock, systemClock.now() + 8).then(() => {
      done = true;
    });
    await vi.advanceTimersByTimeAsync(7);
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
    expect(done).toBe(false);
    await vi.advanceTimersByTimeAsync(1);
    await wait;
    expect(done).toBe(true);
  });
});
