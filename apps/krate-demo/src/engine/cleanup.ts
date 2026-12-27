// The attempt cleanup (specs/krate-demo-phase10/spec.md FR-042, FR-043, FR-050, FR-051; plan section 3.8, PD18;
// tasks.md correction 15: `TakeHandle`). `fireClearAndPanic` puts `schedule.clear` and `transport.panic` on the wire in
// one event-loop turn; `cleanupAttempt` then ends the capture, stops the loop, resets the presentation state
// (specs/krate-demo-phase12/spec.md FR-048), closes the editor and verifies the reset, aborting the session at the first
// failed step. It adds no wait of its own: the recorder quit and the loop stop happen inside `capture.abort`, bounded by
// the controller's `quitGraceMs` (FR-051), and the presentation reset has its own limit (presentation.ts).

import { createHash } from 'node:crypto';

import { CaptureRefusal } from '../capture/errors.ts';
import type { Clock } from '../host/clock.ts';
import { HostAdapterError } from '../host/errors.ts';
import type { HostAdapter } from '../host/index.ts';
import type { PresentationStateDocument } from '../host/presentation-types.ts';
import type { StateBlob } from '../host/types.ts';
import { resetAndRestore } from './presentation.ts';
import type { PresentationIo } from './presentation.ts';
import type { RunContext, SessionHandle } from './segment.ts';

export type CleanupStepName = 'scheduleCleared' | 'notesReleased' | 'captureStopped' | 'processStopped'
  | 'editorClosed' | 'stateReset';
export interface CleanupStepResult { readonly result: 'ok' | 'failed' | 'skipped' | 'not_applicable';
  readonly at: string | null; readonly detail?: string }
/** `presentationReset` is the constant when no Presentation API was in use (specs/krate-demo-phase12/plan.md PD14). */
export type CleanupRecord = Readonly<Record<CleanupStepName, CleanupStepResult>>
  & { readonly presentationReset: 'not_applicable' | CleanupStepResult };

/** The Presentation API of one attempt: what its reset needs, and what it gave. */
export interface TakePresentation {
  readonly io: PresentationIo;
  /** The state before the attempt changed anything, which the reset brings back; null when it was not queried. */
  captured: PresentationStateDocument | null;
  /** Null until the reset has run. */
  reset: CleanupStepResult | null;
  /** The state after the reset; null when it was not queried. */
  restored: PresentationStateDocument | null;
}

/** What the attempt had reached when cleanup started. */
export interface TakeHandle {
  readonly captureStarted: boolean;
  readonly editorOpen: boolean;
  readonly hostFailed: boolean;
  /** Absent without the Presentation API, and outside an attempt. */
  readonly presentation?: TakePresentation;
}

const SKIPPED: CleanupStepResult = { result: 'skipped', at: null };
const NOT_APPLICABLE: CleanupStepResult = { result: 'not_applicable', at: null };

/** The capture controller's states while a take is in progress (src/capture/types.ts:18). */
const TAKE_IN_PROGRESS: ReadonlySet<string> = new Set(['starting', 'recording', 'finishing']);

function messageOf(error: unknown): string {
  if (error instanceof HostAdapterError || error instanceof CaptureRefusal) return `${error.name_}: ${error.message}`;
  return error instanceof Error ? error.message : String(error);
}

/** Runs one step: its result is `ok` with `detail` when `work` resolves, `failed` with the error otherwise. */
async function step<T>(clock: Clock, work: () => Promise<T>, detail: (value: T) => string): Promise<CleanupStepResult> {
  const t0 = clock.now();
  const took = (): string => `${String(Math.round(clock.now() - t0))} ms`;
  try {
    const value = await work();
    return { result: 'ok', at: new Date().toISOString(), detail: `${detail(value)} (${took()})` };
  } catch (error) {
    return { result: 'failed', at: new Date().toISOString(), detail: `${messageOf(error)} (${took()})` };
  }
}

/** The engine's state hash (plan section 3.5 `openSession` step 4). */
function stateSha256(blob: StateBlob): string {
  return createHash('sha256').update(`${blob.component.sha256}\n${blob.controller.sha256}`).digest('hex');
}

/**
 * FR-042 steps 1 and 2: `clearSchedule()` and then `panic()`, both issued in this call's turn without waiting for the
 * first reply (the host answers them in order, plan section 3.8). Never rejects: a refusal is a `failed` step.
 */
export function fireClearAndPanic(host: HostAdapter, clock: Clock): Promise<{ cleared: CleanupStepResult; released: CleanupStepResult }> {
  const cleared = step(clock, () => host.clearSchedule(), (dropped) => `dropped ${String(dropped)} entries`);
  const released = step(clock, () => host.panic(), ({ notes, controllers }) =>
    `released ${String(notes.length)} notes and ${String(controllers.length)} controllers`);
  return Promise.all([cleared, released]).then(([c, r]) => ({ cleared: c, released: r }));
}

