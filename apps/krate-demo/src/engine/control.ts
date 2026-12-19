// The pause / continue / abort state of one run (specs/krate-demo-phase10/spec.md DS8; plan sections 2.3, 3.4, PD18;
// tasks.md correction 1: its own module, with the four transitions the plan implies). The engine's `pause()`,
// `continue()` and `abort(reason)` call `requestPause`, `requestContinue` and `requestAbort` on the active run's control;
// `segment.ts` arms `onAbortOrPause` for the attempt window. Signatures frozen by tasks.md T002; bodies are T015's.
//
// Transitions (anything else is a no-op: no state change, no hook, `changed()` stays pending):
//   running                  --requestPause-->    pause_requested   (hook)
//   pause_requested          --markPaused-->      paused
//   pause_requested, paused  --requestContinue--> running
//   running, pause_requested, paused --requestAbort--> abort_requested (hook; the first reason is kept)
// No timers: every wait is a promise resolved by a transition.

export type RunControlState = 'running' | 'pause_requested' | 'paused' | 'abort_requested';

export class RunControl {
  state: RunControlState = 'running';
  abortReason?: string;
  #waiters: (() => void)[] = [];
  /** Resolves on the next state change. */
  readonly changed: () => Promise<void> = () =>
    new Promise<void>((resolve) => {
      this.#waiters.push(resolve);
    });
  /** True when the state is `pause_requested`, `paused` or `abort_requested`. */
  readonly stopRequested: () => boolean = () => this.state !== 'running';
  /** Armed by segment.ts for the attempt window (plan section 3.5): fires FR-042 steps 1 and 2. */
  onAbortOrPause?: () => void;

  /** `'continue'` at once when not paused. */
  waitWhilePaused(): Promise<'continue' | 'abort'> {
    return this.#untilRunningOrAborted();
  }

  /** After a mid-take pause: resolves on `continue()` or `abort()`. */
  waitForContinue(): Promise<'continue' | 'abort'> {
    return this.#untilRunningOrAborted();
  }

  requestPause(): void {
    if (this.state !== 'running') return;
    this.#transition('pause_requested');
    this.onAbortOrPause?.();
  }

  requestContinue(): void {
    if (this.state !== 'pause_requested' && this.state !== 'paused') return;
    this.#transition('running');
  }

  requestAbort(reason: string): void {
    if (this.state === 'abort_requested') return;
    this.abortReason = reason;
    this.#transition('abort_requested');
    this.onAbortOrPause?.();
  }

  /** The run loop has reached the paused state the pause request asked for. */
  markPaused(): void {
    if (this.state !== 'pause_requested') return;
    this.#transition('paused');
  }

  #transition(next: RunControlState): void {
    this.state = next;
    const waiters = this.#waiters;
    this.#waiters = [];
    for (const resolve of waiters) resolve();
  }

  async #untilRunningOrAborted(): Promise<'continue' | 'abort'> {
    for (;;) {
      if (this.state === 'running') return 'continue';
      if (this.state === 'abort_requested') return 'abort';
      await this.changed();
    }
  }
}
