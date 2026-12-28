// The pause / continue / abort state of one run (specs/krate-demo-phase10/spec.md DS8, FR-049, FR-075's state half;
// plan section 3.4 and PD18's synchronous hook; tasks.md T015 and correction 1).

import { describe, expect, it } from 'vitest';

import { RunControl } from '../../src/engine/control.ts';

/** Settles a promise against one macrotask turn: 'pending' when it has not resolved by then. */
async function settled<T>(promise: Promise<T>): Promise<T | 'pending'> {
  return Promise.race([
    promise,
    new Promise<'pending'>((resolve) => {
      setImmediate(() => {
        resolve('pending');
      });
    }),
  ]);
}

describe('RunControl pause (DS8, FR-075)', () => {
  it('requestPause from running: pause_requested, stopRequested, and the hook fires before it returns', () => {
    const control = new RunControl();
    const calls: string[] = [];
    control.onAbortOrPause = () => calls.push(`hook:${control.state}`);
    expect(control.state).toBe('running');
    expect(control.stopRequested()).toBe(false);

    control.requestPause();
    calls.push('returned');

    expect(control.state).toBe('pause_requested');
    expect(control.stopRequested()).toBe(true);
    expect(calls).toEqual(['hook:pause_requested', 'returned']);
    expect(control.abortReason).toBeUndefined();
  });

  it('markPaused moves pause_requested to paused', () => {
    const control = new RunControl();
    control.requestPause();
    control.markPaused();
    expect(control.state).toBe('paused');
    expect(control.stopRequested()).toBe(true);
  });

  it('requestContinue from paused returns to running and waitForContinue resolves continue', async () => {
    const control = new RunControl();
    control.requestPause();
    control.markPaused();
    const waiting = control.waitForContinue();
    expect(await settled(waiting)).toBe('pending');

    control.requestContinue();
    expect(control.state).toBe('running');
    expect(control.stopRequested()).toBe(false);
    expect(await waiting).toBe('continue');
  });

  it('requestContinue from pause_requested returns to running and waitForContinue resolves continue', async () => {
    const control = new RunControl();
    control.requestPause();
    const waiting = control.waitForContinue();
    expect(await settled(waiting)).toBe('pending');

    control.requestContinue();
    expect(control.state).toBe('running');
    expect(await waiting).toBe('continue');
  });

  it('waitWhilePaused waits while paused and resolves continue on requestContinue', async () => {
    const control = new RunControl();
    control.requestPause();
    control.markPaused();
    const waiting = control.waitWhilePaused();
    expect(await settled(waiting)).toBe('pending');
    control.requestContinue();
    expect(await waiting).toBe('continue');
  });

  it('waitWhilePaused resolves continue at once when running', async () => {
    const control = new RunControl();
    expect(await settled(control.waitWhilePaused())).toBe('continue');
  });
});

describe('RunControl abort (DS8, FR-049)', () => {
  for (const from of ['running', 'pause_requested', 'paused'] as const) {
    it(`requestAbort from ${from}: abort_requested, the reason, and the hook fires before it returns`, () => {
      const control = new RunControl();
      if (from !== 'running') control.requestPause();
      if (from === 'paused') control.markPaused();
      expect(control.state).toBe(from);

      const calls: string[] = [];
      control.onAbortOrPause = () => calls.push(`hook:${control.state}`);
      control.requestAbort('r');
      calls.push('returned');

      expect(control.state).toBe('abort_requested');
      expect(control.abortReason).toBe('r');
      expect(control.stopRequested()).toBe(true);
      expect(calls).toEqual(['hook:abort_requested', 'returned']);
    });
  }

  it('a second requestAbort keeps the first reason', () => {
    const control = new RunControl();
    control.requestAbort('r');
    control.requestAbort('s');
    expect(control.state).toBe('abort_requested');
    expect(control.abortReason).toBe('r');
  });

  it('waitForContinue and waitWhilePaused resolve abort on an abort while paused', async () => {
    const control = new RunControl();
    control.requestPause();
    control.markPaused();
    const forContinue = control.waitForContinue();
    const whilePaused = control.waitWhilePaused();
    expect(await settled(forContinue)).toBe('pending');
    expect(await settled(whilePaused)).toBe('pending');

    control.requestAbort('r');
    expect(await forContinue).toBe('abort');
    expect(await whilePaused).toBe('abort');
  });

  it('waitForContinue and waitWhilePaused resolve abort at once after an abort', async () => {
    const control = new RunControl();
    control.requestAbort('r');
    expect(await settled(control.waitForContinue())).toBe('abort');
    expect(await settled(control.waitWhilePaused())).toBe('abort');
  });

  it('continue, pause and markPaused after an abort leave abort_requested', () => {
    const control = new RunControl();
    control.requestAbort('r');
    control.requestContinue();
    control.requestPause();
    control.markPaused();
    expect(control.state).toBe('abort_requested');
    expect(control.abortReason).toBe('r');
  });
});

describe('RunControl changed()', () => {
  it('resolves on the next transition', async () => {
    const control = new RunControl();
    const next = control.changed();
    expect(await settled(next)).toBe('pending');
    control.requestPause();
    expect(await settled(next)).toBeUndefined();

    const afterPause = control.changed();
    control.markPaused();
    expect(await settled(afterPause)).toBeUndefined();

    const afterPaused = control.changed();
    control.requestContinue();
    expect(await settled(afterPaused)).toBeUndefined();

    const afterContinue = control.changed();
    control.requestAbort('r');
    expect(await settled(afterContinue)).toBeUndefined();
  });

  it('a no-op call does not resolve it', async () => {
    const control = new RunControl();
    const next = control.changed();
    control.requestContinue(); // continue while running
    control.markPaused(); // markPaused while running
    expect(await settled(next)).toBe('pending');

    control.requestPause();
    const afterPause = control.changed();
    control.requestPause(); // a second pause
    expect(await settled(afterPause)).toBe('pending');

    control.requestAbort('r');
    const afterAbort = control.changed();
    control.requestAbort('s'); // a second abort
    control.requestContinue();
    expect(await settled(afterAbort)).toBe('pending');
  });

  it('a no-op call does not fire the hook', () => {
    const control = new RunControl();
    let calls = 0;
    control.onAbortOrPause = () => {
      calls += 1;
    };
    control.requestContinue();
    control.markPaused();
    expect(calls).toBe(0);
    control.requestPause();
    control.requestPause();
    expect(calls).toBe(1);
    control.requestAbort('r');
    control.requestAbort('s');
    expect(calls).toBe(2);
  });
});

describe('RunControl with no hook armed', () => {
  it('the requests still change state', () => {
    const control = new RunControl();
    expect(control.onAbortOrPause).toBeUndefined();
    control.requestPause();
    expect(control.state).toBe('pause_requested');
    control.markPaused();
    expect(control.state).toBe('paused');
    control.requestContinue();
    expect(control.state).toBe('running');
    control.requestAbort('r');
    expect(control.state).toBe('abort_requested');
    expect(control.abortReason).toBe('r');
  });
});