/** Step 3: ends a take in progress; `no_take` means the take had already ended. Idle or ended after it, or failed. */
async function stopCapture(ctx: RunContext, reason: string): Promise<string> {
  const before = ctx.capture.status().state;
  if (!TAKE_IN_PROGRESS.has(before)) return `no take in progress (${before})`;
  let outcome: string;
  try {
    const record = await ctx.capture.abort(reason);
    outcome = `take ${record.takeId} ended ${record.outcome}`;
  } catch (error) {
    if (!(error instanceof CaptureRefusal && error.name_ === 'no_take')) throw error;
    outcome = 'the take had already ended';
  }
  const after = ctx.capture.status().state;
  if (TAKE_IN_PROGRESS.has(after)) throw new Error(`capture.abort returned with the take still ${after}`);
  return outcome;
}

/**
 * Resets the presentation state and restores the captured one, once per attempt: after a completed take the attempt calls
 * it, after any other end `cleanupAttempt` does (specs/krate-demo-phase12/spec.md FR-048). Without an open editor it is
 * `skipped`. It never rejects. The detail carries no duration: a completed attempt's log has it, and two logs of the same
 * run must compare equal.
 */
export async function resetPresentation(p: TakePresentation, editorOpen: boolean): Promise<CleanupStepResult> {
  if (p.reset !== null) return p.reset;
  if (!editorOpen) return SKIPPED;
  const { result, detail, restoredState } = await resetAndRestore(p.io, p.captured);
  p.restored = restoredState;
  p.reset = { result, at: new Date().toISOString(), ...(detail === undefined ? {} : { detail }) };
  return p.reset;
}

/**
 * FR-042 steps 1 to 6 after a failed, aborted or paused take (`early` is the hook's `fireClearAndPanic`, when it
 * fired), with the presentation reset between steps 4 and 5. The first failed step aborts the session (`host.abort`,
 * outcome `killed`) and the later steps are `skipped`. After `host_failed` the session has ended: nothing is sent to
 * it, only step 3 runs. On return FR-043 holds: `sessionEnded`, or steps 4 to 6 `ok` with the reset's hash equal
 * to the session's baseline.
 */
export async function cleanupAttempt(ctx: RunContext, session: SessionHandle, take: TakeHandle,
  early: Promise<{ cleared: CleanupStepResult; released: CleanupStepResult }> | null,
  reason: string): Promise<{ record: CleanupRecord; sessionEnded: boolean }> {
  const { clock } = ctx.deps;
  const { host } = session;
  const p = take.presentation;
  const presentationReset = (): CleanupRecord['presentationReset'] =>
    (p === undefined ? 'not_applicable' : p.reset ?? SKIPPED);

  if (take.hostFailed) {
    const captureStopped = await step(clock, () => stopCapture(ctx, reason), (d) => d);
    session.ended = true;
    return {
      record: { scheduleCleared: NOT_APPLICABLE, notesReleased: NOT_APPLICABLE, captureStopped,
        processStopped: NOT_APPLICABLE, editorClosed: NOT_APPLICABLE, stateReset: NOT_APPLICABLE,
        presentationReset: presentationReset() },
      sessionEnded: true,
    };
  }

  const { cleared, released } = await (early ?? fireClearAndPanic(host, clock));
  const results: Record<CleanupStepName, CleanupStepResult> = { scheduleCleared: cleared, notesReleased: released,
    captureStopped: SKIPPED, processStopped: SKIPPED, editorClosed: SKIPPED, stateReset: SKIPPED };
  const later: readonly [CleanupStepName | 'presentationReset', () => Promise<CleanupStepResult>][] = [
    ['captureStopped', () => step(clock, () => stopCapture(ctx, reason), (d) => d)],
    ['processStopped', () => step(clock, async () => {
      if (!(await host.stats()).processing) return 'the loop was not running';
      await host.stop();
      return 'stopped the loop';
    }, (d) => d)],
    ['presentationReset', () => (p === undefined ? Promise.resolve(NOT_APPLICABLE) : resetPresentation(p, take.editorOpen))],
    ['editorClosed', () => step(clock, async () => {
      if (!take.editorOpen) return 'the editor was not open';
      await host.presentation.closeEditor();
      return 'closed the editor';
    }, (d) => d)],
    ['stateReset', () => step(clock, async () => {
      await host.resetToKnownState();
      const hash = stateSha256(await host.captureState());
      if (hash !== session.baselineSha256) {
        throw new Error(`the reset state hash ${hash} differs from the baseline ${session.baselineSha256}`);
      }
      return 'reset verified against the baseline';
    }, (d) => d)],
  ];

  let failed: CleanupStepName | 'presentationReset' | null = null;
  if (cleared.result === 'failed') failed = 'scheduleCleared';
  else if (released.result === 'failed') failed = 'notesReleased';
  for (const [name, runStep] of later) {
    if (failed !== null) break;
    const result = await runStep();
    if (name !== 'presentationReset') results[name] = result; // that one is kept in `p`
    if (result.result === 'failed') failed = name;
  }

  if (failed !== null) {
    await host.abort(`cleanup step ${failed} failed (${reason})`);
    session.ended = true;
  }
  return { record: { ...results, presentationReset: presentationReset() }, sessionEnded: failed !== null };
}
